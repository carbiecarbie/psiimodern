// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "town_tables.h"

namespace frame_tests {
inline void leader_return(const Cartridge& cart) {
    Edges edges;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,edges);
    for(bool room:{false,true}) for(bool alive:{false,true}) {
        const U resume=room?0x83f0:0x7d8e;
        auto in=town_update(room,room?0xaee4:0xd7be);
        if(room) {
            in.state.ram[0xc744]=1;
            in.state.ram[0xc028]=108;
            put(in.state,0xf760,18,2);
            put(in.state,0xde58,2,2);
        } else {
            put(in.state,0xde70,1,2);
            put(in.state,0xde6e,39,2);
        }
        put(in.state,0xc002,alive,2);
        put(in.state,0xc600,1,2);
        put(in.state,0xc60a,2,2);
        put(in.state,0xc082,1,2);
        put(in.state,0xde60,5,2);
        test->start(in,0xdda6);
        CHECK(test->reference.trace.reached(room?0xcf92:0xddee));
        test->capture();
        // The party scan is converted. On a miss it inherits the
        // leader test's caller, so both arms check that one slot.
        auto verify=[&](bool inherited) {
            auto& clean=test->changed;
            map_save(cart,clean);
            for(U n=0;n<5;++n) {
                auto bad=std::make_unique<Snapshot>(clean);
                auto& f=bad->progress.top();
                std::string_view why=inherited?"Invalid inherited exit":"Invalid inherited exit origin";
                switch(n) {
                case 0: f.caller=room?0x7d8a:0x83ec;break;
                case 1: f.entry=room?0xd7be:0xaee4;break;
                case 2: f.target=room?0x7d8e:0x83f0;put(bad->state,f.sp,f.target);break;
                case 3: put(bad->state,f.sp,f.target+2);why="Changed stacked return";break;
                case 4: f.next_sp-=2;break;
                }
                if(n!=3) map_save(cart,*bad,stale_call);
                Original::match_frames(*bad);
                map_save(cart,*bad,why);
            }
        };
        verify(false);
        reset_side(*test);
        test->suffix([&](Lane& l) {
            l.m.step();
            CHECK(l.pc()==(alive?0xdda8:party_entry) && l.m.main().getISP()==stack);
            if(l.original) return;
            auto p=l.m.continuation();
            CHECK(p.depth==2 && p.top().target==resume && p.top().sp==stack);
            if(alive) CHECK(!p.top().tail && p.top().owner==Routine::Town);
            else CHECK(p.top().kind==FrameKind::Converted && p.top().owner==Routine::Living &&
                       p.top().helper()==party_entry && p.top().tail==0xdda6);
        });
        if(!alive) verify(true);
        reset_side(*test);
        test->suffix([&](Lane& l) {
            l.until(alive?0xddae:party_return);
            CHECK(l.m.state().word(0xde60)==(alive?0:2));
            l.m.step();
            CHECK(l.pc()==resume && l.m.main().getISP()==stack+4);
            if(!l.original) CHECK(l.m.continuation().depth==1);
        });
        CHECK(edges.contains({0xddae,resume}) || !alive);
        CHECK(edges.contains({party_return,resume}) || alive);

        in.cpu.sr=0x2500;
        for(U at:{0xdda2u,0xdda6u,alive?0xdda8u:party_entry}) {
            test->start(in,at);
            test->capture();
            for(auto copy:{&test->original,&test->changed,&test->plain}) {
                copy->state.video.irq=true;
                copy->state.vertical.visible=copy->state.clock.now+1;
            }
            test->rewind();
            const auto next=at==0xdda2?0xdda6u:at==0xdda6?(alive?0xdda8u:party_entry):
                            alive?0xddaeu:0xddb4u;
            test->suffix([&](Lane& l) {
                l.m.step();
                CHECK(l.pc()==next);
                l.m.step();
                CHECK(l.pc()==vertical_entry);
            });
            for(U point:{0x5a94u,0xb9886u,0x5b16u,vertical_return}) {
                test->suffix([&](Lane& l){l.until(point);});
                map_save(cart,test->changed);
                auto bad=std::make_unique<Snapshot>(test->changed);
                bad->progress.stack[1].entry=room?0xd7be:0xaee4;
                Original::match_frames(*bad);
                map_save(cart,*bad,next==0xdda6?"Invalid inherited exit origin":
                         next>=party_entry?"Invalid inherited exit":"Stale converted call");
            }
            test->suffix([&](Lane& l) {
                l.m.step();
                CHECK(l.pc()==next && l.m.main().getISP()==stack);
                l.until(resume);
            });
        }
    }
    std::cout<<"Leader search, both callers and outcomes, twelve preemptions, saves and resets matched\n";
}
// Advance just the choice of mode and the final desk request twice.
// Supply the already-finished room setup between them. Preserve the
// real stack, time, flags, options, memory and call counters across
// the second request, including the first restart's lower root.
inline void desk_restarts(const Cartridge& cart) {
    Edges visits;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,visits);
    auto in=screen(0x29e);
    in.state.image={};
    in.cpu.ssp=desk_stack;
    in.cpu.usp=0x123456;
    in.cpu.sr=0x2504;
    in.state.ram[0xf600]=16;
    test->start(in,0x29e);
    test->capture();
    const Options options{Options::half,2,4};
    for(auto snap:{&test->changed,&test->plain}) {
        auto& p=snap->progress;
        CHECK(p.depth==1);
        p.top()={FrameKind::Root,Routine::Boot,{},0,0x206,0x29e,1,desk_stack,0,desk_stack};
        p.selected=options;
        Original::match_frames(*snap);
    }
    test->rewind();
    auto supply=[&](U pc) {
        test->capture();
        for(auto shot:{&test->original,&test->changed,&test->plain}) {
            auto& cpu=test->converted.source;
            cpu.restore(shot->cpu);
            auto values=cpu.registers();
            values.pc=pc;
            values.opcode=cart.word(pc);
            values.prefetch=cart.word(pc+2);
            cpu.initialize(values);
            cpu.setClock(shot->state.clock.now/m68k_cycle);
            Original::desk_registers(*shot,cpu);
            put(shot->state,0xf760,2,2);
            put(shot->state,0xde58,15,2);
            if(shot!=&test->original) {
                shot->progress.top().pc=pc;
                Original::match_frames(*shot);
            }
        }
        test->rewind();
    };
    for(U n=1;n<=2;++n) {
        const U expected=desk_stack-8*n;
        if(n>1) supply(0x29e);
        test->suffix([&](Lane& l) {
            l.until(0x8266);
            CHECK(l.m.main().getISP()==expected+4 && l.m.state().longword(expected+4)==0x2ac);
        });
        supply(0x83ec);
        test->suffix([&](Lane& l) {
            l.until(0xb654);
            CHECK(l.m.main().getISP()==expected && l.m.state().longword(expected)==0x83f0);
            if(!l.original) CHECK(l.m.continuation().depth==3);
        });
        for(U pc:{0xb654,0xb658,0xb65e,0xb660}) {
            CHECK(test->reference.pc()==pc);
            map_save(cart,test->changed);
            auto bad=std::make_unique<Snapshot>(test->changed);
            put(bad->state,expected,0x7d8e);
            map_save(cart,*bad,"Changed stacked return");
            *bad=test->changed;
            bad->progress.top().caller=0x7d8a;
            Original::match_frames(*bad);
            map_save(cart,*bad,"Invalid service restart state");
            if(pc!=0xb654) {
                for(U k=0;k<(pc==0xb660?3u:pc==0xb65e?2u:1u);++k) {
                    *bad=test->changed;
                    auto& cpu=test->converted.source;
                    cpu.restore(bad->cpu);
                    if(!k) cpu.setSR(0x2704);
                    if(k==1) cpu.setA(0,0);
                    if(k==2) cpu.setUSP(0);
                    Original::desk_registers(*bad,cpu);
                    map_save(cart,*bad,"Invalid service restart state");
                }
            }
            reset_side(*test);
            test->suffix([&](Lane& l) {
                const auto before=l.m.executions();
                CHECK(l.m.main().getUSP()==(n==1 && pc!=0xb660?0x123456:desk_stack));
                l.m.step();
                CHECK(l.m.main().getSR()==0x2700 && l.m.main().getISP()==expected);
                if(pc>=0xb65e) CHECK(l.m.main().getUSP()==desk_stack);
                if(pc==0xb660) {
                    CHECK(l.pc()==0x206 && !l.m.state().resets);
                    CHECK(l.m.state().longword(expected)==0x83f0 && l.m.state().longword(expected+4)==0x2ac);
                    if(l.original) return;
                    auto p=l.m.continuation();
                    CHECK(p.depth==1 && p.top().kind==FrameKind::Root && p.top().sp==expected);
                    CHECK(p.selected==options && !p.victory);
                    auto want=before.cancelled;
                    for(auto key:{Routine::Boot,Routine::Room,Routine::Town}) ++want[unsigned(key)];
                    CHECK(l.m.executions().cancelled==want);
                    CHECK(l.m.executions().entries[unsigned(Routine::Boot)]==before.entries[unsigned(Routine::Boot)]+1);
                }
            });
        }
    }
    CHECK(visits.contains({0xb660,0x206}) && visits.contains({0xb446,0xb654}));
    std::cout<<"Two desk restarts with distinct supervisor depths, saved registers and settings matched\n";
}
} // namespace frame_tests
