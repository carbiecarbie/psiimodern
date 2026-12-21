// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "map_calls.h"

namespace frame_tests {
inline Input map_update(U pc,B mode=12) {
    auto in=screen(pc);
    in.state.image={};
    in.state.ram[0xf600]=mode;
    in.caller=0x2a8;
    put(in.state,stack,0x2ac);
    return in;
}

// The startup call owns the same slot until the map returns or gives
// it to the defeat screen. The two other exits retain the usual caller.
inline void map_exits(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    auto start=screen(0x29e);
    start.state.ram[0xf600]=12;
    test->start(start,0x2c6);
    test->suffix([](Lane& l){
        auto before=l.m.executions();
        l.m.step();
        CHECK(l.pc()==0x7c14 && l.m.main().getISP()==stack-4);
        CHECK(l.m.state().longword(stack-4)==0x2ac);
        const auto& after=l.m.executions();
        CHECK(before.entries==after.entries && before.exits==after.exits && before.transfers==after.transfers);
        if(!l.original) {
            auto p=l.m.continuation();
            CHECK(p.depth==2 && !p.top().tail && p.top().entry==0x2c6 && p.top().caller==0x2a8);
        }
    });
    for(B mode:{0,12,16,20}) {
        auto in=map_update(0x7dec,mode);
        test->start(in,0x7df2);
        test->capture();
        map_save(cart,test->changed);
        auto corrupt=[&](U changes) {
            const auto& clean=test->changed;
            for(U kind=0;kind<changes;++kind) {
                auto bad=std::make_unique<Snapshot>(clean);
                auto& f=bad->progress.top();
                std::string_view why;
                bool given=f.kind==FrameKind::Helper;
                // After the handoff the converted defeat screen holds the
                // field's slot through the inherited exit.
                const bool inherited=!given && f.tail==0x7df2;
                switch(kind) {
                case 0: f.entry=0x2be;break;
                case 1: f.caller=0x2aa;break;
                case 2:
                    f.target|=0x1000000;
                    put(bad->state,f.sp,f.target);
                    break;
                case 3: f.tail=0x9546;why=given?"Invalid helper origin":"Stale routine tail";break;
                case 4: bad->state.ram[f.sp&65535]^=1;why="Changed stacked return";break;
                case 5: f.next_sp-=2;why=given?"Incorrect resume address":"Invalid inherited exit origin";break;
                case 6: f.tail=0;why="Invalid helper origin";break;
                }
                if(why.empty()) why=given?"Invalid helper origin":"Invalid field mode caller";
                if(inherited) {
                    constexpr std::string_view reasons[]{"Invalid inherited exit","Invalid inherited exit",
                        "Invalid inherited exit","Stale routine tail","Changed stacked return",
                        "Incorrect resume address","Invalid continuation owner"};
                    why=reasons[kind];
                }
                if(kind<4 || kind>=5) map_save(cart,*bad,stale_call);
                Original::match_frames(*bad);
                map_save(cart,*bad,why);
            }
        };
        corrupt(6);
        reset_side(*test);
        test->suffix([&](Lane& l){
            auto before=l.m.executions();
            l.m.step();
            CHECK(l.pc()==(mode?0x7df6:0x87ac) && l.m.main().getISP()==stack);
            CHECK(l.m.state().longword(stack)==0x2ac);
            if(l.original) return;
            auto p=l.m.continuation();
            auto expected=before.transfers;
            CHECK(p.depth==2 && p.top().entry==0x2c6 && p.top().target==0x2ac);
            // The defeat screen is converted. It keeps the field's caller.
            CHECK(p.top().kind==FrameKind::Converted && p.top().tail==(mode?0:0x7df2));
            if(!mode) CHECK(p.top().owner==Routine::Combat && p.top().helper()==0x87ac);
            CHECK(expected==l.m.executions().transfers);
        });
        map_save(cart,test->changed);
        if(!mode) corrupt(7);
        reset_side(*test);
        test->suffix([&](Lane& l) {
            if(!mode) {
                l.until(0x87bc);
                CHECK(l.m.state().byte(0xd004)==0x95 && l.m.main().getISP()==stack);
            } else if(mode==12) l.until(0x7d6a);
            else {
                l.until(0x2ac);
                CHECK(l.m.main().getISP()==stack+4);
                l.until(mode==20?0x84cc:0x8266);
                CHECK(l.m.main().getISP()==stack && l.m.state().longword(stack)==0x2ac);
            }
        });
    }
    CHECK(seen.contains({0x7df2,0x87ac}) && seen.contains({0x7df2,0x7df6}) &&
          seen.contains({0x7e00,0x2ac}) && seen.contains({0x2d6,0x84cc}));

    // Start at the last countdown with the slot left by the taken arm.
    auto last=screen(0x88a2);
    put(last.state,stack,0x2ac);
    put(last.state,0xf61a,1,2);
    test->start(last,0x88a2);
    test->capture();
    for(auto copy:{&test->changed,&test->plain}) {
        auto& p=copy->progress;
        // A directed start in converted code makes a provisional frame.
        // Replace it with the routes the field and its exit left.
        CHECK(p.depth==1 && p.top().owner==Routine::Combat && !p.top().caller);
        p.depth=0;
        p.push({FrameKind::Root,Routine::Boot,{},0,0x206,0x2ac,0,stack+4,0,stack+4});
        p.push({FrameKind::Converted,Routine::Combat,{},0x2a8,0x2c6,0x88a2,0,stack,0x2ac,stack,0x7df2});
        Original::match_frames(*copy);
    }
    test->rewind();
    test->suffix([](Lane& l){l.until(0x88b2);});
    test->suffix([](Lane& l){
        l.m.step();
        CHECK(l.pc()==0x2ac && l.m.main().getISP()==stack+4);
        if(!l.original) CHECK(l.m.continuation().depth==1);
    });
    CHECK(seen.contains({0x88b2,0x2ac}));
    std::cout<<"Local field entry, both exit arms, transfers, resets and inherited return matched\n";
}

inline void paused_exit(const Cartridge& cart) {
    Edges visits;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,visits);
    for(B mode:{0,20}) for(U pc:{0x7dec,0x7df2,0x87ac}) {
        if(pc==0x87ac && mode) continue;
        auto in=map_update(0x7dec,mode);
        in.cpu.sr=0x2500;
        test->start(in,pc);
        test->capture();
        for(auto copy:{&test->original,&test->changed,&test->plain}) {
            copy->state.video.irq=true;
            copy->state.vertical.visible=copy->state.clock.now+1;
        }
        test->rewind();
        const U next=pc==0x7dec?0x7df2:pc==0x87ac?0x87b2:mode?0x7df6:0x87ac;
        test->suffix([&](Lane& l){
            l.m.step();
            CHECK(l.pc()==next && l.m.main().sampled_level()==6);
            l.m.step();
            CHECK(l.pc()==vertical_entry && l.m.state().longword(stack-4)==next);
        });
        for(U to:{0x5a94u,0xb9886u,0x5b16u,vertical_return}) {
            test->suffix([&](Lane& l){l.until(to);});
            map_save(cart,test->changed);
            auto bad=std::make_unique<Snapshot>(test->changed);
            bad->progress.stack[1].entry=0x2ce;
            Original::match_frames(*bad);
            map_save(cart,*bad,next>=0x87ac?"Invalid inherited exit":"Invalid field mode caller");
        }
        test->suffix([&](Lane& l) {
            l.m.step();
            CHECK(l.pc()==next && l.m.main().getISP()==stack);
            l.until(mode?0x2ac:0x87bc);
        });
    }
    std::cout<<"Five interruptions around the field exit, before and after the handoff, matched\n";
}

// Replay the common defeat screen without skipping its fade, DMA or
// delay. Keep the real supervisor stack clear of the video buffers.
inline void defeat_screen(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    auto in=map_update(0x7dec,0);
    in.cpu.sr=0x2500;
    in.cpu.ssp=0xfffdfc;
    put(in.state,in.cpu.ssp,0x2ac);
    put(in.state,stack,0);
    in.state.ports.direction={64,64,64};
    pair->start(in);
    U batches=0;
    bool pressed=false;
    while(pair->a.pc()!=0x2ac) {
        CHECK(++batches<700);
        for(U k=0;k<4096 && pair->a.pc()!=0x2ac;++k) {
            if(pair->a.pc()==0x8890 && !pressed) {
                for(auto l:{&pair->a,&pair->b}) {
                    l->pad.limit=500;
                    l->pad.changes={{0,0},{pair->a.frames+1,32}};
                }
                pressed=true;
            }
            pair->a.m.step();pair->b.m.step();
        }
        pair->check();
        pair->a.trace={};pair->b.trace={};
    }
    CHECK(pressed && pair->a.frames==187 && pair->b.m.main().getISP()==0xfffe00);
    CHECK(pair->visits.contains({0x7df2,0x87ac}) && pair->visits.contains({0x88b2,0x2ac}));
    CHECK(pair->y.progress.depth==1 && pair->y.progress.top().kind==FrameKind::Root);
    std::cout<<pair->a.frames<<" uninterrupted defeat frames and return through the original slot matched\n";
}

inline void map_joins(const Cartridge& cart) {
    Edges visits;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,visits);
    U taken=0,kept=0;
    for(U pc:{0xd88a,0xdfa4,0xe0a6,0xe550,0xe7c4,0xe982}) {
        const auto gate=window_transfer(pc);
        CHECK(!entrance(pc) && gate && gate->tail() && gate->accepts(0x7d8e));
        for(U path=0;path<=U(gate->kind==Flow::ConditionalTail);++path) {
            auto in=screen(pc);
            in.state.image={};
            in.cpu.sr=path?0x2704:0x2700;
            in.caller=0x7d8a;
            put(in.state,stack,0x7d8e);
            put(in.state,stack+4,stop);
            test->start(in,pc);
            test->capture();
            CHECK(test->changed.progress.top().owner==Routine::Town && test->changed.progress.top().entry==0xd7be);
            map_save(cart,test->changed);
            reset_side(*test);
            test->suffix([&](Lane& l){
                l.m.step();
                CHECK(l.m.main().getISP()==stack && l.m.state().longword(stack)==0x7d8e);
                CHECK(l.pc()==(path?pc+4:pc==0xdfa4?0xad3e:0x110c6));
                if(l.original) return;
                auto p=l.m.continuation();
                CHECK(p.depth==2 && p.stack[0].pc==0x7d8e && p.stack[0].next_sp==stack+4);
                CHECK(p.top().sp==stack && p.top().target==0x7d8e);
                CHECK(p.top().kind==FrameKind::Converted && p.top().caller==0x7d8a);
                if(path) CHECK(p.top().owner==Routine::Town && !p.top().tail);
                else CHECK(p.top().owner==region(gate->destination)->owner && p.top().tail==pc);
            });
            map_save(cart,test->changed);
            reset_side(*test);
            if(path) {++kept;continue;}
            test->suffix([](Lane& l) {
                l.until(0x7d8e);
                CHECK(l.m.main().getISP()==stack+4);
                if(!l.original) CHECK(l.m.continuation().depth==1);
            });
            ++taken;
        }
    }
    CHECK(taken==6 && kept==3);

    // A service now has its own registered return to the room.
    auto nested=screen(0x83ec);
    nested.state.image={};
    nested.cpu.ssp=stack+4;
    put(nested.state,stack+4,0x2ac);
    test->start(nested,0x83ec);
    test->suffix([](Lane& l){
        l.until(0xaf02);
        CHECK(l.m.main().getISP()==stack && l.m.state().longword(stack)==0x83f0);
        if(!l.original) CHECK(l.m.continuation().depth==2);
    });
    map_save(cart,test->changed);
    auto wrong=std::make_unique<Snapshot>(test->changed);
    put(wrong->state,stack,0x83f4);
    map_save(cart,*wrong,"Changed stacked return");
    test->suffix([](Lane& l){
        l.m.step();
        CHECK(l.pc()==0x83f0 && l.m.main().getISP()==stack+4);
        l.m.step();
        CHECK(l.pc()==0xf5ac && l.m.main().getISP()==stack);
    });
    // The converted work-area builder makes an internal call with a
    // real return and its own frame.
    auto builder=screen(0xaf8e);
    builder.state.image={};
    test->start(builder,0xf570);
    test->capture();
    auto built=test->changed.progress;
    CHECK(built.depth==3 && built.stack[1].owner==Routine::Turns && built.stack[1].entry==0xf550 &&
          built.top().entry==0xf570 && built.top().target==0xf568);
    CHECK(test->changed.state.longword(stack-8)==0xf568);
    map_save(cart,test->changed);
    *wrong=test->changed;
    put(wrong->state,stack-8,0xf56a);
    map_save(cart,*wrong,"Changed stacked return");
    test->suffix([](Lane& l){l.until(0xaf92);CHECK(l.m.main().getISP()==stack);});
    std::cout<<"Six interaction tails, three local paths, room and nested returns matched\n";
}
} // namespace frame_tests
