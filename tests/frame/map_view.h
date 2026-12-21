// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "map_motion.h"

namespace frame_tests {
inline void camera_edges(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    for(bool bounded:{false,true}) for(bool reload:{false,true})
        for(int delta:{-2,-1,1,2}) for(bool edge:{false,true}) {
            auto in=field_grid(0x8bba,0,0);
            const int bottom=bounded?288:512,right=bounded?192:512;
            const int y=!edge?(delta>0?31:32):delta>0?bottom-int(!bounded):0;
            const int x=!edge?(delta>0?31:32):delta>0?right-int(!bounded):0;
            put(in.state,0xf712,bounded,2);
            put(in.state,0xf734,reload,2);
            for(U p:{0xf718,0xf71c}) {
                put(in.state,p,y,2);put(in.state,p+2,x,2);
            }
            put(in.state,0xf724,delta,2);put(in.state,0xf726,delta,2);
            pair->prove(in,stop);
            const auto& s=pair->y.state;
            const bool moved=!reload && (!edge || !bounded);
            const int dy=moved?delta:0;
            const int flags=!moved?0:delta<0?5:10;
            for(U p:{0xf718,0xf71c})
                CHECK(s.word(p)==((y+dy)&511) && s.word(p+2)==((x+dy)&511));
            CHECK(s.byte(0xf728)==flags && s.byte(0xf72a)==flags);
            if(!reload) CHECK(s.word(0xf61e)==((y+dy)&255) && s.word(0xf622)==((x+dy)&511));
        }
    auto faster=field_grid(0x8bba,0,0);
    put(faster.state,0xf73c,1,2);
    put(faster.state,0xf724,1,2);put(faster.state,0xf726,2,2);
    pair->prove(faster,stop);
    const auto& s=pair->y.state;
    CHECK(s.word(0xf718)==2 && s.word(0xf71a)==4 && s.word(0xf71c)==1 && s.word(0xf71e)==2);
    std::cout<<"Wrapped, clamped, deferred and double-speed views matched at one and two pixels\n";
}

inline void view_strips(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    auto prepare=[](U pc) {
        auto in=field_grid(pc,0,0);
        put(in.state,0xf714,0xff6800);
        put(in.state,0xf718,480,2);put(in.state,0xf71a,480,2);
        put(in.state,0xf71c,0,2);put(in.state,0xf71e,0,2);
        for(U i=0;i<256;++i) {
            in.state.ram[0x9000+i]=B(i);
            in.state.ram[0xa800+i]=B(255-i);
        }
        for(U i=0;i<4096;++i) put(in.state,0x6800+2*i,0xa000+i,2);
        return in;
    };
    auto words=[&] {
        U count=0;
        for(const auto& op:pair->b.trace.events)
            if(op.kind==verification::Event::Main && op.a==0xc00000 && (op.d&256)) {
                CHECK(op.c==2 && op.pc>=0x8f36 && op.pc<=0x8f6c && (op.b&0xf000)==0xa000);
                ++count;
            }
        return count;
    };
    for(U layout:{0,0x4000,0x8000}) for(U mask:{0,1,2,4,8,9,15}) {
        auto in=prepare(0x8e00);
        put(in.state,0xf712,layout,2);
        in.state.ram[0xf728]=in.state.ram[0xf72a]=B(mask);
        pair->prove(in,stop);
        const auto& s=pair->y.state;
        CHECK(s.byte(0xf728)==(layout==0x8000?mask:0));
        CHECK(s.byte(0xf72a)==(layout==0x4000?mask:0));
        const U rows=bool(mask&1)+bool(mask&2),cols=bool(mask&4)+bool(mask&8);
        CHECK(words()==(layout?1:2)*(rows*256+cols*128));
    }
    auto full=prepare(0x9002);
    pair->prove(full,stop);
    CHECK(words()==4096);
    std::cout<<"Both complete pages and 21 row and column combinations matched, including flag consumption\n";
}

inline void terrain_changes(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    const auto& s=pair->y.state;
    for(bool change:{false,true}) {
        auto in=screen(0x9258);
        in.state.ram[0xc735]=change;
        in.state.ram[0x9000]=in.state.ram[0xa7ff]=in.state.ram[0xa800]=0x8b;
        pair->prove(in,stop);
        CHECK(s.byte(0x9000)==(change?0x89:0x8b) && s.byte(0xa7ff)==s.byte(0x9000));
        CHECK(s.byte(0xa800)==0x8b && s.byte(0x98c0)==(change?0x89:0));
        put(in.state,0xc640,3,2);
        if(change) in.state.ram[0xc028]=13;
        pair->prove(in,stop);
        for(U p:{0x9096,0x90ec,0x97b9,0x9ed0}) CHECK(s.byte(p)==(change?99:0));
        put(in.state,0xc640,100,2);
        in.state.ram[0xc747]=change;
        pair->prove(in,stop);
        CHECK(s.byte(0xa9b0)==(change?40:0));
    }
    for(U area:{0,1,2,3}) {
        auto in=screen(0x928e);
        in.state.ram[0xc72d+2*area]=1;
        pair->prove(in,stop);
        CHECK(pair->b.trace.reached(0x9302) && pair->b.trace.reached(0x9340));
        CHECK(pair->b.trace.reached(0x9322) || pair->b.trace.reached(0x933a));
    }
    auto in=screen(0x9302);
    in.cpu.a[1]=0xff9000;in.cpu.a[2]=0xff2000;
    U cursor=0x2000;
    for(U code:{0x010203,0x030442,0x0506aa}) {
        put(in.state,cursor,code,3);
        cursor+=3;
    }
    in.state.ram[cursor]=255;
    pair->prove(in,stop);
    for(U row=0;row<6;++row) for(U col=0;col<96;++col) {
        bool line=(row==1 && col>=2 && col<=4) || ((row==3 || row==4) && col==4);
        CHECK(s.byte(0x9000+row*96+col)==(line?0x87:row==5 && col==6?0xaa:0));
    }
    std::cout<<"Landscape switches, inventory condition, four world lists and both strides matched\n";
}

inline void area_load(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    for(U area:{0,1,3,4,12,13,17,37,64,65,100}) {
        auto in=screen(0x9064);
        in.cpu.ssp=0xfffdf8;
        put(in.state,in.cpu.ssp,stop);
        put(in.state,0xc640,area,2);
        put(in.state,0xc642,48,2);put(in.state,0xc644,96,2);
        put(in.state,0xf724,0x00010002);put(in.state,0xf728,0x03000400);
        pair->start(in);
        unsigned batches=0;
        while(pair->a.pc()!=stop) {
            CHECK(++batches<512);
            for(U i=0;i<4096 && pair->a.pc()!=stop;++i) {
                pair->a.m.step();pair->b.m.step();
            }
            pair->check();
            pair->a.trace={};pair->b.trace={};
        }
        const auto& s=pair->y.state;
        const U row=0x27c0a+area*20;
        const U h=cart.byte(row+1)>>4,w=cart.byte(row+1)&15;
        CHECK(s.word(0xf710)==(cart.byte(row)&15) && s.word(0xc658)==cart.byte(row)/128);
        CHECK(s.word(0xf720)==256*h && s.word(0xf722)==256*w);
        CHECK(s.word(0xcb06)==cart.byte(row+2) && s.word(0xcb08)==cart.byte(row+6));
        CHECK(s.longword(0xf72e)==cart.pointer(row+10) && s.longword(0xf736)==cart.pointer(row+14));
        CHECK(s.word(0xf732)==(cart.byte(row+10)&112?0x9000:0xa800));
        CHECK(s.word(0xf73c)==cart.byte(row+18)/128);
        CHECK(s.word(0xf71c)==(area?0:h*256-80) && s.word(0xf71e)==(area?0:w*256-64));
        CHECK(!s.longword(0xf724) && !s.longword(0xf728));
    }
    CHECK(pair->visits.contains({0x9136,0x5e0a}) && pair->visits.contains({0x9208,0x6b58}));
    std::cout<<"Eleven complete area loads matched with both layers, encounters, music, palette and initial view\n";
}
} // namespace frame_tests
