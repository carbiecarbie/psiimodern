// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "map_events.h"

namespace frame_tests {
inline void map_population(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    const auto& s=pair->y.state;
    // Check the table up to its first list. Stop before special arrivals
    // have a chance to replace any of the ordinary records.
    U most=0,empty=0,first=65535;
    for(U area=0;area<112;++area) {
        const U offset=cart.word(0xc34+2*area);
        first=std::min(first,offset);
        U cursor=0xc34+offset;
        auto in=screen(0xa6e);
        put(in.state,0xc640,area,2);
        pair->prove(in,0xab6);
        U count=0;
        while(count<32 && cart.word(cursor)) {
            const auto header=cart.word(cursor);
            const U record=0xe800+count*64;
            CHECK(s.word(record)==20+(header>>10) && s.word(record+46)==(header&1023));
            CHECK(s.word(record+10)==cart.word(cursor+2) && s.word(record+14)==cart.word(cursor+4));
            ++count;
            cursor+=6;
        }
        CHECK(pair->b.m.main().getA(3)==0xffffe800+64*count);
        most=std::max(most,count);
        empty+=!count;
    }
    CHECK(first==224 && most==23 && empty);
    auto full=screen(0xa7e);
    full.cpu.a[2]=0xff2000;
    for(U i=0;i<33;++i) put(full.state,0x2000+i*6,0x400+i,2);
    pair->prove(full,0xab6);
    CHECK(s.word(0xefee)==31 && !s.word(0xf000) && pair->b.m.main().getA(2)==0xff20c0);

    for(U owned:{0,1,2}) for(bool script:{false,true}) {
        auto in=screen(0xa6e);
        in.state.ram[0xc716]=B(owned);
        in.state.ram[0xc710]=script;
        put(in.state,0xc654,176,2);put(in.state,0xc656,128,2);
        pair->prove(in,stop);
        CHECK(pair->b.trace.reached(0xad0)==(owned && !script));
        if(owned && !script)
            CHECK(s.word(0xe800)==34 && s.word(0xe80a)==128 && s.word(0xe80e)==176);
    }
    for(U area=4;area<=9;++area) for(U counter=0;counter<=7;++counter) {
        auto in=screen(0xa6e);
        put(in.state,0xc640,area,2);
        put(in.state,0xc606,counter,2);
        in.state.ram[0xc716]=2;
        pair->prove(in,stop);
        const bool progress=area!=4 && counter==area-(area<7?4:3);
        CHECK(s.word(0xc606)==counter+progress && s.byte(0xc700+area)==area);
        CHECK(s.word(0xc654) && s.word(0xc656));
    }
    for(bool item:{false,true}) {
        auto in=screen(0xa6e);
        put(in.state,0xc640,14,2);
        if(item) {
            in.state.ram[0xc027]=2;
            put(in.state,0xc028,0xfc15,2);
        }
        pair->prove(in,stop);
        CHECK(pair->b.trace.reached(0xd02e) && pair->b.trace.reached(0xae9c)==item);
        CHECK(pair->b.trace.reached(0x5e0a)==item && s.word(0xf750)==item);
        if(item) CHECK(s.byte(0xc027)==1 && s.byte(0xc028)==21 && s.word(0xde70)==1);
    }
    for(U flags=0;flags<4;++flags) {
        auto in=screen(0xa6e);
        put(in.state,0xc640,17,2);
        in.state.ram[0xc78e]=flags&1;
        in.state.ram[0xc78f]=flags>>1;
        pair->prove(in,stop);
        CHECK(pair->b.trace.reached(0xbd8)==!(flags&1) && pair->b.trace.reached(0xbf6)==!(flags&2));
        // Both optional writes use the same position in this list.
        CHECK(s.word(0xea80)==(flags==3?0:57) && !s.word(0xeac0));
        CHECK(s.word(0xeaae)==(flags==3?0:flags==2?0x20e:0x20f));
    }
    for(bool cleared:{false,true}) {
        auto in=screen(0xa6e);
        put(in.state,0xc640,99,2);in.state.ram[0xc745]=cleared;
        pair->prove(in,stop);
        CHECK(s.word(0xe800)==(cleared?0:57));
    }
    std::cout<<"112 placement lists, capacity, vehicle, towns, two special arrivals and shared slot matched\n";
}

inline void map_graphics(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    U cases=0;
    for(U entry:{0x11808,0x1183a}) for(U travel:{0,1,2})
        for(U mask:{0,1,42,85,127}) for(U pose=0;pose<12;++pose) {
            auto in=screen(entry);
            const U count=entry==0x11808?4:7;
            put(in.state,0xc600,count-1,2);
            put(in.state,0xc640,travel==2,2);
            put(in.state,0xc652,travel!=0,2);
            for(U i=0;i<count;++i) {
                put(in.state,0xc608+i*2,i,2);
                put(in.state,0xc002+i*64,(mask>>i)&1,2);
                put(in.state,0xe400+i*64,1,2);
                put(in.state,0xe424+i*64,pose,2);
            }
            for(U i=0x3000;i<0x6800;++i) in.state.ram[i]=B((i>>7)^i);
            pair->prove(in,stop);
            const auto& s=pair->y.state;
            U visible=0;
            if(entry!=0x11808 || travel!=1) for(U i=0;i<count;++i) if(mask&(1u<<i)) {
                const U pattern=cart.pointer(0x118c8+i*4);
                const U source=pattern+32*std::int8_t(cart.byte(0x118e8+pose));
                CHECK(s.byte(0xe402+64*visible)==0 && s.byte(0xe408+64*visible)==(pattern>>24));
                for(U n=0;n<256;++n) CHECK(s.byte(0xd600+256*visible+n)==in.state.byte(source+n));
                ++visible;
            }
            for(U i=visible;i<count;++i) CHECK(s.byte(0xe402+64*i)==2);
            CHECK(pair->b.m.main().getA(4)==0xffffd600+visible*256);
            ++cases;
        }
    CHECK(cases==360);
    std::cout<<cases<<" party picture combinations matched with skipped members and both entry points\n";
}

inline void map_barriers(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    const auto& s=pair->y.state;
    constexpr U record=0xffffe800;
    for(U pc:{0x55a2,0x55de}) for(bool hidden:{false,true}) {
        auto in=screen(pc);
        in.cpu.a[0]=record;
        in.state.ram[0xe803]=hidden;
        pair->prove(in,stop);
        CHECK(s.word(0xe822)==!hidden && s.word(0xe82c)==(hidden?0:pc==0x55a2?9:7));
    }
    for(U pc:{0x561c,0x567c}) for(U bank:{0,1}) for(U flag:{0,1,127,128,129,255}) {
        auto in=screen(pc);
        in.cpu.a[0]=record;
        put(in.state,0xe82e,bank*256+8,2);
        in.state.ram[0xc718]=bank?1:B(flag);
        in.state.ram[0xc788]=bank?B(flag):1;
        put(in.state,0xf710,bank,2);
        pair->prove(in,stop);
        CHECK(s.word(0xe822)==1 && s.word(0xe824)==bool(flag&127));
        CHECK(s.word(0xe82c)==(pc==0x561c?4:13));
    }
    for(U pc:{0x56c2,0x575e}) for(bool open:{false,true}) {
        auto in=screen(pc);
        in.cpu.a[0]=record;
        put(in.state,0xe82e,9,2);
        in.state.ram[0xc719]=open?128:0;
        pair->prove(in,stop);
        CHECK(s.word(0xe82c)==6 && s.word(0xe822)==(open?3:1));
        if(open) {
            CHECK(s.word(0xe824)==(pc==0x56c2?2:3));
            map_next(*pair,pc,record);
            CHECK(!s.word(0xe82c) && !s.word(0xe82e));
        }
    }
    auto door=screen(0x56c2);
    door.cpu.a[0]=record;
    put(door.state,0xe822,2,2);
    put(door.state,0xe826,15,2);
    put(door.state,0xe82c,6,2);
    pair->prove(door,stop);
    for(U tick=1;tick<=33;++tick) {
        if(tick>1) map_next(*pair,door.cpu.pc,record);
        CHECK(s.word(0xe824)==tick/16 && s.word(0xe822)==(tick<32?2:3));
        CHECK(s.word(0xe82c)==(tick==33?0:6));
    }
    for(U free:{0,7,15,16}) {
        auto in=screen(0x575e);
        in.cpu.a[0]=0xffffec00;
        for(U i=0;i<16;++i) if(i!=free) put(in.state,0xe800+64*i,1,2);
        put(in.state,0xec22,2,2);
        put(in.state,0xec0a,120,2);put(in.state,0xec0e,88,2);
        pair->prove(in,stop);
        CHECK(s.word(0xec22)==(free==16?2:3));
        if(free==16) CHECK(!pair->b.trace.reached(0x57de));
        else {
            U slot=0xe800+64*free;
            CHECK(s.word(slot)==43 && s.word(slot+10)==120 && s.word(slot+14)==88);
        }
    }
    for(U flags=0;flags<4;++flags) {
        auto water=screen(0x580a);
        water.cpu.a[0]=record;
        water.state.ram[0xc737]=flags&1;
        water.state.ram[0xc735]=flags>>1;
        pair->prove(water,stop);
        CHECK(s.byte(0xe802)==(flags&1?0:2));
        for(U n=0;n<9;++n) {
            map_next(*pair,water.cpu.pc,record);
            CHECK(s.word(0xe822)==(flags&1?flags==3?2:1:0));
            if(flags&1) {
                const U table=(flags==3 && n)?0x58ac:0x454a;
                CHECK(s.word(0xe824)==cart.byte(table+(n&3)) && s.word(0xe832)==((n+1)&3));
            }
        }
    }
    std::cout<<"Blocking shapes, chest flag banks, two door stages, full record list and water cycles matched\n";
}
} // namespace frame_tests
