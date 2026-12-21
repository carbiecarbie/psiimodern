// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/processors.h"
#include "check.h"
#include <array>
#include <iostream>
#include <memory>
#include <vector>
#include <cstring>

using namespace psii;
namespace {
struct Bus final : MainBus {
    Timeline timeline;
    SoundCpu z;
    std::array<std::uint8_t,0x1000> bytes{};
    std::array<std::uint8_t,0x2000> sound{};
    std::vector<std::pair<Time,MainCycle>> accesses;
    std::vector<std::pair<Time,unsigned>> signals;
    std::vector<Time> samples;
    std::vector<std::pair<Time,unsigned>> sound_writes;
    Time stall_at{never}, observed{};
    VerticalRequest irq;
    unsigned observation{}, waits{};
    bool stalled{};
    std::uint64_t sound_lines{};
    Time time() const override {return timeline.now;}
    void advance(Time target) override {timeline.advance(target,*this);}
    Time video_event(Time t) {
        observed=t;
        observation=bytes[0x800]*256+bytes[0x801];
        CHECK(stalled);
        return never;
    }
    Time input_event(Time t) {irq.raise(t);signals.emplace_back(t,1);return never;}
    void fm_event(Time t) {samples.push_back(t);}
    void psg_event(Time) {}
    void z80_event(Time) {z.edge(*this,sound_lines);}
    std::uint8_t sound_read(std::uint16_t a) {return sound.at(a);}
    void sound_write(std::uint16_t a,std::uint8_t b) {
        sound_writes.emplace_back(time(),a);
        sound.at(a)=b;
    }
    std::uint8_t interrupt_level() const override {return irq.level(time());}
    void interrupt_taken(std::uint8_t l) override {CHECK(l==6);signals.emplace_back(time(),2);}
    void acknowledge(std::uint8_t l) override {CHECK(l==6);signals.emplace_back(time(),3);irq.clear();}
    void exception(std::uint16_t v) override {signals.emplace_back(time(),100+v);}
    unsigned word(unsigned addr) const {return (bytes.at(addr)<<8)|bytes.at(addr+1);}
    void put(unsigned addr, unsigned value) {
        bytes.at(addr)=std::uint8_t(value>>8);bytes.at(addr+1)=std::uint8_t(value);
    }
    std::uint16_t access(MainCycle c) override {
        if (c.address==stall_at) {
            stalled=true;
            advance(time()+waits*m68k_cycle);
            stalled=false;
            stall_at=never;
        }
        if (c.write) {
            if (c.width==2) put(c.address,c.value);
            else bytes.at(c.address)=c.value;
        } else c.value=c.width==2 ? word(c.address) : bytes.at(c.address);
        accesses.emplace_back(time(),c);
        return c.value;
    }
};
struct Machine {
    Bus b;
    MainCpu cpu{b};
    void seed(std::uint32_t value) {
        b.bytes.fill(0);
        for(int a=0x200;a<0x400;a+=2) b.put(a,0x4e71);
        b.put(0x7a,0x400); b.put(0x400,0x4e73); b.put(0x402,0x4e71);
        // Synthetic register store, then lower the interrupt mask.
        b.put(0x200,0x2080); b.put(0x202,0x46fc); b.put(0x204,0x2500);
        MainRegisters r{};
        r.d[0]=value; r.a[0]=0x800;
        r.pc=0x200; r.ssp=0xe00; r.usp=0x900; r.sr=0x2704;
        r.opcode=b.word(r.pc); r.prefetch=b.word(r.pc+2);
        cpu.initialize(r);
        b.stall_at=0x800; b.waits=11;
        b.timeline.video=12*m68k_cycle;
        b.timeline.input=11*m68k_cycle;
        b.sound[0]=0x3e; b.sound[1]=std::uint8_t(value); // LD A,n
        b.sound[2]=0x32; b.sound[3]=0x80; b.sound[4]=0; // LD (0080),A
        b.sound[5]=0x18; b.sound[6]=0xf9; // repeat
    }
    void step() {
        cpu.execute();
        CHECK(b.time()==Time(cpu.getClock())*m68k_cycle);
    }
    void handoff(Machine& other) {
        auto image=cpu.checkpoint();
        other.b=b;
        auto t=b.time(), n=b.accesses.size();
        other.cpu.restore(image);
        CHECK(other.cpu.checkpoint()==image && other.b.time()==t && other.b.accesses.size()==n);
    }
    void same(Machine& other) {
        CHECK(cpu.checkpoint()==other.cpu.checkpoint());
        CHECK(b.bytes==other.b.bytes && b.sound==other.b.sound);
        CHECK(b.timeline==other.b.timeline && b.accesses==other.b.accesses);
        CHECK(b.signals==other.b.signals && b.samples==other.b.samples && b.sound_writes==other.b.sound_writes);
        CHECK(b.observed==other.b.observed && b.observation==other.b.observation);
        const auto& z=b.z.checkpoint(); const auto& rz=other.b.z.checkpoint();
        CHECK(z.pins==rz.pins && z.reading==rz.reading && z.writing==rz.writing);
        CHECK(!std::memcmp(&z.core,&rz.core,sizeof(z.core)));
    }
};

void transfer() {
    auto first=std::make_unique<Machine>(), second=std::make_unique<Machine>();
    auto solo=std::make_unique<Machine>(), other=std::make_unique<Machine>();
    constexpr unsigned x=0xbaad4219, y=0x345687cc;
    first->seed(x);solo->seed(x);second->seed(y);other->seed(y);
    for (int n=0;n<25;++n) solo->step();
    for (int n=0;n<25;++n) other->step();
    for (int n=0;n<25;++n) {
        first->step();second->step();
    }
    first->same(*solo);second->same(*other);
    CHECK(first->b.word(0x800)==(x>>16) && first->b.word(0x802)==(x&65535));
    CHECK(first->b.observation==0 && first->b.observed==12*m68k_cycle);
    CHECK(first->b.signals.size()==3 && first->b.signals[0].second==1 &&
          first->b.signals[1].second==2 && first->b.signals[2].second==3);
    CHECK(first->b.word(0xdfe)==0x206 && first->b.word(0xdfa)==0x2500);
    CHECK(first->cpu.getISP()==0xe00 && first->cpu.getUSP()==0x900 && first->cpu.getSR()==0x2500);
    CHECK(first->b.sound[128]==(x&255) && second->b.sound[128]==(y&255));
    // Replay the edge that fell inside the first write from the preceding
    // CPU checkpoint. Keep transferring, including after IPL sampling.
    first=std::make_unique<Machine>(); first->seed(x);
    for (int n=0;n<25;n++) {
        first->handoff(*second);
        first.swap(second);
        first->step();
        if (n==0) {
            CHECK(first->cpu.sampled_level()==6);
            CHECK(first->b.observed==12*m68k_cycle && first->b.observation==0);
            CHECK(first->cpu.getClock()==23);
        }
        if (n==1) CHECK(first->cpu.sampled_level()==6);
    }
    first->same(*solo);
    // Distinct source values must survive the import, even if host memory
    // no longer matches the already-prefetched words.
    first=std::make_unique<Machine>(); first->seed(y);
    first->b.put(0x200,0x4e71);
    first->handoff(*second);
    CHECK(second->cpu.getIRD()==0x2080 && second->cpu.getD(0)==y);
    second->step();
    CHECK(second->b.word(0x802)==(y&65535));
    CHECK(second->b.accesses.size()==3);
    CHECK(second->b.accesses[0].second.address==0x800 && second->b.accesses[1].second.address==0x802);
    CHECK(second->b.accesses[2].second.address==0x204);
    CHECK(second->b.accesses[0].first==13*m68k_cycle && second->b.accesses[1].first==17*m68k_cycle);
}

void interrupt() {
    // Sweep the input around unmasking and four NOPs. Independent pin
    // control checks the return address at each half CPU clock.
    for (unsigned extra=0;extra<10;++extra) {
      for (int half=0;half<52;++half) {
        auto m=std::make_unique<Machine>();
        m->seed(0);
        m->b.timeline.video=never;
        m->b.timeline.input=half*7;
        m->b.stall_at=0x208;
        m->b.waits=extra;
        MainRegisters r{};
        r.pc=0x202;r.sr=0x2700;r.ssp=0xe00;r.opcode=0x46fc;r.prefetch=0x2500;
        m->cpu.initialize(r);
        for (int i=0;i<10 && m->cpu.getPC()!=0x400;i++) m->step();
        CHECK(m->cpu.getPC()==0x400);
        auto pc=m->b.word(0xdfe);
        unsigned want=half<=20 ? 0x206 : 0x208+2*(std::max(0,half-21-2*int(extra))/8);
        if (pc!=want) std::cerr<<"IPL half-clock "<<half<<", stacked "<<pc<<", expected "<<want<<"\n";
        CHECK(pc==want);
        const auto status=std::find_if(m->b.accesses.begin(),m->b.accesses.end(),
            [](auto entry){return entry.second.write && entry.second.address==0xdfa;});
        CHECK(status!=m->b.accesses.end());
        auto offset=extra+2*(want-0x206);
        CHECK(status->first==(42+10*((offset+9)/10))*m68k_cycle);
      }
    }
}
}
void native_cycles();
int main() try {
    transfer();
    interrupt();
    native_cycles();
    std::cout<<"Interleaved, resumed and interrupted processors passed\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
