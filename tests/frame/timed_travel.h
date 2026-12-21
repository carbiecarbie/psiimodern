// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "transactions.h"

namespace frame_tests {
inline void fares_and_lessons(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    // Check the last remembered town, two accepted credentials,
    // an unusable one, and the case with only the present location.
    for(U worn:{0,41,42}) for(bool alive:{false,true}) for(bool other:{false,true}) {
        auto in=desk(15,2);
        auto& s=in.state;
        put(s,0xc658,1,2);
        put(s,0xc640,8,2);
        put(s,0xc002,alive,2);
        s.ram[0xc020]=B(worn);
        s.ram[0xc700]=8;
        s.ram[0xc70b]=other?4:0;
        pair->prove(in,0x83f0);
        const auto& result=pair->y.state;
        const bool admitted=alive && worn;
        CHECK(pair->b.trace.reached(0xd128)==admitted);
        CHECK(result.longword(0xde6a)==(admitted?(worn==41?120:60):0));
        CHECK(pair->b.trace.reached(0xcb0a)==(admitted && other));
        CHECK(pair->b.trace.reached(0xcafe)==(admitted && !other));
    }
    for(U area:{3,4,12}) for(bool yes:{false,true}) for(U cash:{59,60}) {
        auto in=desk(15,6);
        auto& s=in.state;
        put(s,0xde6a,60);
        put(s,0xc620,cash);
        put(s,0xde90,!yes,2);
        put(s,0xc640,8,2);
        put(s,0xded6,2,2);
        s.ram[0xf76a]=B(area);
        pair->prove(in,0x83f0);
        const auto& result=pair->y.state;
        const bool paid=yes && cash==60;
        CHECK(result.longword(0xc620)==(paid?0:cash) && result.word(0xc640)==(paid?area:8));
        CHECK(pair->b.trace.reached(0xd01c)==yes && pair->b.trace.reached(0xcb5a)==paid);
        if(paid) {
            if(area<4) CHECK(result.word(0xc642)==0x4f0 && result.word(0xc644)==0x3c0);
            else {
                const U p=0xcbbc+2*(area-4);
                CHECK(result.word(0xc642)==cart.byte(p)*16 && result.word(0xc644)==cart.byte(p+1)*16);
            }
        }
    }
    // A second lesson can charge the same fee. The stored technique
    // count changes only on the first visit.
    for(U member:{2,3}) {
        auto in=desk(12,10);
        auto& s=in.state;
        put(s,0xde60,member,2);
        pair->prove(in,0x83f0);
        const auto& end=pair->y.state;
        const U fee=end.longword(0xde6a);
        CHECK(fee==(member==2?2000:5000));
        put(s,0xde58,12,2);
        put(s,0xde6a,fee);
        for(bool yes:{false,true}) for(U cash:{fee-1,fee}) {
            put(s,0xde90,!yes,2);
            put(s,0xc620,cash);
            pair->prove(in,0x83f0);
            const bool paid=yes && cash==fee;
            CHECK(pair->b.trace.reached(0xd01c)==yes && end.longword(0xc620)==(paid?0:cash));
            CHECK(end.word(0xde58)==(paid?13:12));
        }
        put(s,0xde58,14,2);
        const U count=0xc026+member*64;
        for(bool learned:{false,true}) {
            s.ram[count]=learned?132:3;
            pair->prove(in,0x83f0);
            CHECK(end.byte(count)==132 && pair->b.trace.reached(0xc7ee)!=learned);
        }
    }
    std::cout<<"Station access, remembered destinations, fares and first and repeat lesson effects matched\n";
}

inline void timed_travel(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    // Compare the two palette paths through the fade, sprite updates
    // and the final countdown. No frame counter or wait is skipped.
    for(U area:{3,4}) {
        pair->visits.clear();
        auto in=screen(0xc5d8);
        in.cpu.sr=0x2500;
        in.cpu.ssp=0xfffdf8;
        in.state.image={};
        put(in.state,0xc640,area,2);
        put(in.state,0xf600,16,1);
        put(in.state,in.cpu.ssp,0x83f0);
        put(in.state,in.cpu.ssp+4,stop);
        put(in.state,stack,0);
        in.caller=0x83ec;
        in.state.ports.direction={64,64,64};
        pair->start(in);
        U batches=0,updates=0,starts=0,changes=0;
        while(pair->a.pc()!=0x83f0) {
            CHECK(++batches<1100);
            for(U k=0;k<4096 && pair->a.pc()!=0x83f0;++k) {
                auto pc=pair->a.pc();
                auto count=pair->a.m.state().word(0xf61a);
                pair->a.m.step();pair->b.m.step();
                if(pair->a.pc()==vertical_entry) continue;
                if(pc==0xc5d8) CHECK(pair->a.m.state().word(0xec00)==68);
                if(pc==0xc620) {CHECK(pair->a.pc()==0x304);++updates;}
                if(pc==0x5966) {CHECK(W(pair->a.m.main().getA(0))==0xec00);++starts;}
                if(pc==0x59a4) ++changes;
                if(pc==0xc62c && !count)CHECK(pair->a.m.state().word(0xf61a)==0);
            }
            pair->check();
            pair->a.trace={};pair->b.trace={};
        }
        CHECK(pair->visits.contains({0x78e,0x5966}) && pair->visits.contains({0x326,0x78e}));
        CHECK(pair->y.state.byte(0xf600)==12 && pair->y.state.word(0xf61a)==0);
        CHECK(pair->a.frames==141 && updates==120 && starts==51 && changes==51);
        CHECK(!pair->y.state.word(0xec00));
        std::cout<<area<<" area "<<pair->a.frames<<" frames "<<updates<<" updates "
                 <<starts<<" travel visits "<<changes<<" advances "<<pair->y.state.word(0xec00)<<" end\n";
    }
}
}
