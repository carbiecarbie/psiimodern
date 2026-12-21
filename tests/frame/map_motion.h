// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "map_objects.h"

namespace frame_tests {
inline Input field_grid(U pc,U x,U y,U record=0xffffe400) {
    auto in=screen(pc);
    in.cpu.a[0]=record;
    put(in.state,record+10,x,2);
    put(in.state,record+14,y,2);
    put(in.state,record+30,y,2);
    put(in.state,record+32,x,2);
    put(in.state,0xf720,512,2);
    put(in.state,0xf722,512,2);
    put(in.state,0xf732,0x9000,2);
    put(in.state,0xf72e,0xff8000);
    put(in.state,0xf736,0xff7000);
    in.state.ram[0x7000]=255;
    return in;
}

// Reuse a directed input with acceleration enabled. A vehicle, NPC,
// blocked step or floor effect must still match the unmodified console.
inline void unchanged_at_speed(const Cartridge& cart,const Input& input,const ConsoleState& expected,U end=stop) {
    auto lane=std::make_unique<Lane>(cart);
    lane->start(input);
    auto snap=std::make_unique<Snapshot>();
    lane->checkpoint(*snap);
    snap->progress.selected={1,1,1,4,true,true};
    lane->restore(*snap);
    lane->until(end,120000);
    CHECK(lane->m.state()==expected);
}

inline void map_contact(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    U cases=0;
    for(int y:{-1,0,15,16,31,32,255,256}) for(int x:{-1,0,15,16,31,32,511,512}) {
        auto in=field_grid(0x6de8,0,0);
        put(in.state,0xf720,256,2);
        in.cpu.a[1]=0xffff9000;
        in.cpu.d[4]=W(y);in.cpu.d[5]=W(x);
        for(U i=0;i<128;++i) in.state.ram[0x9000+i]=B(i*5+7);
        pair->prove(in,stop);
        auto& cpu=pair->b.m.main();
        const U row=y&255,col=x&511;
        const U index=(row/32)*16+col/32;
        CHECK(cpu.getA(1)==0xff8000+in.state.byte(0x9000+index));
        CHECK(W(cpu.getD(1))==((row&16?2:0)+(col&16?1:0)));
        CHECK(W(cpu.getD(4))==row && W(cpu.getD(5))==col);
        ++cases;
    }
    for(U part=0;part<4;++part) for(U mask:{0,1,16,17}) for(bool other:{false,true}) {
        auto in=field_grid(0x6d9c,128+16*(part&1),128+8*(part&2),other?0xffffe800:0xffffe400);
        in.state.ram[0x8000]=B(mask<<part);
        pair->prove(in,stop);
        CHECK(pair->b.trace.reached(0x71d0)==!(mask&1));
        CHECK(pair->b.trace.reached(0x6e4e)==(!other && mask==17));
        auto& cpu=pair->b.m.main();
        if(!(mask&1)) CHECK(!cpu.getD(4));
        else if(other || mask==1) CHECK(cpu.getD(2)==U(-1));
        else CHECK(cpu.getD(4)==U(-1));
        ++cases;
    }
    // Meet a 16 by 16 box exactly on each edge, then miss by one pixel.
    for(U direction=0;direction<4;++direction) for(int delta:{-16,-15,0,15,16})
        for(bool horizontal:{false,true}) for(bool active:{false,true}) {
            const U actor=0xffffe400,other=0xffffefc0;
            auto in=field_grid(0x71d0,128,128,actor);
            in.cpu.d[0]=0xa5123456;
            in.cpu.d[6]=direction;
            const U box=0x7278+direction*4;
            const int x=136+std::int8_t(cart.byte(box));
            const int y=136+std::int8_t(cart.byte(box+2));
            put(in.state,other,1,2);
            put(in.state,other+2,active?128:0,1);
            put(in.state,other+44,4,2);
            put(in.state,other+32,x+(horizontal?delta:0),2);
            put(in.state,other+30,y+(horizontal?0:delta),2);
            pair->prove(in,stop);
            const bool hit=active && delta>=-15 && delta<=15;
            CHECK(pair->b.m.main().getD(4)==(hit?U(-2):0));
            CHECK(pair->b.m.main().getD(0)==0xa5123456);
            CHECK(!hit || pair->b.m.main().getA(1)==other);
            ++cases;
        }
    CHECK(cases==176);
    std::cout<<cases<<" wrapped destinations, passability bits and exact contact edges matched\n";
}

inline void map_transitions(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    const auto& s=pair->y.state;
    // Put a nonmatching entry before the one the leader can reach.
    for(U action:{0,1,2}) for(U destination:{17,55,62}) for(bool eligible:{false,true}) {
        auto in=field_grid(0x6d9c,32,16);
        in.state.ram[0x8000]=0x44;
        put(in.state,0x7000,0x1010,2);
        put(in.state,0x7006,0x0102,2);
        put(in.state,0x7008,action*256+destination,2);
        put(in.state,0x700a,0x0304,2);
        in.state.ram[0x700c]=255;
        in.state.ram[0xc712]=eligible;
        put(in.state,0xc002,eligible,2);
        pair->prove(in,stop);
        unchanged_at_speed(cart,in,s);
        if(action==1 && (destination==55 || destination==62) && !eligible) {
            CHECK(pair->b.m.main().getD(4)==U(-1) && !s.word(0xf734));
            CHECK(s.word(0xde70)==(destination==55));
        } else if(!action || (action==1 && destination==62)) {
            CHECK(s.word(0xc640)==destination && s.word(0xc642)==48 && s.word(0xc644)==64);
            CHECK(s.word(0xf734)==65535 && s.word(0xc64e)==16 && s.word(0xc650)==32);
        } else {
            CHECK(s.byte(0xf600)==16 && !s.word(0xf734));
            CHECK(s.word(0xf760)==action && s.word(0xf762)==destination);
            CHECK(s.word(0xf764)==3 && s.word(0xf766)==4);
        }
    }
    for(U area:{21,22}) for(U y:{255,256}) {
        auto in=field_grid(0x6f56,8,y);
        put(in.state,0xf710,3,2);put(in.state,0xc640,area,2);
        in.state.ram[0x8000+80]=255;
        for(U i=0;i<256;++i) in.state.ram[0x9000+i]=80;
        pair->prove(in,stop);
        unchanged_at_speed(cart,in,s);
        CHECK(s.word(0xc640)==area-1 && s.word(0xf734)==65535);
        CHECK(s.word(0xc642)==(area==21?192:y<256?160:544));
        CHECK(s.word(0xc644)==(area==21?96:y<256?832:704));
    }
    for(U y:{536,537}) for(bool closed:{false,true}) {
        auto in=field_grid(0x6f56,8,8);
        put(in.state,0xf710,6,2);
        put(in.state,0xe40e,y,2);
        in.state.ram[0x8000+51]=255;
        in.state.ram[0x9000]=51;
        in.state.ram[0xc747]=closed;
        pair->prove(in,stop);
        CHECK(s.word(0xf734)==(!closed && y==536?65535:0));
        CHECK(s.byte(0xc710)==(!closed && y==536?14:0));
    }
    auto hazard=field_grid(0x6f56,8,8);
    put(hazard.state,0xf710,3,2);
    hazard.state.ram[0x9000]=99;
    hazard.state.ram[0x8000+99]=16;
    put(hazard.state,0xc600,2,2);
    put(hazard.state,0xc60a,1,2);
    put(hazard.state,0xc60c,2,2);
    put(hazard.state,0xc002,1,2);
    put(hazard.state,0xc042,3,2);
    pair->prove(hazard,stop);
    CHECK(pair->b.trace.reached(0x7108) && !pair->b.trace.reached(0x7110) && s.word(0xc002)==1);
    put(hazard.state,0xe430,1,2);
    pair->start(hazard);
    for(auto lane:{&pair->a,&pair->b}) lane->until(stop,120000);
    pair->check();
    unchanged_at_speed(cart,hazard,s);
    CHECK(!s.word(0xe430) && !s.word(0xc002) && s.word(0xc042)==2 && !s.word(0xc082));
    CHECK(s.word(0xde70)==1 && !s.word(0xde60) && s.word(0xde6e)==48);
    CHECK(pair->b.trace.pictures.size()==8);
    for(unsigned speed:{2,3,4}) for(bool run:{false,true}) {
        auto lane=std::make_unique<Lane>(cart);
        lane->start(hazard);
        auto snap=std::make_unique<Snapshot>();
        lane->checkpoint(*snap);
        snap->progress.selected={1,1,1,speed,run,run,0,true};
        lane->restore(*snap);
        lane->until(stop,120000);
        CHECK(lane->trace.pictures.size()==8 && lane->trace.samples==pair->b.trace.samples);
        unsigned changed=0;
        for(unsigned i=0;i<8;++i)
            changed+=lane->trace.pictures[i].video.palette!=pair->b.trace.pictures[i].video.palette;
        CHECK(changed==1);
        CHECK(lane->m.state()==s);
    }
    std::cout<<"Entry checks, return coordinates, drops, event boundary and damage flash matched\n";
}

inline void map_walk(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    const auto& s=pair->y.state;
    // Let the real field loop schedule every object and consume the
    // sprite queues. Only the calls between updates are supplied here.
    for(U dir=0;dir<4;++dir) for(bool blocked:{false,true}) {
        auto in=field_grid(0x7d7e,128,128);
        put(in.state,0xe400,20,2);
        for(U i=1;i<4;++i) put(in.state,0xe400+i*64,21,2);
        in.state.ram[0xf602]=B(1u<<dir);
        in.state.ram[0x8000]=blocked?15:0;
        pair->prove(in,0x7d86);
        CHECK(s.word(0xe40a)==136 && s.word(0xe40e)==136 && s.word(0xe422)==1);
        for(U i=0;i<128;++i) CHECK(s.word(0xdd00+i*2)==136);
        for(U tick=1;tick<=(blocked?2u:dir==3?66u:16u);++tick) {
            map_next(*pair,0x7d7e,0,0x7d86);
            CHECK(s.word(0xe42a)==dir*3 && s.word(0xcb0a)==!blocked);
            CHECK(s.word(0xf740)==(blocked?0:4*tick%256));
            CHECK(s.word(0xe428)==(blocked?0:(16-tick%16)%16));
            for(U member=0;member<4;++member) {
                const U base=0xe400+64*member;
                const int n=(blocked || tick<=member*16)?0:int(tick-member*16);
                const int amount=dir&1?n:-n;
                CHECK(s.word(base+10)==136+(dir>=2?amount:0));
                CHECK(s.word(base+14)==136+(dir<2?amount:0));
                CHECK(s.longword(base+4)==s.longword(0xe404));
            }
        }
    }
    for(U mask:{0,4,15}) {
        auto in=field_grid(0x36cc,136,136);
        put(in.state,0xe422,1,2);
        in.state.ram[0xf602]=9; // up and right
        in.state.ram[0x8000]=B(mask);
        pair->prove(in,stop);
        if(mask==15) unchanged_at_speed(cart,in,s);
        CHECK(s.word(0xe418)==(mask?0:65535) && s.word(0xe414)==(mask==4?1:0));
    }
    for(U id:{2,3}) {
        auto in=field_grid(0x36cc,128,128);
        put(in.state,0xe422,1,2);in.state.ram[0xf602]=4;
        put(in.state,0xe800,22,2);in.state.ram[0xe802]=128;
        put(in.state,0xe820,112,2);put(in.state,0xe81e,128,2);
        put(in.state,0xe82c,4,2);in.state.ram[0xe82e]=B(id);
        pair->prove(in,stop);
        unchanged_at_speed(cart,in,s);
        CHECK(!s.word(0xcb0a) && s.word(0xf602)==(id==3?64:1024));
    }
    std::cout<<"Four directions and walls, input priority, left contact and three followers around the trail matched\n";
}

inline void optional_walking(const Cartridge& cart) {
    auto lane=std::make_unique<Lane>(cart);
    auto saved=std::make_unique<Snapshot>();
    for(U area:{0,1,3,4,12,13,17,37,65,100,101}) for(U speed:{2,3,4}) {
        auto in=field_grid(0x7d7e,128,128);
        put(in.state,0xc640,area,2);
        put(in.state,0xe400,20,2);
        for(U i=1;i<4;++i) put(in.state,0xe400+i*64,21,2);
        Options opt;
        opt.walking=speed;
        Walking walk;
        auto update=[&](unsigned pad) {
            in.state.ram[0xf602]=pad;
            lane->start(in);
            lane->checkpoint(*saved);
            saved->progress.selected=opt;
            saved->progress.walking=walk;
            lane->restore(*saved);
            lane->until(0x7d86);
            in.state=lane->m.state();
            walk=lane->m.continuation().walking;
        };
        update(0);
        unsigned pixels=0;
        for(unsigned tile=0;tile<6;++tile) {
            unsigned count=speed==2?16:speed==4?8:tile%3==1?10:11;
            for(unsigned i=1;i<=count;++i) {
                update(tile<3?8:2);
                const auto& s=in.state;
                unsigned next=16*tile+(16*i+count/2)/count;
                CHECK(s.word(0xe428)==16*(tile+1)-next);
                CHECK(s.word(0xe426)==(8-next%8)%8);
                if(area==37) {
                    auto danger=screen(0x116ba);
                    danger.state=s;
                    put(danger.state,0xcb06,1,2);
                    put(danger.state,0xcb08,2,2);
                    lane->start(danger);
                    lane->checkpoint(*saved);
                    saved->progress.selected.encounters=Options::off;
                    lane->restore(*saved);
                    lane->until(stop);
                    CHECK(map_draws(lane->trace).size()==(i==count));
                    CHECK(lane->m.state().word(0xcb0a)==(i!=count));
                    in.state=lane->m.state();
                }
                CHECK(s.word(0xf740)==4*next%256);
                for(;pixels<next;++pixels) {
                    unsigned at=0xdd00+4*(pixels%64);
                    CHECK(s.word(at)==136+std::min(48u,pixels));
                    CHECK(s.word(at+2)==136+pixels-std::min(48u,pixels));
                }
                for(unsigned j=0;j<4;++j) {
                    unsigned n=next-std::min(next,j*16);
                    CHECK(s.word(0xe40a+64*j)==136+std::min(48u,n));
                    CHECK(s.word(0xe40e + 64*j)==136+n-std::min(48u,n));
                }
            }
        }
        update(0);
        CHECK(in.state.word(0xe40a)==184 && in.state.word(0xe40e)==184);
        if(area==4) {
            opt.run=true;
            opt.held=true;
            update(4);
            CHECK(in.state.word(0xe428)==14);
            opt={};
            for(unsigned i=0;i<7;++i) update(4);
            CHECK(in.state.word(0xe428)==0 && in.state.word(0xe40a)==168);
            update(4);
            CHECK(in.state.word(0xe428)==15);
            opt.held=opt.run=true;
            for(unsigned i=0;i<15;++i) update(4);
            CHECK(in.state.word(0xe428)==0 && in.state.word(0xe40a)==152);
        }
    }
    std::cout<<"Shared walking speed across maps, held run, corners and full follower trail passed\n";
}

inline void map_vehicle(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    const auto& s=pair->y.state;
    for(bool boarded:{false,true}) for(bool available:{false,true}) {
        auto in=field_grid(0x48fa,128,128,0xffffe800);
        put(in.state,0xc652,boarded,2);
        in.state.ram[0xc716]=available;
        pair->prove(in,stop);
        unchanged_at_speed(cart,in,s);
        CHECK(s.byte(0xe802)==!available && s.word(0xe82c)==(boarded?0:5));
        CHECK(s.word(0xe822)==boarded && s.byte(0xd004)==(boarded?0xd8:0));
    }
    for(U mask:{0,2,8}) for(bool panel:{false,true}) {
        auto in=field_grid(0x7d7e,128,128);
        put(in.state,0xe400,20,2);put(in.state,0xe440,21,2);
        put(in.state,0xe800,34,2);put(in.state,0xe80a,128,2);put(in.state,0xe80e,128,2);
        in.state.ram[0xf602]=8;in.state.ram[0xc716]=2;
        put(in.state,0xc652,1,2);
        put(in.state,0xde10,panel,2);
        pair->prove(in,0x7d86);
        unchanged_at_speed(cart,in,s,0x7d86);
        CHECK((s.byte(0xe402)&2) && (s.byte(0xe442)&2) && s.longword(0xf72e)!=0xff8000);
        // Isolate a solid near or far corner from the world layout.
        for(auto l:{&pair->a,&pair->b}) {
            auto next=screen(0x7d7e);
            next.state=l->m.state();
            put(next.state,0xf72e,0xff8000);
            next.state.ram[0x8000]=B(mask);
            l->start(next);l->until(0x7d86);
        }
        pair->check();
        CHECK(pair->b.trace.reached(0x4a48)==!panel);
        CHECK(pair->b.trace.reached(0x4a56)==(!panel && mask!=2));
        const bool move=!panel && !mask;
        for(U tick=1;tick<=8;++tick) {
            if(tick>1) map_next(*pair,0x7d7e,0,0x7d86);
            CHECK(s.word(0xe80a)==128+(move?2*tick:0) && s.word(0xcb0a)==move);
            CHECK(s.word(0xe40a)==128+(move?2*(tick-1):0));
        }
    }
    std::cout<<"Parked and boarded vehicle, both leading corners, speed and menu stop matched\n";
}

inline void map_people(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    const auto& s=pair->y.state;
    for(U seed:{1,2,4,9}) for(bool busy:{false,true}) {
        auto in=field_grid(0x3bba,128,128,0xffffe800);
        put(in.state,0xe800,22,2);
        put(in.state,0xe822,1,2);put(in.state,0xe82a,5,2);
        put(in.state,0xe828,busy,2);
        put(in.state,0xf636,seed);
        pair->prove(in,stop);
        unchanged_at_speed(cart,in,s);
        CHECK(map_draws(pair->b.trace).size()==!busy);
        if(busy) {CHECK(!s.word(0xe828));continue;}
        CHECK(s.longword(0xf636)==41*seed*65537);
        const bool move=seed==1 || seed==9;
        CHECK(s.word(0xe822)==(move?2:1) && s.word(0xe828)==(move?15:32));
        CHECK(s.word(0xe818)==(seed==1?1:seed==9?65535:0));
        CHECK(s.word(0xe82a)==(seed==9?0:seed==2?5:3));
    }
    std::cout<<"A person at rest, turning in place and walking both ways used the expected draws\n";
}
} // namespace frame_tests
