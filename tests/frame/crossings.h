// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "display.h"

namespace frame_tests {
// Supply an outer mode using a real startup slot. A nested original
// call has a physical return but no new record in the dispatcher.
inline void mode_helper(Restore& test,U slot) {
    test.capture();
    for(auto snap:{&test.changed,&test.plain}) {
        auto& p=snap->progress;
        CHECK(!p.depth);
        p.push({FrameKind::Root,Routine::Boot,{},0,0x206,0x2ac,0,stack+8,0,stack+8});
        p.push({FrameKind::Helper,Routine::None,{},0x2a8,slot,test.reference.pc(),0,
                stack+4,0x2ac,test.reference.m.main().getISP(),slot});
        Original::match_frames(*snap);
    }
    test.rewind();
}

// Interrupt reset on the instruction following a captured boundary.
// Check cancellations independently of normal exits and discards.
inline void reset_side(Restore& test) {
    test.capture();
    auto x=std::make_unique<Snapshot>(test.original);
    auto y=std::make_unique<Snapshot>(test.changed);
    auto z=std::make_unique<Snapshot>(test.plain);
    for(auto s:{&test.original,&test.changed,&test.plain})
        s->state.reset_at=s->state.clock.now+m68k_cycle;
    test.rewind();
    test.suffix([](Lane& l) {
        const auto before=l.m.executions();
        auto cancelled=before.cancelled;
        auto& p=l.m.continuation();
        for(U i=0;i<p.depth;++i)
            if(p.stack[i].owner!=Routine::None) ++cancelled[unsigned(p.stack[i].owner)];
        l.m.step();
        const auto& after=l.m.executions();
        CHECK(l.pc()==0x206 && !p.depth && after.cancelled==cancelled);
        CHECK(before.exits==after.exits && before.abandoned==after.abandoned);
        l.m.step();
        if(!l.original) CHECK(p.depth==1 && p.stack[0].kind==FrameKind::Root);
    });
    test.reference.restore(*x);
    test.converted.restore(*y);
    test.player.restore(*z);
}

// Reconstruct the two physical callers of the registered room service.
inline void room_caller(Restore& test) {
    test.capture();
    for(auto snap:{&test.changed,&test.plain}) {
        auto& p=snap->progress;
        CHECK(p.depth==1 && p.top().owner==Routine::Town);
        auto service=p.top();
        p.pop();
        p.push({FrameKind::Root,Routine::Boot,{},0,0x206,0x2ac,0,stack+8,0,stack+8});
        p.push({FrameKind::Converted,Routine::Room,{},0x2a8,0x2ce,0x83f0,0,
                stack+4,0x2ac,stack+4,0x2ce});
        service.entry=0xaee4;
        service.caller=0x83ec;
        p.push(service);
        Original::match_frames(*snap);
    }
    test.rewind();
}

inline void reject_text(const Cartridge& cart,const Snapshot& saved) {
    CHECK(saved.progress.depth && saved.progress.stack[saved.progress.depth-1].owner==Routine::Text);
    for(U n=0;n<9;++n) {
        auto bad=std::make_unique<Snapshot>(saved);
        auto& f=bad->progress.top();
        std::string_view why;
        switch(n) {
        case 0: f.target^=2;why="Changed stacked return";break;
        case 1: f.caller|=0xff000000;why="Unregistered caller";break;
        case 2: f.caller=0xfd6c;why="Stale converted call";break;
        case 3: f.entry=0xfd54;why="Stale converted call";break;
        case 4: f.tail=0x8aa8;why="Stale routine tail";break;
        case 5: f.owner=Routine::Selection;why="Invalid continuation owner";break;
        case 6: f.next_sp-=4;why="Incorrect resume address";break;
        case 7: f.depth++;why="Broken routine continuation";break;
        case 8: f.pc|=0x1000000;why="Invalid continuation owner";break;
        }
        reject_checkpoint(cart,*bad,stale_call);
        Original::match_frames(*bad);
        reject_checkpoint(cart,*bad,why);
    }
}

inline void crossings(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    U branches=0,probes=0,resets=0;
    for(auto e:window_transfers()) {
        const bool conditional=e.kind==Flow::ConditionalTail;
        branches+=conditional;
        std::vector<U> targets{e.expected_return};
        if(e.source==0xfd74) targets.push_back(0xffe4);
        if(e.source==0x9546) targets={0x5ba4,0x5bae,0x5c0e,0x86aa};
        for(U resume:targets) for(U flags=0;flags<=unsigned(conditional);++flags) {
            auto in=screen(e.source);
            // A fall-through into the service selector already carries
            // the first legal phase when the room stays open.
            if(conditional && (e.source==0xc8a4 || e.source==0xcee4)) in.cpu.d[1]=1;
            in.cpu.sr=flags?0x271f:0x2700;
            if(e.tail()) put(in.state,stack,resume);
            if(e.source==0x9546 && resume!=0x86aa) in.caller=resume-4;
            if(e.source==0x8aa8 || e.source==0xd35e || e.source==0xd436 ||
               e.source==0xd4b4 || e.source==0xd4f4) in.caller=resume-4;
            if(e.source==0xfd74) in.caller=resume==0xfd10 ? 0xfd0e : 0xffe0;
            const bool nested=e.source==0xb402;
            if(e.source==0x9546 && resume==0x86aa) {
                // The foreground battle call creates the window frame.
                in.cpu.pc=0x86a6;
                in.cpu.ssp=stack+4;
                put(in.state,0xde04,1,2);
                put(in.state,0xde10,0x8001,2);
            }
            put(in.state,stack+4,nested?0x2ac:stop);
            test->start(in,e.source);
            if(nested) room_caller(*test);
            const bool reset=nested || (conditional && resume==0x7d8a) || e.source==0x10efc ||
                             e.source==0x8aa8 || e.source==0x9c0c || e.source==0x105fe || e.source==0xfd74 || e.source==0x8992 ||
                             e.source==0xd35e || e.source==0x9546 || e.source==0xf7cc ||
                             e.source==0x89d0 || e.source==0xad1a;
            if(reset) reset_side(*test);
            auto initial=test->converted.m.continuation();
            auto counts=test->converted.m.executions();
            test->suffix([&](Lane& l) {
                const auto before=l.m.executions();
                l.m.step();
                const auto after=l.m.main().getISP();
                CHECK(e.allows(l.pc(),stack,after,l.m.state().longword(after)));
                if(l.original) return;
                auto p=l.m.continuation();
                if(e.falls(l.pc())) {
                    CHECK(initial.depth==p.depth);
                    if(p.depth) CHECK(p.top().pc==e.fallthrough && p.top().next_sp==stack);
                } else if(region(e.destination)) {
                    CHECK(p.depth && p.top().owner==region(e.destination)->owner);
                    CHECK(p.top().target==resume && p.top().sp==after);
                    if(entrance(e.source)) CHECK(p.top().caller==e.source);
                    if(region(e.source) && e.tail()) {
                        CHECK(p.depth==initial.depth && p.top().tail==e.source);
                        CHECK(p.top().sp==initial.top().sp && after==stack);
                        const auto& now=l.m.executions();
                        CHECK(now.exits[unsigned(initial.top().owner)]==
                              before.exits[unsigned(initial.top().owner)]+1);
                        CHECK(now.entries[unsigned(p.top().owner)]==before.entries[unsigned(p.top().owner)]+1);
                    }
                    if(e.source==0xad1a) CHECK(after==stack-4 && p.depth==initial.depth+1 &&
                                              p.top().caller==e.source && p.top().target==0xad1e);
                    if(nested) CHECK(p.depth==3 && p.stack[1].pc==resume && p.stack[1].next_sp==stack+4);
                    if(e.source==0x9546 && !nested) CHECK(p.depth==initial.depth);
                } else if(region(e.source)) {
                    CHECK(p.top().kind==FrameKind::Helper && p.top().helper()==e.destination);
                    CHECK(p.depth==initial.depth+(e.kind==Flow::Call));
                }
            });
            const auto dest=test->converted.pc();
            if(e.falls(dest)) {
                const auto& after=test->converted.m.executions();
                if(!region(e.source)) CHECK(counts==after);
                CHECK(counts.entries==after.entries && counts.exits==after.exits &&
                      counts.transfers==after.transfers);
            }
            if(e.source==0xfd74 && resume==0xfd10) reject_text(cart,test->changed);
            if(reset) {reset_side(*test);resets+=2;}
            ++probes;
        }
        CHECK(seen.contains({e.source,e.destination}));
        if(conditional) CHECK(seen.contains({e.source,e.fallthrough}));
    }
    CHECK(branches==57 && probes==257);
    std::cout<<probes<<" boundary cases, both paths of "<<branches<<" branches, "
             <<resets<<" reset sides and 18 checkpoint faults checked\n";
}
} // namespace frame_tests
