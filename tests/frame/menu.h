// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "opening.h"

namespace frame_tests {
inline void keyboard(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    const U symbols=cart.pointer(0x16ce);
    U visits=0;
    for(U pos=0;pos<68;++pos) if(cart.byte(symbols+pos)) {
        for(U key:{1,2,4,8}) for(U how:{0,1,2}) {
            auto in=screen(0x15d6);
            in.cpu.a[0]=0xffffe000;
            put(in.state,0xde04,1,2);
            put(in.state,0xde54,1,2);
            put(in.state,0xe022,1,2);
            put(in.state,0xe028,how==1,2);
            in.state.ram[0xe032]=pos;
            in.state.ram[0xf602]=key;
            in.state.ram[0xf603]=how==0?key:0;
            pair->prove(in,stop);
            const auto& s=pair->y.state;
            U to=s.byte(0xe032);
            CHECK(to<68 && cart.byte(symbols+to));
            if(how==1) {
                CHECK(to==pos && !s.word(0xe028) && !pair->b.trace.reached(0x1702));
            } else {
                CHECK(s.word(0xde50)==to && s.word(0xe028)==15);
                CHECK(s.word(0xe00e)==176+24*(to/17) && s.word(0xe00a)==256+8*(to%17));
                CHECK(s.word(0xe024)==(cart.byte(symbols+to)>=163?2:1));
            }
            ++visits;
        }
    }
    CHECK(visits==348);
    for(U p:{0x14ee,0x15d6,0x1780}) for(U phase:{0,1,64}) {
        auto in=screen(p);
        in.cpu.a[0]=0xffffe000;
        put(in.state,0xe022,phase,2);
        if(phase==64) reject_input(cart,in,p+4);
        else {
            pair->prove(in,stop);
            CHECK(pair->visits.contains({p+6,p+12+4*phase}));
        }
    }
    std::cout<<visits<<" moves including held and repeated keys, six cursor states and three invalid states\n";
}

inline void menu_decisions(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    // Reach all 29 table entries from the real tests and masks, including
    // the secondary four-way check, without fabricating a post-mask PC.
    for(U story=0;story<=1;++story) for(U n=1;n<=(story?5u:18u);++n) {
        auto in=screen(0xd13a);
        put(in.state,0xf760,story,2);
        put(in.state,0xde58,n,2);
        U table=story?0xd4fe:0xd176;
        pair->prove(in,table+4*n);
        CHECK(pair->visits.contains({table,table+4*n}));
    }
    for(U pass=0;pass<4;++pass) {
        auto in=screen(0xd13a);
        put(in.state,0xde58,1,2);
        put(in.state,0xde5c,pass,2);
        pair->prove(in,0xd1d0+pass*4);
        CHECK(pair->visits.contains({0xd1cc,0xd1d0+pass*4}));
    }
    CHECK(pair->visits.contains({0xd164,0xd168}) && pair->visits.contains({0xd164,0xd16c}));
    for(U story:{0,1}) for(U n:{19,33,0xffff}) {
        auto in=screen(0xd13a);
        put(in.state,0xf760,story,2);
        put(in.state,0xde58,n,2);
        reject_input(cart,in,story?0xd4f8:0xd170);
    }
    for(U pc:{0xd164,0xd176,0xd1cc,0xd4fe}) {
        auto in=screen(pc);
        in.cpu.d[pc==0xd164?0:1]=4*(region(pc)->slots+1);
        reject_input(cart,in,pc);
    }
    auto cancel=screen(0xd13a);
    put(cancel.state,0xde58,3,2);
    put(cancel.state,0xde5a,1,2);
    pair->prove(cancel,stop);
    CHECK(pair->y.state.byte(0xf600)==4 && pair->y.state.image==blank_save() && !pair->b.saved);
    std::cout<<"29 menu and scene choices, ten invalid positions and cancel matched\n";
}

inline Image slots(const Cartridge& cart,U tag) {
    Image data{};
    for(U n=0;n<8;++n) {
        B* slot=data.data()+1024*n;
        W checksum=0;
        for(U i=0;i<926;++i) {
            slot[i]=B(tag+i+17*(n%4));
            checksum+=slot[i];
        }
        slot[926]=checksum>>8;
        slot[927]=B(checksum);
        for(U i=0;i<96;++i) slot[928+i]=cart.byte(0xd75e + i);
    }
    CHECK(consistent(data));
    return data;
}
inline void supply(Input& in,const Image& data,U slot) {
    auto begin=data.begin()+1024*slot;
    auto& ram=in.state.ram;
    std::copy_n(begin,512,ram.begin()+0xc000);
    std::copy_n(begin+512,256,ram.begin()+0xc700);
    std::copy_n(begin+768,256,ram.begin()+0xc600);
    put(in.state,0xc69e,0,2);
}

inline void publication(const Cartridge& cart) {
    for(unsigned cut:{0,1,5}) {
        auto in=screen(0x6b90,223);
        in.state.image=slots(cart,23);
        in.state.dirty=true;
        // The boundary at half tick 32 can fall inside the hold,
        // or just before reset interrupts the pending instruction.
        in.state.video.slot=164;
        if(cut) in.state.reset_at=cut*m68k_cycle;
        for(bool reference:{true,false}) {
            auto lane=std::make_unique<Lane>(cart,reference);
            lane->start(in);
            lane->m.step();
            CHECK(lane->trace.pictures.size()==1 && lane->trace.pictures.front().clock.now==32);
            CHECK(lane->m.state().resets==bool(cut) && lane->m.state().image==in.state.image);
            CHECK(lane->saved==!cut && lane->m.state().dirty==bool(cut));
        }
    }
    std::cout<<"Publication after success only, with reset before and after the display boundary\n";
}

inline void mirrors(const Cartridge& cart) {
    const auto a=slots(cart,17),b=slots(cart,43);
    auto pair=std::make_unique<music_tests::Pair>(cart);
    for(U slot=0;slot<4;++slot) {
        for(unsigned bad=0;bad<5;++bad) {
            auto in=screen(0xd13a);
            in.state.image=a;
            auto& image=in.state.image;
            supply(in,b,slot);
            put(in.state,0xde58,1,2);
            put(in.state,0xde5c,1,2);
            put(in.state,0xc602,slot,2);
            // The slot number is part of the image in the two-bad
            // case. Compute the expected new checksums independently.
            Image expected=a;
            if(bad==4) {
                std::copy_n(b.begin()+slot*1024,1024,image.begin()+slot*1024);
                expected=image;
                CHECK(!repairable(image) && valid_slot(image,slot) && valid_slot(image,slot+4));
            } else {
                if(bad&1) image[slot*1024+13]^=1;
                if(bad&2) image[slot*1024+4096+926]^=1;
                if(bad==3) for(U n:{slot,slot+4}) {
                    auto p=expected.begin()+1024*n;
                    std::copy_n(b.begin()+slot*1024,1024,p);
                    p[770]=0;p[771]=slot;
                    W sum=0;
                    for(U i=0;i<926;++i) sum+=p[i];
                    p[926]=sum>>8;p[927]=B(sum);
                }
            }
            pair->prove(in,stop);
            CHECK(pair->y.state.image==expected);
            CHECK(pair->b.trace.reached(0xd280)==(bad==2));
            CHECK(pair->b.trace.reached(0xd288)==(bad==1));
            CHECK(pair->b.trace.reached(0xd27a)==(bad==3));
            CHECK(pair->b.trace.reached(0xd6d4)==(bad==1 || bad==2));
        }
        for(U missing=0;missing<4;++missing) {
            auto in=screen(0xd700);
            in.state.image=a;
            supply(in,b,slot);
            if(missing&1) in.state.image[1024*slot+928]^=1;
            if(missing&2) in.state.image[1024*slot+4096+1023]^=1;
            Image expected=in.state.image;
            if(missing==3) for(U n:{slot,slot+4})
                std::copy_n(b.begin()+1024*slot,1024,expected.begin()+1024*n);
            pair->prove(in,stop);
            CHECK(pair->y.state.image==expected && pair->b.trace.reached(0xd712)==(missing==3));
        }
        // An empty pair with the right signatures survives initialization.
        // Damage outside the occupied marks cannot start a checksum repair.
        for(U copy:{slot,slot+4}) {
            auto in=screen(0xd700);
            auto& image=in.state.image;
            image=a;
            for(U n:{slot,slot+4}) {
                auto p=image.begin()+1024*n;
                const W sum=W(256*p[926]+p[927]-p[0x39c]);
                p[0x39c]=0;
                p[926]=B(sum>>8);
                p[927]=B(sum);
            }
            CHECK(consistent(image));
            image[1024*copy+13]^=1;
            pair->prove(in,stop);
            CHECK(pair->y.state.image==image && !pair->b.trace.reached(0xd712));
            in.cpu.pc=0xd20e;
            put(in.state,0xc602,slot,2);
            pair->prove(in,stop);
            CHECK(pair->b.trace.reached(0xd252) && !pair->b.trace.reached(0xd676));
            CHECK(pair->y.state.image==image && !pair->y.state.dirty && !consistent(image));
            CHECK(!repairable(image));
        }
        for(bool cancel:{true,false}) {
            auto in=screen(0xd4c4);
            in.state.image=a;
            supply(in,b,slot);
            put(in.state,0xde90,cancel,2);
            put(in.state,0xdebc,slot,2);
            Image expected=a;
            if(!cancel) for(U n:{slot,slot+4})
                std::copy_n(b.begin()+1024*slot,1024,expected.begin()+1024*n);
            pair->prove(in,stop);
            CHECK(pair->y.state.image==expected && pair->b.trace.reached(0xd610)==!cancel);
        }
    }
    std::cout<<"Four slots, 20 checksum combinations, 16 signature cases, eight cancel or overwrite paths matched\n";
    std::cout<<"Eight damaged empty pairs skipped by the original checksum scan\n";
}
} // namespace frame_tests
