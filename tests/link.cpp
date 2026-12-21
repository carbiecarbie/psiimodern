// SPDX-License-Identifier: GPL-3.0-or-later
// Measure a cold, unedited first save. Keep at most one frame of detailed
// events, ending at the first instruction boundary after the video boundary.
#include "app/replay.h"
#include "app/save_store.h"
#include "console/machine.h"
#include "drum_view.h"
#include "check.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <memory>

namespace {
using namespace psii;
using Clock=std::chrono::steady_clock;
namespace fs=std::filesystem;

struct Event {
    enum Kind { Dispatch, Main, Sound, Grant, VideoBus, Irq, Exception, Sample, Pad, Save } kind;
    unsigned pc;
    Time at, phase;
    unsigned a, b, c, d;
    bool operator==(const Event&) const = default;
};

struct Stream {
    std::vector<Event> pending;
    std::size_t cursor{}, peak{};
    std::uint64_t events{};
    void accept(Event e, bool second) {
        if (second) {
            if (cursor>=pending.size() || pending[cursor]!=e)
                throw std::runtime_error("Different event at index "+std::to_string(events+cursor));
            ++cursor;
        } else {
            if (pending.size()>=524288) throw std::runtime_error("Frame event budget exhausted");
            pending.push_back(e);
        }
    }
    void finish() {
        CHECK(cursor==pending.size());
        peak=std::max(peak,cursor);
        events+=cursor;
        pending.clear();
        cursor=0;
    }
};

struct OutputPass final : Output, Observer {
    SaveStore store;
    const Replay& pad;
    Stream* trace;
    bool second;
    Machine machine;
    ConsoleState boundary;
    Snapshot after;
    MainRegisters registers;
    unsigned level{}, instruction{}, count{}, writes{};
    Time samples{}, at_boundary{};
    Bytes buffer;

    OutputPass(const Cartridge& rom, const Replay& input, const fs::path& root,
               Stream* stream=nullptr, bool compare=false)
        :store(root),pad(input),trace(stream),second(compare),
         machine(rom,store.image(),*this,stream?this:nullptr) {
        CHECK(store.image()==blank_save());
        machine.buttons(pad.at(0));
    }
    void add(Event::Kind kind, unsigned a=0, unsigned b=0, unsigned c=0, unsigned d=0, Time phase=0) {
        trace->accept({kind,machine.instruction(),machine.time(),phase,a,b,c,d},second);
    }
    void dispatch(const Machine& m,unsigned) override {
        add(Event::Dispatch,m.main().getSR(),m.main().sampled_level());
    }
    void access(const Machine&,const MainCycle& op) override {
        add(Event::Main,op.address,op.value,op.width,op.function|(unsigned(op.write)<<8));
    }
    void sound(const Machine&,const SoundAccess& op) override {
        add(Event::Sound,op.address,op.value,op.write,op.main);
    }
    void grant(const Machine&,bool held) override { add(Event::Grant,held); }
    void video(const Machine&,VideoEvent e) override {
        add(Event::VideoBus,e.kind,(e.row<<16)|e.slot,e.address,e.value,e.phase);
    }
    void interrupt(const Machine&,unsigned value,bool ack) override { add(Event::Irq,value,ack); }
    void exception(const Machine&,unsigned vector) override { add(Event::Exception,vector); }
    void sample(Stereo value) override {
        if (trace) add(Event::Sample,std::uint16_t(value.left),std::uint16_t(value.right),0,0,samples);
        ++samples;
    }
    void save(const Image& image) override {
        if (trace) add(Event::Save,count);
        store.store(image);
        ++writes;
    }
    std::uint8_t frame(const Machine& m,unsigned index) override {
        CHECK(index==count && m.state().ports.buttons==pad.at(index));
        boundary=m.state();
        registers=m.main().registers();
        level=m.main().sampled_level();
        instruction=m.instruction();
        at_boundary=samples;
        CHECK(at_boundary==m.time()*Mixer::rate/Mixer::frequency);
        const auto next=++count<pad.limit?pad.at(count):0;
        if (trace) add(Event::Pad,index,boundary.ports.buttons,next);
        return next;
    }
    void advance(unsigned frame) {
        CHECK(count==frame);
        while (count==frame) {
            machine.step();
            CHECK(machine.time()<(Time(frame)+3)*steady_frame);
        }
        CHECK(!machine.failed() && !machine.state().resets);
    }
    // Never hash structure padding. The two observed passes also compare
    // the complete boundary states directly, including all pending devices.
    template<class T> void append(const T& x) {
        const auto* data=reinterpret_cast<const std::uint8_t*>(&x);
        buffer.insert(buffer.end(),data,data+sizeof x);
    }
    std::string fingerprint() {
        buffer.clear();
        const auto& s=boundary;
        append(s.clock.now); append(s.ports.buttons); append(at_boundary);
        append(registers.d); append(registers.a); append(registers.ssp); append(registers.usp);
        append(registers.pc); append(registers.sr); append(registers.opcode); append(registers.prefetch);
        append(level); append(instruction); append(s.ram); append(s.sound.ram);
        CHECK(s.sound.native);
        const auto& d=s.sound.drums;
        auto z=drum_test::registers(d);
        append(z.rf); append(z.reg_i); append(z.reg_r); append(z.ir);
        append(z.iff1); append(z.iff2); append(z.im); append(z.halted);
        append(z.phi); append(z.t_state); append(z.m_cycle); append(z.cycle);
        append(drum_test::pins(d)); append(d.reading); append(d.writing);
        append(s.video.ram); append(s.video.palette); append(s.video.scroll);
        append(s.video.reg); append(s.video.image); append(s.image);
        append(s.dirty); append(s.saving);
        return sha256(buffer);
    }
    void compare(OutputPass& other) {
        CHECK(boundary==other.boundary && registers==other.registers);
        CHECK(level==other.level && instruction==other.instruction && at_boundary==other.at_boundary);
        machine.checkpoint(after);
        other.machine.checkpoint(other.after);
        CHECK(after.state==other.after.state && after.cpu==other.after.cpu);
        CHECK(store.image()==other.store.image() && writes==other.writes);
    }
    void finish() const {
        CHECK(count==pad.limit && writes==2 && consistent(store.image()));
        CHECK(store.image()==machine.state().image && store.image()==boundary.image);
        CHECK(store.image()[0x39c] && !boundary.dirty && !boundary.saving);
        for (unsigned i=1;i<4;++i) CHECK(!store.image()[1024*i+0x39c]);
    }
};

double elapsed(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now()-start).count();
}
}

int main(int argc,char** argv) try {
    CHECK(argc==4);
    auto cart=Cartridge::load(argv[1]);
    auto input=Replay::load(argv[2],blank_save(),cart.id());
    CHECK(input.original());
    fs::path root=argv[3];
    CHECK(fs::create_directory(root));
    auto hashes=root/"frames.sha256";
    Image saved;
    unsigned frame=0;
    try {
        auto start=Clock::now();
        {
            auto solo=std::make_unique<OutputPass>(cart,input,root/"solo");
            std::ofstream out(hashes,std::ios::binary);
            out.exceptions(std::ios::badbit|std::ios::failbit);
            for (;frame<input.limit;++frame) {
                solo->advance(frame);
                out<<solo->fingerprint()<<'\n';
            }
            solo->finish();
            saved=solo->store.image();
            out.close();
            std::cout<<"frames "<<frame<<" half_ticks "<<solo->boundary.clock.now
                     <<" samples "<<solo->at_boundary<<" save "<<sha256(saved)<<'\n';
        }
        std::cout<<"solo_seconds "<<elapsed(start)<<std::endl;
        start=Clock::now();
        Stream stream;
        {
            auto first=std::make_unique<OutputPass>(cart,input,root/"first",&stream);
            auto second=std::make_unique<OutputPass>(cart,input,root/"second",&stream,true);
            std::ifstream in(hashes,std::ios::binary);
            for (frame=0;frame<input.limit;++frame) {
                first->advance(frame);
                second->advance(frame);
                stream.finish();
                first->compare(*second);
                std::string expected;
                CHECK(std::getline(in,expected) && expected==first->fingerprint());
            }
            CHECK(in.peek()==EOF && !in.bad());
            first->finish();
            second->finish();
            CHECK(saved==first->store.image() && saved==second->store.image());
        }
        std::cout<<"pair_seconds "<<elapsed(start)<<" events "<<stream.events
                 <<" peak_events "<<stream.peak<<" buffer_capacity_bytes "
                 <<stream.pending.capacity()*sizeof(Event)<<std::endl;
    } catch (const std::exception& e) {
        std::cerr<<"At frame "<<frame<<": "<<e.what()<<'\n';
        return 1;
    }
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
