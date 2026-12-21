// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "town_tables.h"
#include "transactions.h"

namespace frame_tests {
// Take only the three blocks stored by the cartridge into each new
// interaction. The dialogue, cursor, and open window are transient.
inline void carry_party(const ConsoleState& s,Input& in) {
    std::copy_n(&s.ram[0xc000],512,&in.state.ram[0xc000]);
    std::copy_n(&s.ram[0xc600],512,&in.state.ram[0xc600]);
    in.state.image=s.image;
}
inline Input interaction(U code,U phase=1) {
    auto in=town_update(false,0xd7be);
    put(in.state,0xde6e,code,2);
    put(in.state,0xde70,phase,2);
    return in;
}

inline void chest_cases(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    std::array<U,3> groups{};
    const auto disk=slots(cart,19);
    U repeats=0,reloads=0;
    auto repeat=[&](U code,U flag,bool save) {
        auto in=interaction(code);
        const auto& s=pair->y.state;
        carry_party(s,in);
        CHECK(in.state.byte(flag)==1);
        auto again=[&] {
            pair->prove(in,0x7d8e);
            CHECK(!pair->b.trace.reached(0xd006) && !pair->b.trace.reached(0xaece));
            CHECK(std::equal(&s.ram[0xc000],&s.ram[0xc200],&in.state.ram[0xc000]));
            CHECK(std::equal(&s.ram[0xc600],&s.ram[0xc79e],&in.state.ram[0xc600]));
            CHECK(s.image==in.state.image);
            ++repeats;
        };
        again();
        if(!save) return;
        auto write=screen(0xd610);
        carry_party(s,write);
        write.state.ram[0xc69c]=255;
        pair->prove(write,stop);
        CHECK(consistent(s.image) && s.image!=disk);
        CHECK(std::equal(s.image.begin(),s.image.begin()+4096,s.image.begin()+4096));
        CHECK(std::equal(s.image.begin()+1024,s.image.begin()+4096,disk.begin()+1024));
        auto load=screen(0xd71e);
        load.state.image=s.image;
        pair->prove(load,stop);
        CHECK(std::equal(&s.ram[0xc000],&s.ram[0xc200],&write.state.ram[0xc000]));
        CHECK(std::equal(&s.ram[0xc700],&s.ram[0xc800],&write.state.ram[0xc700]));
        CHECK(std::equal(&s.ram[0xc600],&s.ram[0xc69e],&write.state.ram[0xc600]));
        carry_party(s,in);
        again();
        ++reloads;
    };
    // Consecutive two-byte entries up to the next code boundary.
    for(U i=1;i<=93;++i) {
        auto in=interaction(0x200+i);
        auto& start=in.state;
        start.image=disk;
        put(start,0xc620,200);
        put(start,0xc600,1,2);
        put(start,0xc60a,2,2);
        put(start,0xc082,10,2);
        const U value=cart.word(0xe8c2+2*i);
        const U group=!value?0:value&0x8000?2:1;
        pair->prove(in,0x7d8e);
        const auto& s=pair->y.state;
        CHECK(s.byte(0xc780+i)==1 && s.image==disk && !s.byte(0xc027));
        CHECK(s.longword(0xc620)==200+(group==1?value:0));
        CHECK(s.byte(0xc0a7)==(group==2) && s.byte(0xc0a8)==(group==2?B(value):0));
        CHECK(pair->b.trace.reached(0xe8b4)==(group==0) && pair->b.trace.reached(0xd006)==(group==1));
        CHECK(pair->b.trace.reached(0xaece)==(group==2));
        if(group) CHECK(s.word(0xde60)==2);
        repeat(0x200+i,0xc780+i,++groups[group]==1);
    }
    CHECK(groups[0]==4 && groups[1]==14 && groups[2]==75);
    for(U code=19;code<=22;++code) {
        auto in=interaction(code);
        in.state.image=disk;
        put(in.state,0xc002,10,2);
        pair->prove(in,0x7d8e);
        CHECK(pair->b.trace.reached(0xdc1e) && pair->y.state.byte(0xc028)==code-14);
        repeat(code,0xc710+code,true);
    }
    CHECK(repeats==104 && reloads==7);
    // Select an item directly from this cartridge. Failure must leave
    // the flag clear, allowing a new attempt with an available place.
    U key=1;
    while(key<=93 && !(cart.word(0xe8c2+2*key)&0x8000)) ++key;
    CHECK(key<=93);
    for(bool alive:{false,true}) {
        auto in=interaction(0x200+key);
        put(in.state,0xc002,alive,2);
        if(alive) {
            in.state.ram[0xc027]=16;
            std::fill_n(&in.state.ram[0xc028],16,1);
        }
        pair->prove(in,0x7d8e);
        CHECK(!pair->y.state.byte(0xc780+key) && pair->b.trace.reached(0xe888));
        carry_party(pair->y.state,in);
        put(in.state,0xc002,1,2);
        in.state.ram[0xc027]=15;
        std::fill_n(&in.state.ram[0xc028],15,1);
        in.state.ram[0xc037]=0;
        pair->prove(in,0x7d8e);
        CHECK(pair->y.state.byte(0xc780+key)==1 && pair->y.state.byte(0xc027)==16);
        CHECK(pair->y.state.byte(0xc037)==B(cart.word(0xe8c2+2*key)));
    }
    auto marked=interaction(0x200+key);
    marked.state.ram[0xc780+key]=128;
    pair->prove(marked,0x7d8e);
    CHECK(pair->b.trace.reached(0xe7f8) && pair->y.state.byte(0xc780+key)==128);
    std::cout<<"93 chest records, four shared gifts, 104 repeats, seven reloads and failed attempts matched\n";
}

inline void shared_chests(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    auto visit=screen(0xa6e);
    put(visit.state,0xc640,17,2);
    put(visit.state,0xc002,12,2);
    visit.state.ram[0xc69c]=255;
    visit.state.image=slots(cart,28);
    // The second placement hides the first until it has been opened.
    // Rebuild the actual list from the saved marks on each return.
    for(U attempt=0;attempt<3;++attempt) {
        pair->prove(visit,stop);
        const auto& s=pair->y.state;
        CHECK(pair->b.trace.reached(0xbd8)==(attempt<2));
        CHECK(pair->b.trace.reached(0xbf6)==(attempt==0));
        if(attempt==2) {
            CHECK(!s.word(0xea80) && s.byte(0xc78e) && s.byte(0xc78f));
            CHECK(s.byte(0xc027)==2);
            break;
        }
        const U id=s.word(0xeaae);
        CHECK(id==0x20f-attempt);
        auto open=interaction(id);
        carry_party(s,open);
        pair->prove(open,0x7d8e);
        CHECK(pair->b.trace.reached(0xe896) && s.byte(0xc027)==attempt+1);
        CHECK(s.byte(0xc028+attempt)==B(cart.word(0xe8c2+2*(id&255))));
        CHECK(s.byte(0xc78f)==1 && s.byte(0xc78e)==attempt);
        auto save=screen(0xd610);
        carry_party(s,save);
        pair->prove(save,stop);
        CHECK(consistent(s.image) && s.image!=visit.state.image);
        auto read=screen(0xd71e);
        read.state.image=s.image;
        pair->prove(read,stop);
        CHECK(s.word(0xc640)==17 && s.byte(0xc027)==attempt+1);
        carry_party(s,visit);
    }
    std::cout<<"Shared placement exposed both chests in order across two save round trips\n";
}

inline void talk_button(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    std::array<U,4> totals{};
    std::array<std::set<U>,4> keys;
    for(U area=0;area<112;++area) {
        auto p=0xc34+cart.word(0xc34+area*2);
        for(unsigned n=0;cart.word(p);++n,p+=6) {
            CHECK(n<32);
            const U kind=(cart.word(p)>>8)&3,key=cart.byte(p+1);
            constexpr U maximum[]{64,143,93,3};
            CHECK(key<=maximum[kind]);
            ++totals[kind];
            keys[kind].insert(key);
        }
    }
    CHECK((totals==std::array<U,4>{74,146,90,2}));
    CHECK(keys[0].size()==40 && keys[1].size()==144 && keys[2].size()==90 && keys[3].size()==1);
    for(U id=1;id<=93;++id) CHECK(keys[2].contains(id)==(id<13 || id>15));
    // Reach the interaction by contact in each direction. An actor
    // between steps must not turn, even if the boxes already meet.
    for(U direction=0;direction<4;++direction) for(U trial=0;trial<5;++trial) {
        auto in=interaction(0,0);
        auto& s=in.state;
        put(s,0xe41e,128,2);put(s,0xe420,128,2);
        put(s,0xe42a,direction*3,2);
        s.ram[0xf603]=trial==1?0:64;
        const U box=0x7278+direction*4;
        put(s,0xe800,1,2);
        s.ram[0xe802]=trial==2?0:128;
        put(s,0xe82c,4,2);
        put(s,0xe82e,0x101,2);
        put(s,0xe820,136+std::int8_t(cart.byte(box)),2);
        put(s,0xe81e,136+std::int8_t(cart.byte(box+2)),2);
        put(s,0xe814,trial==3,2);put(s,0xe818,trial==4,2);
        pair->prove(in,0x7d8e);
        const auto& end=pair->y.state;
        CHECK(pair->b.trace.reached(0x71d0)==(trial!=1));
        CHECK(end.word(0xde6e)==(trial?0:0x101) && end.byte(0xe803)==(trial?0:255));
        if(!trial) {
            CHECK(pair->b.trace.reached(0xe560));
            CHECK(end.word(0xe824)==cart.byte(0xd872+direction) && end.word(0xe82a)==end.word(0xe824));
        }
        if(trial==2) CHECK(pair->b.trace.reached(0xd9ba));
        if(trial>=3) CHECK(!pair->b.trace.reached(0xd84a));
    }
    std::cout<<"312 placements in 112 lists and 20 talk button paths matched\n";
}

inline void dialogue_cases(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    for(bool changed:{false,true}) for(U key:{1,92,93,122,123,127}) {
        for(U gear:{0,41,42}) for(bool alive:{false,true}) {
            auto in=interaction(0x100+key);
            in.state.ram[0xc737]=changed;
            in.state.ram[0xc020]=B(gear);
            put(in.state,0xc002,alive,2);
            pair->prove(in,0x7d8e);
            const auto& s=pair->y.state;
            CHECK(s.word(0xde72)==1);
            if(key<93) {
                CHECK(s.byte(0xcd01)==cart.byte((changed?0xe6af:0xe70b)+key));
                CHECK(pair->b.trace.reached(0xe56c)!=changed);
            } else if(alive && gear) {
                CHECK(s.byte(0xcd01)==cart.byte((gear==41?0xe70b:0xe72f)+key));
                CHECK(pair->b.trace.reached(0xe5ac));
            } else CHECK(pair->b.trace.reached(0xe5b8) && pair->b.trace.reached(0xe5c4)==(key>=123));
        }
    }
    // In one conversation accepting a request drains ten points from
    // each member, clamping to zero. The countdown must expire first.
    for(U wait:{0,1}) {
        auto in=interaction(0x185,4);
        put(in.state,0xde5e,wait,2);
        put(in.state,0xc600,2,2);
        for(U n=0;n<3;++n) {
            put(in.state,0xc608+2*n,n,2);
            put(in.state,0xc002+64*n,9+n,2);
        }
        pair->prove(in,0x7d8e);
        for(U n=0;n<3;++n)
            CHECK(pair->y.state.word(0xc002+n*64)==(wait?9+n:U(n==2)));
        CHECK(pair->b.trace.reached(0xe668)==!wait);
    }
    std::cout<<"Two dialogue lists, equipment, speaker boundaries and the timed cost matched\n";
}

inline void story_transitions(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    // One draw per scene object. The counter uses the folded word of
    // the draw, including the extra delay specific to this event.
    auto scene=interaction(41);
    U seed=27;
    put(scene.state,0xf636,seed);
    pair->prove(scene,0x7d8e);
    const auto& after_scene=pair->y.state;
    CHECK(pair->b.trace.reached(0xde42) && pair->b.trace.reached(0xde8a));
    for(U n=0;n<16;++n) {
        const U base=0xec00+64*n;
        const U product=seed*41;
        seed=U(W((product>>16)+product))<<16 | W(product);
        CHECK(after_scene.word(base)==45 && after_scene.word(base+38)==64+((seed>>16)&63));
        CHECK(after_scene.word(base+10)==cart.byte(0xdea6+2*n)*16);
        CHECK(after_scene.word(base+14)==cart.byte(0xdea7+2*n)*16);
    }
    CHECK(after_scene.longword(0xf636)==seed && after_scene.word(0xde70)==2);
    for(U key:{44,45}) {
        auto in=interaction(key);
        for(U n=0;n<8;++n) {
            const U base=0xc000+64*n;
            put(in.state,base+2,n,2);
            put(in.state,base+4,n+20,2);
            put(in.state,base+6,3,2);
            put(in.state,base+8,n+10,2);
            in.state.ram[base+39]=B(n+1);
            for(U i=0;i<=n;++i) in.state.ram[base+40+i]=B(n+i+1);
        }
        pair->prove(in,0x7d8e);
        const auto& away=pair->y.state;
        CHECK(pair->b.trace.reached(0xdf32) && pair->b.trace.reached(0xdfa4));
        CHECK(std::equal(&in.state.ram[0xc000],&in.state.ram[0xc200],&away.ram[0xda00]));
        CHECK(away.word(0xf61a)==1800 && away.word(0xc710)==6);
        for(U n=0;n<8;++n) {
            const U base=0xc000+64*n;
            CHECK(!away.word(base+6) && away.byte(base+39)==2);
        }
        // Complete the linked arrival through its service. Supply only
        // persistent fields and the temporary copy of the eight records.
        auto back=desk(17,11);
        carry_party(away,back);
        std::copy_n(&away.ram[0xda00],512,&back.state.ram[0xda00]);
        pair->prove(back,0x83f0);
        const auto& restored=pair->y.state;
        CHECK(pair->b.trace.reached(0xce5e) && pair->b.trace.reached(0xce9e));
        for(U n=0;n<8;++n) {
            const U base=0xc000+64*n;
            CHECK(restored.word(base+2)==n+20 && restored.word(base+6)==n+10);
            CHECK(std::equal(&in.state.ram[base+32],&in.state.ram[base+37],&restored.ram[base+32]));
            CHECK(std::equal(&in.state.ram[base+39],&in.state.ram[base+56],&restored.ram[base+39]));
        }
    }

    // Either alias must make the same permanent change. The second
    // encounter takes another branch. Rewind through a save and compare
    // the resulting party, cash, flags and branch with an immediate visit.
    for(U key:{51,0x18f}) {
        auto first=interaction(key);
        first.state.image=slots(cart,33);
        put(first.state,0xc002,17,2);
        put(first.state,0xc620,123);
        first.state.ram[0xc69c]=255;
        pair->prove(first,0x7d8e);
        const auto& s=pair->y.state;
        CHECK(s.byte(0xc743)==1 && !pair->b.trace.reached(0xe09c));
        auto write=screen(0xd610);
        carry_party(s,write);
        auto next=interaction(key);
        carry_party(s,next);
        pair->prove(next,0x7d8e);
        CHECK(s.byte(0xc743)==2 && pair->b.trace.reached(0xe09c) && s.word(0xc710)==0xd00);
        auto expected=interaction(key);
        carry_party(s,expected);
        pair->prove(write,stop);
        CHECK(consistent(s.image) && s.image!=first.state.image);
        auto read=screen(0xd71e);
        read.state.image=s.image;
        pair->prove(read,stop);
        CHECK(s.byte(0xc743)==1);
        auto after=interaction(key);
        carry_party(s,after);
        pair->prove(after,0x7d8e);
        CHECK(pair->b.trace.reached(0xe09c) && s.image==read.state.image);
        CHECK(std::equal(&s.ram[0xc000],&s.ram[0xc200],&expected.state.ram[0xc000]));
        CHECK(std::equal(&s.ram[0xc600],&s.ram[0xc69e],&expected.state.ram[0xc600]));
        CHECK(std::equal(&s.ram[0xc700],&s.ram[0xc800],&expected.state.ram[0xc700]));
    }
    std::cout<<"Sixteen scene draws, two inventory round trips and two repeated story aliases before and after loading matched\n";
}

inline void story_cases(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    for(bool gone:{false,true}) {
        auto in=interaction(56);
        put(in.state,0xc600,1,2);put(in.state,0xc60a,2,2);
        put(in.state,0xc002,gone?0:1,2);put(in.state,0xc004,3,2);
        put(in.state,0xc082,2,2);put(in.state,0xc084,4,2);
        pair->prove(in,0x7d8e);
        const auto& s=pair->y.state;
        CHECK(pair->b.trace.reached(0xe1e4) && s.word(0xc002)==3 && s.word(0xc082)==4);
        CHECK(pair->b.trace.reached(0xe22a)==gone);
    }
    for(U key=59;key<=64;++key) {
        auto in=interaction(key);
        pair->prove(in,0x7d8e);
        CHECK(pair->b.trace.reached(0xe48c) && pair->y.state.word(0xf61a)==270);
        put(in.state,0xde70,2,2);
        put(in.state,0xf61a,1,2);
        in.state.ram[0xf600]=12;
        pair->prove(in,0x7d8e);
        CHECK(!pair->y.state.word(0xf61a) && pair->y.state.word(0xde72)==1);
        CHECK(pair->y.state.byte(0xf600)==(key==64?0:12));
    }
    std::cout<<"Restoration, six timed story choices and the final mode change matched\n";
}
} // namespace frame_tests
