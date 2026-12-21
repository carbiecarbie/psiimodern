// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "original.h"
#include "replay/compare.h"
#include <fstream>
#include <iostream>
#include <set>

namespace music_tests {
using namespace verification;
using Edge=std::pair<unsigned,unsigned>;
using Edges=std::set<Edge>;
constexpr unsigned stack=0xfffa00,stop=0xff8000,stream=0xffc000,channel=0xffd210;
inline void put(ConsoleState& s,unsigned a,unsigned value,unsigned bytes=4) {
    while(bytes) {s.ram[(a+--bytes)&65535]=value;value>>=8;}
}

struct Input {
    ConsoleState state{};
    MainRegisters cpu{};
    unsigned caller{};
    explicit Input(unsigned pc) {
        state.clock.video=0;
        state.image=blank_save();
        state.sound.control(0xa11200,true);
        cpu.pc=pc;cpu.sr=0x261f;cpu.ssp=stack;
        cpu.a[3]=channel;cpu.a[4]=stream;
        put(state,stack,stop);
        put(state,channel+9,48,1);
        put(state,channel+44,stream+8);
    }
};

struct Trace {
    std::vector<Event> events;
    std::vector<Retired> steps;
    // Number of events already observed at each retirement. Equal clock
    // readings do not say on which side of an input latch a step ended.
    std::vector<size_t> completions;
    std::vector<Working> strobes;
    std::vector<Stereo> samples;
    std::vector<Working> boundaries;
    std::vector<ConsoleState> pictures;
    std::vector<Position> latches;
    void check_latch(size_t i,Position pos,const char* side) const {
        auto fail=[&](const char* field) {pos.fail(std::string(side)+field);};
        if(i>=latches.size()) fail(" missing position");
        if(i>=boundaries.size()) fail(" missing boundary");
        if(i>=pictures.size()) fail(" missing picture");
        const auto& at=latches[i];
        if(at.frame!=pos.frame) fail(" position frame");
        if(at.event!=pos.event) fail(" position event");
        if(at.time!=pos.time) fail(" position time");
        if(at.pc!=pos.pc) fail(" position PC");
    }
    void check_end(size_t i,Position end,const char* side) const {
        // A record with no corresponding input has no timestamp of its
        // own. Report the first available position beyond the trace.
        if(latches.size()!=i) end.fail(std::string(side)+" extra position");
        if(boundaries.size()!=i) end.fail(std::string(side)+" extra boundary");
        if(pictures.size()!=i) end.fail(std::string(side)+" extra picture");
    }
    void compare(const Trace& other,unsigned frame=1) const {
        for(const auto& e:events) if(e.kind==Event::Pad) {frame=e.a+1;break;}
        const Position start{frame,0,0,0,0,events};
        size_t step=0,strobe=0,sample=0,picture=0;
        Position pos{frame,0,0};
        for(size_t i=0;;++i) {
            while((step<completions.size() && completions[step]==i) ||
                  (step<other.completions.size() && other.completions[step]==i)) {
                pos.event=i;
                if(step>=steps.size() && step>=other.steps.size()) pos.fail("missing retired steps");
                if(step>=steps.size() || step>=other.steps.size() || steps[step]!=other.steps[step])
                    compare_steps(steps,other.steps,pos);
                if(step>=completions.size() || step>=other.completions.size() ||
                   completions[step]!=other.completions[step]) pos.fail("retirement order");
                pos.time=steps[step].at;
                ++step;
            }
            if(i==events.size() && i==other.events.size()) break;
            if(i>=events.size() || i>=other.events.size() || events[i]!=other.events[i])
                compare_events(events,other.events,start);
            const auto& ev=events[i];
            pos={frame,ev.at,i,ev.pc,pos.pc};
            auto registers=[&](const Working& a,const Working& b) {
                if(a!=b) compare_steps({{ev.at,a,ev.pc,false}},{{ev.at,b,ev.pc,false}},pos);
            };
            if(ev.kind==Event::Main) {
                if(strobe>=strobes.size() || strobe>=other.strobes.size()) pos.fail("missing strobe");
                registers(strobes[strobe],other.strobes[strobe]);
                ++strobe;
            } else if(ev.kind==Event::Sample) {
                if(sample>=samples.size() || sample>=other.samples.size()) pos.fail("missing sample");
                if(samples[sample]!=other.samples[sample]) pos.fail("sample");
                ++sample;
            } else if(ev.kind==Event::Pad) {
                check_latch(picture,pos,"reference");
                other.check_latch(picture,pos,"comparison");
                registers(boundaries[picture],other.boundaries[picture]);
                compare_state(pictures[picture],other.pictures[picture],pos,"music frame");
                ++picture;
                ++frame;
                pos.frame=frame;
            }
        }
        pos.event=events.size();
        check_end(picture,pos,"reference");
        other.check_end(picture,pos,"comparison");
        if(step!=steps.size() || step!=other.steps.size() ||
           step!=completions.size() || step!=other.completions.size()) pos.fail("extra retirement");
        if(strobe!=strobes.size() || strobe!=other.strobes.size()) pos.fail("extra strobe");
        if(sample!=samples.size() || sample!=other.samples.size()) pos.fail("extra sample");
    }
    void collect(Edges& visits) const {
        for(const auto& s:steps) if(!s.interrupt) visits.emplace(s.pc,s.state.pc);
    }
    bool reached(unsigned pc) const {
        return std::any_of(steps.begin(),steps.end(),[&](auto& s){return !s.interrupt && s.pc==pc;});
    }
};

enum class Mode { Standard, SinglePhase, Worker };
struct Lane final : Output,Observer,BoardObserver {
    const Cartridge& cart;
    bool original,detailed,recording=true;
    Machine m;
    MainCpu source;
    Replay pad;
    unsigned frames{},saved{},discarded{};
    SaveStore* disk{};
    Trace trace;
    void (*before_picture)(Machine&){};
    Lane(const Cartridge& c,bool reference=false,bool log=true,Mode mode=Mode::Standard)
        :cart(c),original(reference),detailed(log),
         m(c,blank_save(),*this,log?this:nullptr,mode==Mode::SinglePhase),source(m) {
        if(original) Original::select(m);
        if(mode==Mode::Worker) m.pipeline(log?this:nullptr);
    }
    void start(const Input& in) {
        Snapshot s;
        s.state=in.state;
        Original::prepare_upload(m,s,cart,original);
        auto r=in.cpu;
        r.opcode=cart.word(r.pc);r.prefetch=cart.word(r.pc+2);
        source.initialize(r);
        source.setClock(s.state.clock.now/m68k_cycle);
        Original::begin_case(s,source,m);
        restore(s);
        if(in.caller) Original::directed_child(m,in.caller);
        else Original::directed_entry(m,true);
    }
    void restore(const Snapshot& s) {
        m.restore(s);
        frames=s.state.video.frames;
        trace={};
    }
    unsigned pc() const {return m.main().getPC();}
    void record(Event::Kind kind,Time at,unsigned a=0,unsigned b=0,unsigned c=0,unsigned d=0) {
        if(recording) trace.events.push_back({kind,m.instruction(),at,0,a,b,c,d});
    }
    void dispatch(const Machine&,unsigned) override {
        record(Event::Dispatch,m.time(),m.main().getSR(),m.main().sampled_level());
    }
    void completed(const Machine&,unsigned pc,Routine owner,bool irq) override {
        auto body=region(pc);
        CHECK(owner==(!original && body && !irq ? body->owner : Routine::None));
        if(recording) {
            trace.completions.push_back(trace.events.size());
            trace.steps.push_back({m.time(),m.main().boundary(),pc,irq});
        }
    }
    void access(const Machine&,const MainCycle& v) override {
        record(Event::Main,m.time(),v.address,v.value,v.width,v.function|(unsigned(v.write)<<8));
        if(recording) trace.strobes.push_back(m.main().boundary());
    }
    void sound_at(Time t,const SoundAccess& op) override {
        record(Event::Sound,t,op.address,op.value,op.write,op.main);
    }
    void grant_at(Time t,bool on) override {record(Event::Grant,t,on);}
    void sound(const Machine&,const SoundAccess& op) override {sound_at(m.time(),op);}
    void grant(const Machine&,bool on) override {grant_at(m.time(),on);}
    void sample_at(Time t,Stereo s) override {
        if(recording) {
            trace.samples.push_back(s);
            record(Event::Sample,t,std::uint16_t(s.left),std::uint16_t(s.right));
        }
    }
    void sample(Stereo value) override {sample_at(m.time(),value);}
    void interrupt(const Machine&,unsigned level,bool ack) override {record(Event::Irq,m.time(),level,ack);}
    void video(const Machine&,VideoEvent e) override {
        record(Event::VideoBus,m.time(),e.kind,(e.row<<16)|e.slot,e.address,e.value);
    }
    void save(const Image& image) override {++saved;if(disk) disk->store(image);}
    void discard() override {++discarded;}
    std::uint8_t frame(const Machine&,unsigned f) override {
        CHECK(f==frames);
        auto next=pad.limit?pad.at(f+1):0;
        record(Event::Pad,m.time(),f,m.state().ports.buttons,next);
        if(recording) {
            trace.latches.push_back({f+1,m.time(),trace.events.size()-1,m.instruction()});
            if(before_picture) before_picture(m);
            trace.pictures.push_back(m.state());
            trace.boundaries.push_back(m.main().boundary());
        }
        ++frames;
        return next;
    }
    void until(unsigned dest,unsigned limit=30000) {
        while(pc()!=dest && limit) {m.step();--limit;}
        if(pc()!=dest) {
            std::cerr<<std::hex<<"Stopped at $"<<pc()<<" waiting for $"<<dest<<'\n';
            throw std::runtime_error("Missing sound exit");
        }
    }
    void checkpoint(Snapshot& out) {
        m.checkpoint(out);
        CHECK(out.state.sound.native==!original);
        if(original) CHECK(m.executions()==Counts{});
    }
};
inline void compare(const Snapshot& x,const Snapshot& y) {
    compare_state(x.state,y.state,{x.state.video.frames+1,x.state.clock.now,0},"sound checkpoint");
    CHECK(x.cpu==y.cpu);
}
struct Pair {
    Lane a,b;
    Snapshot x,y;
    Edges visits;
    explicit Pair(const Cartridge& c,Mode mode=Mode::Standard):a(c,true,true,mode),b(c,false,true,mode){}
    void start(const Input& in) {a.start(in);b.start(in);}
    void check() {
        a.checkpoint(x);b.checkpoint(y);
        a.trace.compare(b.trace,a.frames+1);
        compare(x,y);
        b.trace.collect(visits);
    }
    void prove(const Input& in,unsigned end) {
        start(in);
        a.until(end);
        b.until(end);
        check();
    }
};
inline void save_edges(const fs::path& file,const Edges& edges) {
    std::ofstream f(file);
    for(auto [pc,to]:edges) f<<std::hex<<pc<<' '<<to<<'\n';
    f.close();
    CHECK(f);
}
} // namespace music_tests
