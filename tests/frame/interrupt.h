// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../music_restore.h"

namespace frame_tests {
using music_tests::Restore;
using music_tests::Input;
using music_tests::Mode;
using music_tests::Lane;
using music_tests::Edges;
using music_tests::put;

inline Input pending(unsigned entry,unsigned selector,unsigned buttons=0) {
    Input in(entry);
    in.cpu.sr=0x271f;
    in.state.ram[0xf62a]=selector;
    in.state.ports.direction={64,64,64};
    in.state.ports.buttons=buttons;
    auto& v=in.state.video;
    v.row=v.line=225;
    v.reg[1]=0x74;v.reg[15]=2;v.reg[12]=1;
    v.irq=true;
    put(in.state,0xf610,0x8134,2);
    in.state.vertical.raise(0);
    return in;
}

inline void controller(const Cartridge& cart) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    for(U bits=0;bits<256;++bits) for(bool held:{false,true}) {
        Input in(0x5c82);
        auto& pins=in.state.ports;
        pins.direction={64,64,64};
        pins.buttons=B(bits);
        B expected=(bits&0x8f)|((bits&16)<<2)|((bits&96)>>1);
        in.state.ram[0xf602]=held?expected:0;
        pair->prove(in,stop);
        const auto& state=pair->y.state;
        CHECK(state.byte(0xf602)==expected && state.byte(0xf603)==(held?0:expected));
        CHECK(!state.word(0xf604));
        U n=0;
        for(auto& e:pair->b.trace.events) if(e.kind==verification::Event::Main &&
                                             (e.a==0xa10003 || e.a==0xa10005)) {
            CHECK(e.c==1 && e.a==(n<4?0xa10003:0xa10005));
            CHECK(bool(e.d&256)==!(n&1));
            if(!(n&1)) CHECK(e.b==((n&2)?64:0));
            ++n;
        }
        CHECK(n==8);
    }
    for(U pressed:{32,64,128}) for(bool already:{false,true}) {
        auto in=pending(0x5e1a,0,pressed);
        in.state.ram[0xf603]=already?0:128;
        put(in.state,0xf63a,already,2);
        pair->prove(in,stop);
        CHECK(pair->b.trace.reached(0x5e28)==!already);
        CHECK(pair->b.trace.reached(0x5e56)==(pressed==128));
        CHECK(pair->y.state.word(0xf63a)==unsigned(pressed!=128));
        CHECK(pair->b.trace.reached(0x5af4) && pair->b.trace.reached(0x5b38));
    }
    std::cout<<"Two port phases for 256 chords, pressed and held. Six pause paths matched\n";
}

inline void missed_pulse(const Cartridge& cart) {
    // The first interrupt has no display request, so it skips the
    // ports. Ask for a read at the next interrupt. Only a button
    // still held then can be recorded as pressed.
    Edges visits;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,visits);
    for(bool held:{false,true}) {
        test->start(pending(0x6b8c,0,32),0x5b1a);
        test->capture();
        CHECK(!test->converted.trace.reached(0x5c82));
        for(auto s:{&test->original,&test->changed,&test->plain}) {
            auto& state=s->state;
            CHECK(state.ports.buttons==32 && !state.word(0xf602));
            state.ports.buttons=held?32:0;
            state.ram[0xf62a]=32;
            state.video.irq=true;
            state.vertical.raise(state.clock.now);
        }
        test->rewind();
        test->suffix([&](Lane& lane) {
            lane.m.step();
            lane.until(0x5a90);
            lane.until(stop);
            CHECK(lane.m.state().word(0xf602)==(held?0x1010:0));
        });
        CHECK(test->converted.trace.reached(0x5c82));
    }
    std::cout<<"Missed pulse and held button across a skipped read matched\n";
}

inline void service_cases(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    constexpr U landing[]{0x5b40,0x5b40,0x5b52,0x5b5e,0x5ba6,0x5bb0,0x5c14,0x5b58,0x5c14};
    for(U n=0;n<=9;++n) {
        auto in=pending(0x6b8c,n*4);
        put(in.state,0xf61a,2,2);
        // A nonzero battle queue and an empty queue have different DMA paths.
        if(n==6) put(in.state,0xcc02,1,2);
        for(U i=0;i<8;++i) in.cpu.d[i]=0x8010ff00+i;
        for(U i=0;i<7;++i) in.cpu.a[i]=0xff3450+2*i;
        try {
            test->start(in,0x5a90);
            test->suffix([&](Lane& lane){
                lane.until(0x5b06,60000);
                lane.until(0x5b0c,60000);
                lane.until(0x5b10);
                lane.until(stop);
                const auto regs=lane.m.main().registers();
                CHECK(regs.d==in.cpu.d && regs.a==in.cpu.a && regs.ssp==stack+4);
                CHECK(!lane.m.state().byte(0xf62a));
                CHECK(lane.m.state().word(0xf61a)==(n==1||n==2?1:2));
            });
            const auto& trace=test->converted.trace;
            CHECK(trace.reached(0x5af4)==bool(n));
            if(n) {
                const U branch=0x5b18+4*n;
                CHECK(seen.contains({0x5af4,branch}) && seen.contains({branch,landing[n-1]}));
            }
            CHECK(trace.reached(0xb9886) && trace.reached(0x6b98));
        } catch(...) {std::cerr<<"Interrupt option "<<n<<'\n';throw;}
    }
    CHECK(seen.contains({0x5b1a,0x6b90}));
    std::cout<<"Late service and nine update slots through sound, draw and real interrupt return\n";
}

inline void reject_checkpoint(const Cartridge& cart,const Snapshot& snap,std::string_view why) {
    auto lane=std::make_unique<Lane>(cart);
    Original::permit_directed_restore(lane->m);
    lane->restore(snap);
    Original::awaiting_publication(lane->m,Image{});
    bool rejected=false;
    try {lane->m.step();} catch(const std::runtime_error& error) {
        if(!std::string_view(error.what()).starts_with(why)) throw;
        rejected=true;
    }
    CHECK(rejected && lane->m.failed() && !lane->saved && lane->discarded==1);
    CHECK(lane->m.time()==snap.state.clock.now && lane->trace.steps.empty());
}

inline constexpr auto stale_call="Truncated continuation or changed checkpoint call";

inline void reject_irq_changes(const Cartridge& cart) {
    auto clean=std::make_unique<Lane>(cart);
    clean->start(pending(0x6b8c,32));
    clean->until(0x5b16);
    for(unsigned n=0;n<7;++n) {
        auto snap=std::make_unique<Snapshot>();
        clean->checkpoint(*snap);
        auto& frame=snap->progress.top();
        CHECK(frame.kind==FrameKind::Interrupt && frame.sp==stack-4);
        switch(n) {
        case 0: snap->state.ram[(frame.sp-1)&65535]^=4;break;
        case 1: snap->state.ram[(frame.sp+3)&65535]^=2;break;
        case 2: frame.status^=4;break;
        case 3: frame.kind=FrameKind::Converted;break;
        case 4: frame.pc=0x5b1a;break;
        case 5: frame.entry=0x5c6a;break;
        case 6: {
            auto r=clean->m.main().registers();
            r.prefetch^=2;
            clean->source.initialize(r);
            clean->source.setClock(clean->m.time()/m68k_cycle);
            snap->cpu=clean->source.checkpoint();
            break;
        }
        }
        if(n>=2) reject_checkpoint(cart,*snap,stale_call);
        if(n!=6) {
            constexpr std::string_view why[]{"Invalid interrupt continuation","Changed stacked return",
                "Invalid interrupt continuation","Stale converted call","Incorrect resume address",
                "Invalid interrupt continuation"};
            Original::match_frames(*snap);
            reject_checkpoint(cart,*snap,why[n]);
        }
    }
    std::cout<<"Seven damaged interrupt checkpoints rejected before publication\n";
}
} // namespace frame_tests
