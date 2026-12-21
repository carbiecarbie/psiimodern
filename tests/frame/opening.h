// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "startup.h"

namespace frame_tests {
inline void effects(const Cartridge& cart) {
    Edges edges;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,edges);
    constexpr U record=0xffe000;
    auto animate=[&](Input& in) {
        in.cpu.a[0]=record;
        test->start(in,in.cpu.pc+6);
        test->suffix([](Lane& l){l.until(stop);});
        in.state.ram=test->plain.state.ram;
    };
    for(U button:{0,128,1,16,32,64}) {
        auto in=screen(0x58b2);
        in.state.ram[0xf602]=button;
        animate(in);
        CHECK(in.state.word(record+34)==bool(button&127));
        if(button&127) {
            for(unsigned n=1;n<=40;++n) {
                animate(in);
                CHECK(in.state.byte(record+2)==(n>=23 && n<40?18:16));
            }
            CHECK(in.state.word(record+38)==40);
        }
    }
    auto fixed=screen(0x5928);
    animate(fixed);
    CHECK(fixed.state.word(record+34)==1);
    animate(fixed);
    auto motion=screen(0x5966);
    for(U i=0;i<=50;++i) {
        animate(motion);
        U phase=i/5;
        CHECK(motion.state.word(record+36)==phase);
        CHECK(motion.state.word(record+10)==128+cart.byte(0x59e4+2*phase));
        CHECK(motion.state.word(record+14)==128+cart.byte(0x59e5+2*phase));
        CHECK(motion.state.byte(record+2)==(i==50?1:16));
    }
    auto delayed=screen(0x59fa);
    animate(delayed);
    for(U n=0;n<26;++n) {
        animate(delayed);
        CHECK(delayed.state.word(record+34)==(n==25?2:1));
    }
    for(U n=0;n<48;++n) {
        animate(delayed);
        CHECK(delayed.state.word(record+40)==W(93-n*2));
        CHECK(delayed.state.word(record+50)==((n+1)&3));
    }
    animate(delayed);
    CHECK(delayed.state.byte(record+2)==1);
    for(U pc:{0x58b8,0x592e,0x596c,0x5a00}) {
        auto site=region(pc);
        for(U slot=0;slot<site->slots;++slot) CHECK(edges.contains({pc,site->slot(slot)}));
        auto in=screen(pc-6);
        in.cpu.a[0]=record;
        put(in.state,record+34,64,2);
        reject_input(cart,in,pc-2);
    }
    std::cout<<"Nine animation slots, Start exclusion, coordinate stream and double decrement matched\n";
}

inline void party_records(const Cartridge& cart) {
    Edges edges;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,edges);
    auto in=screen(0x8aac);
    test->start(in,0x8ad4);
    test->suffix([&](Lane& l) {
        l.until(stop);
        auto& s=l.m.state();
        for(U n=0;n<8;++n) {
            U data=cart.pointer(cart.pointer(0x8abe)+n*4);
            U record=0xc000+64*n;
            CHECK(s.word(record+10)==cart.byte(data));
            for(U i=0;i<2;++i) {
                CHECK(s.word(record+2+i*4)==cart.byte(data+4+i));
                CHECK(s.word(record+4+i*4)==cart.byte(data+4+i));
            }
            for(U i=0;i<6;++i) CHECK(s.word(record+16+2*i)==cart.byte(data+6+i));
            CHECK(s.word(record+28)==cart.byte(data+11) && s.word(record+30)==cart.byte(data+12));
            CHECK(s.byte(record+37)==(cart.byte(data+13)>>4) && s.byte(record+38)==(cart.byte(data+13)&15));
        }
    });
    // Re-entry keeps the existing party. A fresh game goes through
    // initialization before clearing the object table.
    for(bool returning:{false,true}) {
        auto menu=screen(0x8946);
        // Party initialization clears work through $FFFBFF.
        menu.cpu.ssp=0xfffe00;
        put(menu.state,menu.cpu.ssp,stop);
        put(menu.state,0xf760,returning,2);
        put(menu.state,0xc620,12345);
        test->start(menu,0x894a);
        test->suffix([&](Lane& l) {
            l.until(0x8950);
            auto& s=l.m.state();
            CHECK(s.longword(0xc620)==(returning?12345:200));
            if(!returning) {
                for(U i=0;i<6;++i)
                    CHECK(s.byte(0xc640+i)==s.byte(0xc646+i) && s.byte(0xc640+i)==s.byte(0xc64c+i));
            }
        });
    }
    CHECK(edges.contains({0x8aa8,0xad3e}) && edges.contains({0xad4a,0x8950}));
    std::cout<<"Eight ROM stat records, initialization, re-entry and original text handoff matched\n";
}
} // namespace frame_tests
