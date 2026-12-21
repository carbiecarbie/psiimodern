// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "map_exit.h"

namespace frame_tests {
inline std::vector<U> map_draws(const music_tests::Trace& trace) {
    std::vector<U> out;
    for(auto& event:trace.steps) if(!event.interrupt && event.pc==0x6bb8)
        out.push_back(event.state.d[1]);
    return out;
}

// Supply the next call without borrowing state from the other console.
inline void map_next(music_tests::Pair& pair,U pc,U record=0,U end=stop) {
    for(auto l:{&pair.a,&pair.b}) {
        auto next=screen(pc);
        next.state=l->m.state();
        next.cpu.a[0]=record;
        put(next.state,stack,stop);
        l->start(next);
        l->until(end);
    }
    pair.check();
}

// Follow the actual producer, then feed the resulting records to the
// full 64-record update. Keep the accompanying event in original code.
inline void delayed_pair(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    auto in=screen(0x7e02);
    in.state.ram[0xc710]=14;
    put(in.state,0xe40e,240,2);
    pair->prove(in,stop);
    auto& s=pair->y.state;
    CHECK(s.word(0xe40e)==256 && s.word(0xec00)==44 && s.word(0xde70)==1 && s.word(0xde6e)==55);
    CHECK(pair->b.trace.reached(0x803e) && pair->b.trace.reached(0x8050));
    CHECK(s.word(0xec8a)==s.word(0xec4a)+8 && s.word(0xec4e)==s.word(0xec8e));
    for(U address:{0xec40,0xec80}) CHECK(s.word(address)==69 && !s.word(address+34));
    for(U tick=0;tick<76;++tick) {
        map_next(*pair,0x7d7e,0,0x7d86);
        std::vector<U> records;
        for(auto& step:pair->b.trace.steps)
            if(!step.interrupt && step.pc==0x59fa) records.push_back(step.state.a[0]&65535);
        CHECK(records==std::vector<U>({0xec40,0xec80}));
        for(U address:records) {
            if(tick==75) {
                for(U i=0;i<64;++i) CHECK(!s.byte(address+i));
                continue;
            }
            CHECK(s.word(address+34)==(tick<26?1:2));
            CHECK(s.word(address+40)==(tick<26?25-tick:W(95-2*(tick-26))));
        }
    }
    CHECK(pair->visits.contains({0x792,0x59fa}) && pair->visits.contains({0x326,0x792}));
    for(U pc:{0x5a12,0x5a3a,0x5a54}) CHECK(pair->visits.contains({pc,pc+region(pc)->size}));
    std::cout<<"Both delayed objects matched from creation through 76 full updates and removal\n";
}

inline void scripted_motion(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    for(B request:{2,3}) {
        auto in=screen(0x809c);
        in.state.ram[0xc711]=request;
        put(in.state,0xf71c,0x180,2);
        put(in.state,0xf71e,0x340,2);
        put(in.state,0xf636,0x12345678);
        pair->prove(in,stop);
        const auto& s=pair->y.state;
        auto draws=map_draws(pair->b.trace);
        CHECK(draws.size()==2 && draws[0]!=draws[1] && draws[1]==0x1d9bc9f8);
        CHECK(s.longword(0xf636)==draws.back());
        CHECK(s.longword(0xf61c)==(request==2?0x00810083u:0x81u));
        CHECK(s.longword(0xf620)==(request==2?0x01430141u:0x00010141u));
        CHECK(s.byte(0xc711)==(request==2?0:3) && s.word(0xf734)==(request==2?65535:0));
    }
    for(int x:{-1,0,1}) for(int y:{-1,0,1}) {
        auto in=screen(0x809c);
        in.state.ram[0xc711]=7;
        put(in.state,0xf71c,128,2);put(in.state,0xf71e,320,2);
        put(in.state,0xc648,128+x,2);put(in.state,0xc64a,320+y,2);
        put(in.state,0xf720,512,2);put(in.state,0xf722,512,2);
        put(in.state,0xf780,9,2);
        pair->prove(in,stop);
        const auto& s=pair->y.state;
        CHECK(s.word(0xf724)==W(x) && s.word(0xf726)==W(y));
        CHECK(s.word(0xf71c)==128+x && s.word(0xf71e)==320+y);
        CHECK(pair->b.trace.reached(0x8bba)==bool(x||y));
        if(!x && !y) CHECK(s.word(0xde70)==1 && s.word(0xde6e)==9 && s.word(0xf780)==10);
    }
    CHECK(pair->visits.contains({0x81ca,0x8bba}) && pair->visits.contains({0x81d0,0x8bba}));
    for(B action:{4,5,6}) for(bool busy:{false,true}) {
        auto in=screen(0x809c);
        in.state.ram[0xc711]=action;
        for(U source:{0xf748,0xc64c}) {
            put(in.state,source,16,2);put(in.state,source+2,17,2);put(in.state,source+4,18,2);
        }
        put(in.state,action==4?0xf61a:0xde10,busy,2);
        pair->prove(in,stop);
        const auto& s=pair->y.state;
        CHECK(s.word(0xc640)==(!busy && action!=6?16:0));
        if(!busy && action!=6)
            CHECK(s.word(0xc642)==17 && s.word(0xc644)==18 && s.word(0xf734)==65535);
        if(action==6) CHECK(s.word(0xde70)==!busy && s.word(0xde6e)==(busy?0:46));
    }
    std::cout<<"Two draws for each shake, nine camera positions and deferred events matched\n";
}

inline void map_encounters(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    auto optional=std::make_unique<Lane>(cart);
    auto snapshot=std::make_unique<Snapshot>();
    for(bool scripted:{false,true}) for(bool step:{false,true}) for(U seed:{17,25}) {
        auto in=map_update(0x7d9c);
        put(in.state,0xcb06,1,2);put(in.state,0xcb08,2,2);
        put(in.state,0xcb0a,step,2);put(in.state,0xcb0c,80,2);
        put(in.state,0xe40a,8,2);put(in.state,0xe40e,8,2);
        put(in.state,0xf636,seed);
        if(scripted) {
            in.state.ram[0xc711]=8;
            for(U i=0;i<4;++i) put(in.state,0xc72c+i*2,0x101,2);
        }
        const bool fight=step && seed==25;
        pair->prove(in,scripted || fight ? 0x2ac:0x7d6a);
        const auto& s=pair->y.state;
        CHECK(s.byte(0xf600)==(scripted || fight?20:12));
        CHECK(s.word(0xcb00)==(fight?cart.byte(0x23dfa):scripted?0x101:0));
        const auto expected=step?(seed==17?0x02b902b9u:0x04010401u):seed;
        const auto draws=map_draws(pair->b.trace);
        CHECK(draws.size()==step && s.longword(0xf636)==expected);
        CHECK(!step || draws[0]==expected);
        CHECK(pair->b.trace.reached(0x8212)==scripted && pair->b.trace.reached(0x11716)==step);
        CHECK(pair->b.trace.reached(0x11800)==fight);
        if(scripted || fight) {
            for(auto l:{&pair->a,&pair->b}) l->until(0x634e);
            pair->check();
            CHECK(pair->b.trace.reached(0x84cc) && s.longword(stack)==0x2ac);
        }

        // The winning roll is one, which also passes the quarter threshold.
        optional->start(in);
        optional->checkpoint(*snapshot);
        snapshot->progress.selected.encounters=Options::quarter;
        optional->restore(*snapshot);
        optional->until(scripted || fight?0x2ac:0x7d6a);
        CHECK(optional->m.state().word(0xcb00)==(fight?cart.byte(0x23dfa):scripted?0x101:0));
        CHECK(optional->m.state().byte(0xf600)==(fight || scripted?20:12));
        CHECK(map_draws(optional->trace)==draws);
        CHECK(optional->trace.reached(0x8212)==scripted);

        // Changing the cutoff cannot suppress a script or skip a draw.
        optional->start(in);
        optional->checkpoint(*snapshot);
        snapshot->progress.selected.encounters=Options::off;
        optional->restore(*snapshot);
        optional->until(scripted?0x2ac:0x7d6a);
        const auto& off=optional->m.state();
        CHECK(off.byte(0xf600)==(scripted?20:12) && off.word(0xcb00)==(scripted?0x101:0));
        CHECK(map_draws(optional->trace)==draws && off.longword(0xf636)==expected);
        CHECK(!optional->trace.reached(0x11800) && optional->trace.reached(0x8212)==scripted);
        if(scripted) {
            optional->until(0x634e);
            CHECK(optional->trace.reached(0x84cc) && off.word(0xcb00)==0x101);
        }
    }
    CHECK(pair->visits.contains({0x7da0,0x116ba}) && pair->visits.contains({0x11806,0x7da6}));
    for(U blocker:{0xde10,0xde04,0xc72c,0xc72e,0xc730,0xc732}) {
        auto in=screen(0x809c);
        in.state.ram[0xc711]=8;
        for(U i=0;i<4;++i) put(in.state,0xc72c+2*i,0x101,2);
        put(in.state,blocker,1,2);
        pair->prove(in,stop);
        const auto& s=pair->y.state;
        CHECK(!s.word(0xcb00) && !pair->b.trace.reached(0x8212));
        CHECK(s.byte(0xc711)==(blocker>=0xde00?8:0));
    }
    std::cout<<"Field decision order, exact encounter draws and scripted battles with random encounters off matched\n";
}
} // namespace frame_tests
