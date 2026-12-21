// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "interrupt.h"

namespace frame_tests {
inline Input screen(U entry,unsigned row=225) {
    Input in(entry);
    in.cpu.sr=0x271f;
    auto& v=in.state.video;
    v.row=v.line=row;
    v.slot=0;
    v.vblank=row>=224;
    v.crossed_top=row<224;
    v.control(0x8174);
    v.control(0x8c01);
    v.control(0x8f02);
    v.control(0x855c);
    put(in.state,0xf610,0x8134,2);
    return in;
}

inline void streams(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    constexpr U source=0xff2000,dest=0xff3000;
    for(U count:{0,1,2,3,127}) for(U last:{0x80,0x81,0xff}) {
        auto in=screen(0x5f04);
        in.cpu.a[0]=source;in.cpu.a[4]=dest;
        U cursor=source;
        auto byte=[&](U value){put(in.state,cursor++,value,1);};
        std::array<B,32> want{};
        U covered=0;
        byte(count);
        for(U n=0;n<count;++n) {
            U bits=n==0?0x80050001:n==1?0xfe00ff80:0xffffffff;
            byte(111+n);
            put(in.state,cursor,bits);
            cursor+=4;
            covered|=bits;
            for(U i=0;i<32;++i) if(bits&(0x80000000u>>i)) want[i]=B(111+n);
        }
        for(U i=0;i<32;++i) if(!(covered&(0x80000000u>>i))) byte(want[i]=B(i+1));
        byte(last);
        pair->prove(in,stop);
        CHECK(pair->b.m.main().getA(0)==cursor && pair->b.m.main().getA(4)==dest+32);
        for(U i=0;i<32;++i) CHECK(pair->y.state.byte(dest+i)==want[i]);
        CHECK(!pair->y.state.byte(dest+32));
    }
    for(U groups:{0,1,15,16,17}) for(bool blocked:{false,true}) {
        auto in=screen(0x5f74);
        put(in.state,0xf7c0,source);
        in.state.ram[0xf794]=blocked;
        for(U i=0;i<groups;++i) for(U n=0;n<32;++n)
            put(in.state,source+33*i+1+n,i+n+1,1);
        put(in.state,source+33*groups,0x80,1);
        pair->prove(in,stop);
        auto& result=pair->y.state;
        CHECK(result.byte(0xf790)==(blocked?0:std::min(16u,groups)));
        CHECK(result.byte(0xf792)==(!blocked && groups<16));
        CHECK(result.longword(0xf7c0)==source+(!blocked && groups>=16 ? 16*33:0));
        if(!blocked) for(U i=0;i<std::min(16u,groups);++i)
            for(U j=0;j<32;++j) CHECK(result.byte(0xf400+32*i+j)==i+j+1);
    }
    std::cout<<"15 literal, mask and stop combinations, 10 staging limits matched\n";
}

inline void drain(const Cartridge& cart) {
    Edges edges;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,edges);
    bool mid_transfer=false;
    for(U groups:{0,1,16}) for(bool last:{false,true}) {
        auto in=screen(0x6018,222);
        in.state.ram[0xf790]=groups;
        in.state.ram[0xf792]=last;
        put(in.state,0xf7c0,0xff2200);
        put(in.state,0xf7c6,0xfff0,2);
        for(U i=0;i<24;++i) in.state.ram[0xf7c8+i]=B(1+i);
        for(U i=0;i<512;++i) in.state.ram[0xf400+i]=B(1+19*i);
        test->start(in,groups?0x605c:0x606e);
        if(groups) CHECK(test->converted.m.state().video.full());
        test->suffix([&](Lane& l) {
            l.until(stop);
            auto& s=l.m.state();
            CHECK(!s.byte(0xf790) && !s.byte(0xf792));
            if(last) {
                for(U i=0;i<24;++i) CHECK(s.byte(0xf7c0+i)==1+i);
            } else {
                CHECK(s.longword(0xf7c0)==0xff2200 && s.word(0xf7c6)==W(0xfff0+32*groups));
            }
            for(U i=0;i<32*groups;++i) CHECK(s.video.ram[(0xfff0+i)&65535]==B(1+19*i));
            if(groups==16) {
                CHECK(l.trace.pictures.size()==1);
                auto& frame=l.trace.pictures.front();
                CHECK(frame.byte(0xf790)>0 && frame.byte(0xf790)<16);
                mid_transfer=true;
            }
        });
    }
    CHECK(mid_transfer && edges.contains({0x6084,0x6d82}));
    std::cout<<"FIFO stall, VRAM wrap, queue advance and active transfer boundary matched after restore\n";
}

inline void tile_rows(const Cartridge& cart) {
    Edges edges;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,edges);
    // A synthetic prefix or a literal escape gives eight identical
    // pixels per row. The XOR version alternates the result with zero.
    for(bool delta:{false,true}) for(U bits:{1,8,13}) {
        auto in=screen(0x60ac);
        constexpr U src=0xff1000;
        in.cpu.a[0]=src;
        put(in.state,src,delta?0x8001:1,2);
        U cursor=src+2;
        if(bits!=13) {
            put(in.state,cursor++,0x8b,1);
            put(in.state,cursor++,0x70+bits,1);
            put(in.state,cursor++,0,1);
        }
        put(in.state,cursor++,255,1);
        if(bits==13) for(U i=0;i<104;++i) {
            if(0x1ffb&(1u<<(12-i%13))) in.state.ram[(cursor&65535)+i/8]|=B(128>>(i%8));
        }
        auto& v=in.state.video;
        v.control(0x4400);v.control(0);
        test->start(in,0x6136);
        test->suffix([&](Lane& lane){
            lane.until(stop);
            CHECK(lane.m.main().registers().d==in.cpu.d && lane.m.main().registers().a==in.cpu.a);
            for(U i=0;i<32;++i)
                CHECK(lane.m.state().video.ram[0x400+i]==(delta && (i&4)?0:0xbb));
        });
    }
    for(bool delta:{false,true}) {
        auto in=screen(0x6136);
        in.cpu.a[3]=delta?0x618e:0x6184;
        in.cpu.a[4]=0xff3200;in.cpu.a[5]=1;
        in.cpu.d[4]=0x1234ff44;in.cpu.d[2]=0x80013344;
        test->start(in,0x6136);
        test->suffix([&](Lane& lane) {
            lane.until(stop);
            CHECK(lane.m.main().getA(4)==0xff3204);
            CHECK(lane.m.state().longword(0x3200)==(in.cpu.d[4]^(delta?in.cpu.d[2]:0)));
        });
    }
    for(U pc:{0x616e,0x6178,0x6184,0x618e}) CHECK(edges.contains({0x6136,pc}));
    std::cout<<"Short, exact and escaped tile prefixes, four output paths and checkpoint replay matched\n";
}

inline void color_steps(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    for(U entry:{0x6220,0x6286,0x6302,0x636c}) for(U bank=0;bank<8;++bank) {
        auto in=screen(entry);
        put(in.state,0xf628,63,2);
        std::array<W,64> target{};
        for(U i=0;i<64;++i) {
            W color=(bank<<9)|((i/8)<<5)|((i&7)<<1);
            W from=entry==0x6220?0:entry==0x6302?0xeee:color;
            target[i]=entry==0x6286?0:entry==0x636c?0xeee:color;
            put(in.state,0xfb00+2*i,from,2);
            put(in.state,0xfb80+2*i,target[i],2);
        }
        for(U step=0;step<21;++step) {
            pair->prove(in,stop);
            for(U i=0;i<64;++i) {
                U at=0xfb00+2*i;
                W before=in.state.word(at),after=pair->y.state.word(at);
                int diff=std::abs(int(after)-int(before));
                CHECK(diff==2 || diff==32 || diff==512 || (!diff && before==target[i]));
                if(step==20) CHECK(after==target[i]);
                put(in.state,at,after,2);
            }
        }
    }
    for(U phase:{0,8,64,0xfff8}) {
        auto in=screen(0x6ae0);
        put(in.state,0xf632,phase,2);
        pair->prove(in,stop);
        CHECK(pair->y.state.word(0xe000)==(phase?0:8));
        CHECK(pair->y.state.word(0xf632)==W(phase==0xfff8?phase:phase-8));
    }
    std::cout<<"All 512 colors across four 21-pass transitions and four ending phases matched\n";
}

inline void display_boundary(const Cartridge& cart) {
    Edges edges;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,edges);
    bool granted=false,waiting=false;
    for(unsigned row:{219,220,221,222,223}) {
        auto in=screen(0x6b8c,row);
        // The generic test stack overlaps the end of the sprite list.
        in.cpu.ssp=0xfffe00;
        put(in.state,in.cpu.ssp,stop);
        auto& v=in.state.video;
        v.irq=true;
        in.state.vertical.raise(0);
        in.state.ram[0xf62a]=36;
        put(in.state,0xf61c,0x01020203);
        put(in.state,0xf620,0x00040007);
        for(U i=0;i<640;++i) in.state.ram[0xf800+i]=B(i*19+7);
        for(U i=0;i<64;++i) put(in.state,0xfb00+2*i,0x222*i,2);
        test->start(in,0x5a90);
        test->suffix([&](Lane& lane){
            lane.until(stop,60000);
            const auto& display=lane.m.state().video;
            CHECK(display.scroll[0]==0x102 && display.scroll[1]==0x203);
            CHECK(display.word(0xbc00)==W(-4) && display.word(0xbc02)==W(-7));
            for(U i=0;i<64;++i) CHECK(display.palette[i]==((0x222*i)&0xeee));
            for(U i=0;i<640;++i) CHECK(display.ram[0xb800+i]==B(i*19+7));
            CHECK(lane.trace.pictures.size()==1);
            granted|=lane.trace.pictures.front().video.granted;
        });
        U n=0;
        for(auto& e:test->converted.trace.events)
            if(e.kind==verification::Event::VideoBus && e.a==VideoEvent::Source) {
                CHECK(e.c==(n<64?0xfffb00+2*n:0xfff800+2*(n-64)));
                ++n;
            }
        CHECK(n==64+320);
    }
    auto in=screen(0x6b8c,223);
    in.state.ram[0xf62a]=32;
    test->start(in,0x6b90);
    test->suffix([&](Lane& lane){
        lane.until(stop,60000);
        CHECK(lane.trace.pictures.size()==1);
        // The working PC may already be on an extension or refill.
        // Use the instruction which actually crossed the boundary.
        for(auto& e:lane.trace.events) if(e.kind==verification::Event::Pad)
            waiting|=e.pc==0x6b90 || e.pc==0x6b94;
    });
    CHECK(granted);
    CHECK(waiting);
    std::cout<<"Scroll, palette and sprite order matched across a display boundary during DMA and wait\n";
}
} // namespace frame_tests
