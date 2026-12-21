// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "music_pair.h"

namespace music_tests {
// All three machines reach the checkpoint independently. Re-run the
// suffix from each one's own checkpoint after its uninterrupted run.
struct Restore {
    Lane reference,converted,player;
    Snapshot original,changed,plain;
    Edges& visits;
    Restore(const Cartridge& c,Mode mode,Edges& checked)
        :reference(c,true,true,mode),converted(c,false,true,mode),player(c,false,false,mode),
         visits(checked){}
    void start(const Input& in,unsigned pc) {
        for(auto lane:{&reference,&converted,&player}) {
            lane->start(in);
            lane->until(pc);
        }
        reference.trace.compare(converted.trace);
        converted.trace.collect(visits);
    }
    void capture() {
        reference.checkpoint(original);
        converted.checkpoint(changed);
        player.checkpoint(plain);
        compare(original,changed);compare(original,plain);
        CHECK(changed.progress==plain.progress && converted.m.executions()==player.m.executions());
        CHECK(reference.trace.samples==player.trace.samples);
        CHECK(reference.trace.boundaries.size()==player.trace.boundaries.size());
        for(size_t i=0;i<reference.trace.boundaries.size();++i) {
            const auto& a=reference.trace.boundaries[i];
            const auto& b=player.trace.boundaries[i];
            if(a!=b) {
                const auto pos=reference.trace.latches.at(i);
                compare_steps({{pos.time,a,pos.pc,false}},{{pos.time,b,pos.pc,false}},pos);
            }
        }
    }
    void rewind() {
        reference.restore(original);
        converted.restore(changed);
        player.restore(plain);
    }
    template<class Run> void suffix(Run run) {
        auto end=std::make_unique<Snapshot>();
        auto advance=[&] {
            for(auto lane:{&reference,&converted,&player}) {
                lane->trace={};
                lane->recording=true;
                run(*lane);
            }
            reference.trace.compare(converted.trace,reference.frames+1);
            capture();
            converted.trace.collect(visits);
        };
        capture();
        auto x=std::make_unique<Snapshot>(original);
        auto y=std::make_unique<Snapshot>(changed);
        auto z=std::make_unique<Snapshot>(plain);
        const Counts before=converted.m.executions();
        advance();
        const Counts after=converted.m.executions();
        *end=changed;
        Trace expected=std::move(converted.trace);
        reference.restore(*x);
        converted.restore(*y);
        player.restore(*z);
        CHECK(converted.m.executions()==before && player.m.executions()==before);
        advance();
        CHECK(converted.m.executions()==after && player.m.executions()==after);
        expected.compare(converted.trace,converted.frames+1);
        compare(*end,changed);
        CHECK(end->progress==changed.progress);
    }
};

inline void deep_call(const Cartridge& cart,const fs::path& tape,const fs::path& output,Edges& visits) {
    auto test=std::make_unique<Restore>(cart,Mode::Worker,visits);
    const auto pad=Replay::load(tape,blank_save(),cart.id());
    CHECK(pad.original());
    for(auto lane:{&test->reference,&test->converted,&test->player}) {
        lane->recording=false;
        lane->pad=pad;
        lane->m.buttons(pad.at(0));
        while(lane->frames<2091) lane->m.step();
        lane->until(0xbaa56);
        CHECK(lane->frames==2091);
        lane->m.step();
        CHECK(lane->pc()==0xbaa92);
    }
    test->capture();
    const auto& s=test->original.state;
    const auto sp=test->reference.m.main().getISP();
    // Ten real sound returns up to and including the interrupt's call
    // to the driver. D6 was saved in the track scan between two of them.
    unsigned addr=sp;
    for(unsigned ret:{0xbaa5a,0xba906,0xba79a,0xba1fa,0xb9eee,0xb9a34,
                      0xb9a00,0xb992a,0xb98d8,0x5b0c}) {
        if(ret==0xb98d8) addr+=4;
        CHECK(s.longword(addr)==ret);
        addr+=4;
    }
    // The interrupt saved fifteen registers, then status and the PC.
    // Verify the four foreground calls all the way to the starting top.
    addr+=15*4;
    CHECK((s.word(addr)&0x2700)==0x2500 && s.longword(addr+2)==0x6b90);
    addr+=6;
    for(unsigned ret:{0x6c72,0xd580,0x89d0,0x2ac}) {
        CHECK(s.longword(addr)==ret);
        addr+=4;
    }
    CHECK(addr==0xfffe00);
    auto depth=test->changed.progress.depth;
    CHECK(depth==16);
    for(unsigned i=0;i<depth;++i) {
        const auto& f=test->changed.progress.stack[i];
        CHECK(f.kind==(!i?FrameKind::Root:i==5?FrameKind::Interrupt:FrameKind::Converted));
        if(i) CHECK(f.target==s.longword(f.sp));
        else CHECK(f.sp==0xfffe00 && !f.target && f.owner==Routine::Boot);
    }
    bool recorded=false;
    test->suffix([&](Lane& lane) {
        lane.until(0xba1fa);
        for(auto [pc,level]:{std::pair{0xba1fa,12}, {0xba1fc,11}, {0xb9a34,10}}) {
            CHECK(lane.pc()==unsigned(pc));
            if(&lane==&test->converted && !recorded) {
                const auto& p=lane.m.continuation();
                CHECK(p.depth==unsigned(level));
                std::ofstream out(output/("active-"+std::to_string(level)+".txt"));
                for(unsigned i=0;i<p.depth;++i) {
                    const auto& f=p.stack[i];
                    out<<std::hex<<i<<' '<<identity(f.owner)<<' '<<unsigned(f.kind)<<' '
                       <<f.entry<<' '<<f.pc<<' '<<f.target<<' '<<f.tail<<' '<<f.caller<<'\n';
                }
                out.close();
                CHECK(out);
            }
            if(level>10) lane.m.step();
        }
        if(&lane==&test->converted) recorded=true;
        lane.until(0x5b1a);
        lane.m.step();
    });
    CHECK(test->player.pc()==0x6b90 && test->plain.progress.depth==5);
    CHECK(test->converted.trace.reached(0xba1fa) && test->converted.trace.reached(0xba1fc));
    std::cout<<"Restored new game after 2091 boundaries, 15 stacked returns including 10 sound calls, "
             <<depth<<" tracked frames, matched through interrupt return\n";
}
} // namespace music_tests
