// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "window.h"

namespace frame_tests {
inline bool layout_part(const Region& span,std::string_view lot) {
    if(span.owner!=Routine::Layout) return false;
    if(span.entry<0xffd8) return lot=="layout";
    if(span.entry<0x10618) return lot=="fields";
    return lot=="dialogs";
}

// Supply registers and the physical stack independently at every
// instruction. Include all slots, even those with a shared destination.
inline void panel_and_field_sites(const Cartridge& cart,std::string_view lot) {
    auto pair=std::make_unique<music_tests::Pair>(cart);
    Fixture source(cart);
    U sites=0,outcomes=0,returns=0,calls=0,tails=0,slots=0,tables=0;
    for(auto& span:registry) if(layout_part(span,lot) || field_part(span,lot)) {
        U pc=span.entry;
        for(auto length:span.lengths) {
            const auto site=region(pc);
            ++sites;
            std::set<U> dests;
            const bool branch=site->flow==Flow::Branch || site->flow==Flow::ConditionalTail;
            for(U n=0;n<std::max(1u,U(site->slots));++n)
                for(U v=0;v<16 && (site->slots?v==0:dests.size()<1+unsigned(branch));++v) {
                    prepare_trial(source,pc,v,n,never);
                    Input in(pc);
                    in.cpu=source.w;
                    in.state.ram=source.ram;
                    if(site->owner==Routine::Field) {
                        // Branch flags are forced. Keep any successor's
                        // independent RAM producer in its legal domain.
                        for(auto table:field_tables) if(table.read!=pc)
                            put(in.state,table.address,table.first,table.pc==0xa624 || table.pc==0x9b36?1:2);
                    }
                    // Supply legal live selectors in otherwise arbitrary
                    // one-step states, including the claim-to-read interval.
                    if(pc>=0x9a24 && pc<=0x9a3e) in.cpu.d[1]=1;
                    if(pc>=0x9b06 && pc<=0x9b2c) in.cpu.d[0]=v;
                    if(pc==0xa5fc || pc==0xa618) in.cpu.d[0]=39+v%13;
                    if(pc==0xa61c) in.cpu.d[0]=v%13;
                    if(pc==0xf5ba || pc==0xf5bc) put(in.state,0xde10,257,2);
                    if(pc==0xf5c8) put(in.state,0xde54,1,2);
                    if(pc==0xf5b0 || pc==0xf5b2) {
                        put(in.state,0xde10,1,2);
                        put(in.state,0xde54,1,2);
                    }
                    if(site->flow==Flow::Tail || site->flow==Flow::ConditionalTail)
                        put(in.state,stack,window_transfer(pc)->expected_return);
                    pair->start(in);
                    pair->a.m.step();
                    pair->b.m.step();
                    pair->check();
                    const auto dest=pair->b.pc();
                    CHECK(site->flow==Flow::Return ? dest==stop : site->allows(pc,dest));
                    if(site->slots) CHECK(dest==site->slot(n));
                    if(site->leaves(dest)) CHECK(pair->y.progress.top().tail==pc);
                    dests.insert(dest);
                }
            if(branch) {
                CHECK(dests.contains(pc+site->size) && dests.contains(site->target));
                outcomes+=2;
            }
            slots+=site->slots;
            tables+=site->slots!=0;
            calls+=site->flow==Flow::Call;
            returns+=site->flow==Flow::Return;
            tails+=site->flow==Flow::Tail || site->flow==Flow::ConditionalTail;
            pc+=2*(length-'0');
        }
    }
    if(lot=="layout") CHECK(sites==796 && outcomes==176 && returns==42 && calls==26 && tails==15 && slots==117);
    if(lot=="fields") CHECK(sites==504 && outcomes==100 && returns==29 && calls==32 && tails==10 && !slots);
    if(lot=="dialogs") CHECK(sites==852 && outcomes==218 && returns==61 && calls==28 && tails==14 && !slots);
    if(lot=="inventory") CHECK(sites==732 && outcomes==266 && returns==59 && calls==18 && tails==29 && slots==39);
    if(lot=="techniques") CHECK(sites==471 && outcomes==164 && returns==36 && calls==11 && tails==13 && slots==20);
    if(lot=="equipment") CHECK(sites==359 && outcomes==66 && returns==24 && calls==24 && tails==3 && slots==9);
    CHECK(pair->visits.size()==sites+outcomes/2+slots-tables);
    const auto& counts=pair->b.m.executions();
    CHECK(counts.transfers.size()==1 && counts.transfers.at(stop)==returns);
    if(lot=="fields") CHECK(counts.entries[unsigned(Routine::Town)]==1);
    if(lot=="inventory") CHECK(counts.entries[unsigned(Routine::Movement)]==1);
    std::cout<<lot<<" "<<sites<<" sites, "<<outcomes<<" branch outcomes, "<<calls<<" calls, "
             <<slots<<" slots, "<<tails<<" tails, "<<returns<<" forced stops, zero internal fallback\n";
}

inline void panel_slots(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    std::set<U> handlers;
    for(U n=0;n<117;++n) for(bool fresh:{false,true}) {
        auto in=screen(0xf5ac);
        put(in.state,0xde10,fresh ? 0x600+n : 0,2);
        put(in.state,0xde54,fresh ? 116-n : n,2);
        put(in.state,0xde56,2,2);
        test->start(in,0xf5dc);
        const U slot=0xf5ee + 4*n;
        const U dest=slot+2+std::int16_t(cart.word(slot+2));
        CHECK(region(slot)->target==dest);
        handlers.insert(dest);
        test->suffix([&](Lane& l) {
            const auto& state=l.m.state();
            CHECK(state.word(0xde54)==n && state.word(0xde56)==(fresh?0:2));
            CHECK(state.word(0xde10)==(fresh?0x700+n:0) && W(l.m.main().getD(0))==4*n);
            l.m.step();
            CHECK(l.pc()==slot && state.longword(stack-4)==0xf5e0 && l.m.main().getISP()==stack-4);
            l.m.step();
            CHECK(l.pc()==dest && l.m.main().getISP()==stack-4);
            if(!l.original) {
                auto p=l.m.continuation();
                CHECK(p.depth==2 && p.top().entry==slot && p.top().caller==0xf5dc &&
                      p.top().target==0xf5e0 && p.top().pc==dest && p.top().owner==Routine::Layout);
            }
        });
    }
    CHECK(handlers.size()==75 && test->converted.m.executions().transfers.empty());
    for(U request:{0x8001,0x101,0x8075,0x175,0x80ff,0x1ff}) {
        auto in=screen(0xf5ac);
        put(in.state,0xde10,request,2);put(in.state,0xde54,42,2);put(in.state,0xde56,2,2);
        test->start(in,0xf5ac);
        test->suffix([](Lane& l){l.until(stop);});
        CHECK(test->changed.state.word(0xde54)==42 && test->changed.state.word(0xde56)==2 &&
              !test->converted.trace.reached(0xf5dc));
    }
    std::cout<<"117 new and 117 retained panel selections, 75 handlers, claimed and close skips matched\n";
}

inline void invalid_panels(const Cartridge& cart) {
    U faults=0;
    auto reject=[&](U pc,U request,U current,U data,std::string_view reason,bool displacement=false) {
        auto lane=std::make_unique<Lane>(cart);
        auto in=screen(pc);
        if(pc==0xf5b0 || pc==0xf5b2) in.cpu.sr=0x2700;
        if(pc==0xf5ba || (pc==0xf5b0 && !request)) in.cpu.sr=0x2704;
        put(in.state,0xde10,request,2);put(in.state,0xde54,current,2);
        in.cpu.d[0]=data;
        lane->start(in);
        auto snap=std::make_unique<Snapshot>();
        // Start from an actual frame with its physical return in RAM.
        // Invalid values must not pass through checkpoint publication.
        if(displacement) {
            lane->checkpoint(*snap);
            auto r=lane->m.main().registers();
            r.prefetch^=4;
            lane->source.initialize(r);
            Original::replace_main(*snap,lane->source);
            reject_checkpoint(cart,*snap,reason);
        } else {
            Original::awaiting_publication(lane->m,Image{});
            const auto discarded=lane->discarded;
            const auto count=lane->m.executions();
            bool rejected=false;
            try {lane->m.step();} catch(const std::runtime_error& e) {
                if(!std::string_view(e.what()).starts_with(reason)) throw;
                rejected=true;
            }
            CHECK(rejected && lane->m.failed() && !lane->saved && lane->discarded==discarded+1);
            CHECK(!lane->m.time() && lane->m.state().ram==in.state.ram && lane->trace.steps.empty());
            CHECK(lane->m.executions()==count);
        }
        ++faults;
    };
    for(U bad:{117,255}) for(U pc:{0xf5ac,0xf5b0,0xf5b2,0xf5b4})
        reject(pc,bad,1,0,"Invalid layout request");
    for(U bad:{117,255,256,16384,65535}) {
        reject(0xf5ac,0,bad,0,"Invalid layout request");
        for(U pc:{0xf5b0,0xf5ce,0xf5d2}) reject(pc,0,bad,0,"Invalid retained layout");
        for(U pc:{0xf5c4,0xf5d6}) reject(pc,0,0,bad,"Invalid saved layout index");
    }
    for(U bad:{1,2,3,468,1024,65532}) for(U pc:{0xf5d8,0xf5dc})
        reject(pc,0,0,bad,"Invalid saved layout index");
    reject(0xf5dc,0,0,0,"Invalid layout displacement",true);
    reject(0xf5b4,0x8075,1,0,"Invalid layout request");
    for(U key:{116,117,255}) for(U pc:{0xf5ba,0xf5bc,0xf5c0}) {
        if(key>=117) {
            reject(pc,pc==0xf5c0?257:256+key,1,pc==0xf5c0?256+key:0,"Invalid claimed layout");
            continue;
        }
        auto lane=std::make_unique<Lane>(cart);
        auto in=screen(pc);
        in.cpu.sr=0x2704;
        // Only one source is live at a time. Poison the unused copy.
        put(in.state,0xde10,pc==0xf5c0?511:256+key,2);
        in.cpu.d[0]=pc==0xf5c0?256+key:511;
        lane->start(in);
        Original::awaiting_publication(lane->m,Image{});
        lane->until(0xf5c8);
        CHECK(lane->saved==1 && !lane->discarded && lane->m.state().word(0xde54)==key);
    }
    reject(0xf5c8,1,117,1,"Invalid retained layout");
    CHECK(faults==59);
    std::cout<<faults<<" invalid layout selections rejected before retirement or save\n";
    // Exercise the conversion's own guards without a console dispatcher.
    Fixture bus(cart);
    auto isolated=[&](U pc,U value,std::string_view why,bool changed=false) {
        prepare_trial(bus,pc,0,0,never);
        bus.w.d[0]=value;
        if(changed) bus.w.prefetch^=4;
        const auto before=bus.w;
        const auto at=bus.now;
        try {execute_routine(Routine::Layout,bus.w,bus);}
        catch(const std::logic_error& error) {
            CHECK(error.what()==why && bus.events.empty() && bus.now==at && bus.w==before);
            return;
        }
        throw std::logic_error("Accepted invalid isolated selector");
    };
    isolated(0xf5c0,373,"Invalid claimed layout");
    isolated(0xf5c4,117,"Invalid new layout");
    isolated(0xf5d6,16384,"Invalid layout index");
    isolated(0xf5d8,1024,"Invalid scaled layout index");
    isolated(0xf5dc,2,"Invalid layout slot");
    isolated(0xf5dc,468,"Invalid layout slot");
    isolated(0xf5dc,0,"Invalid layout slot",true);
    std::cout<<"Seven isolated selector faults left registers, clock and bus unchanged\n";
}

inline void panel_paths(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    for(U key:{11,20,40,108,109}) for(bool alternate:{false,true}) {
        auto in=screen(0xf5ac);
        put(in.state,0xde10,key,2);
        put(in.state,0xcb20,alternate?0x8001:1,2);put(in.state,0xcb22,alternate?0x8001:1,2);
        put(in.state,0xc658,alternate,2);put(in.state,0xc020,41,1);
        U pc=key==40 ? 0x105fe : key>=108 ? 0x10efc : 0xfd74;
        test->start(in,pc);
        test->suffix([&](Lane& l){
            auto p=l.m.continuation();
            const auto counts=l.m.executions();
            l.m.step();
            CHECK(l.pc()==(key==40 ? 0xd128 : key>=108 ? (alternate?0x10f00:0x11350) : 0x1135a));
            if(!l.original) {
                auto q=l.m.continuation();
                auto& stats=l.m.executions();
                CHECK(q.depth==p.depth+(key==40));
                if(key==40) {
                    CHECK(q.top().kind==FrameKind::Converted && q.top().target==0x10602 &&
                          q.top().entry==0xd128 && q.top().owner==Routine::Town);
                    CHECK(stats.entries[unsigned(Routine::Town)]==counts.entries[unsigned(Routine::Town)]+1);
                    CHECK(stats.transfers==counts.transfers);
                } else {
                    const bool take=key<108 || !alternate;
                    const U resume=key==11?0xfd10:key==20?0xffe4:0xf5e0;
                    CHECK(q.top().sp==p.top().sp && q.top().target==resume && q.top().tail==(take?pc:0));
                    CHECK(stats.entries[unsigned(Routine::Text)]==counts.entries[unsigned(Routine::Text)]+take);
                    CHECK(stats.exits[unsigned(Routine::Layout)]==counts.exits[unsigned(Routine::Layout)]+take);
                    CHECK(stats.transfers==counts.transfers);
                }
            }
            l.until(0xf5e0);
            CHECK(l.m.main().getISP()==stack);
            l.until(stop);
            CHECK(l.m.state().word(0xde56)==1);
        });
    }
    CHECK(seen.contains({0xd138,0x10602}) && seen.contains({0xd136,0xd138}));
    CHECK(seen.contains({0x10efc,0x11350}) && seen.contains({0x10efc,0x10f00}));
    // The field menu calls the converted contact check on a new stack slot.
    auto in=screen(0x9c0c);
    in.cpu.a[0]=0xffffe000;
    test->start(in,0x9c0c);
    test->suffix([](Lane& l){
        l.m.step();
        CHECK(l.pc()==0x71d0 && l.m.state().longword(stack-4)==0x9c10);
        l.until(0x9c10);
        CHECK(l.m.main().getISP()==stack);
    });
    std::cout<<"Shared number tails, both conditional successors, price and contact returns matched\n";
}

// Replay only the field update between the scheduled wait and the
// next upload. Supply the caller and pad, keeping each lane's real
// window stack, cursor objects, script queue and video state.
inline void panel_sequence(const Cartridge& cart) {
    auto damaged=std::make_unique<Lane>(cart);
    auto film=std::make_unique<WindowFrames>(cart);
    auto& f=*film;
    auto& s=f.state();
    auto tick=[&](B buttons=0) {
        for(auto l:{&f.lanes.reference,&f.lanes.converted,&f.lanes.player}) {
            auto in=WindowFrames::background();
            in.cpu.pc=0x7d6e;
            if(f.frames) in.state=l->m.state();
            else {
                in.state.ports.direction={64,64,64};
                put(in.state,0xc600,2,2);
                put(in.state,0xc60a,1,2);
                put(in.state,0xcd16,0x4082,2);
                put(in.state,0xcd18,0x4082,2);
            }
            // The pad can be read before the next frame latch.
            in.state.ports.buttons=buttons;
            l->pad.changes={{0,buttons}};
            l->pad.limit=1000;
            l->start(in);
            if(!f.frames && l==&f.lanes.converted) {
                damaged->pad=l->pad;
                damaged->start(in);
                damaged->before_picture=Original::change_wait_byte;
                damaged->until(0x7d92,60000);
            }
        }
        f.lanes.suffix([&](Lane& l) {
            l.until(0x7d92,60000);
            CHECK(l.frames==f.frames+1 && l.trace.pictures.size()==1);
            if(l.detailed) CHECK(l.trace.reached(0x5c82) && l.trace.reached(0x937a) &&
                                 l.trace.reached(0x99d2) && l.trace.reached(0xf5ac));
        });
        ++f.frames;
    };
    constexpr B confirm=64,cancel=32;
    auto quiet=[&](U frames) {while(frames--) tick();};
    auto latch_control=[&] {
        const auto& clean=f.lanes.reference.trace;
        const auto& actual=f.trace();
        const auto pos=clean.latches.at(0);
        CHECK(pos.frame==f.frames && clean.events.at(pos.event).kind==verification::Event::Pad);
        if(f.frames==1) CHECK(pos.event==835 && pos.time==25800);
        clean.compare(actual,f.frames+1);
        for(bool ram:{false,true}) {
            auto bad=actual;
            if(ram) bad.pictures.at(0).ram[0xde41]^=1;
            else bad.events.at(pos.event).b^=1;
            try {clean.compare(bad,f.frames+1);}
            catch(const std::runtime_error& e) {
                const auto expected="frame "+std::to_string(f.frames)+" half tick "+
                    std::to_string(pos.time)+" event "+std::to_string(pos.event)+
                    (ram?" field music frame ram":" field b ");
                CHECK(std::string_view(e.what()).starts_with(expected));
                continue;
            }
            throw std::logic_error("Missing normal trace difference");
        }
        std::cout<<"Pad and picture faults at frame "<<f.frames<<" event "<<pos.event
                 <<" half tick "<<pos.time<<" matched\n";
    };
    tick(confirm);
    latch_control();
    // One live change produces two observations. The later bus read
    // must never hide the RAM difference at the preceding input latch.
    const auto& clean=f.lanes.reference.trace;
    const auto& altered=damaged->trace;
    const auto index=std::mismatch(clean.events.begin(),clean.events.end(),
                                   altered.events.begin(),altered.events.end()).first-clean.events.begin();
    CHECK(index==843 && clean.events.at(index).at==26026);
    CHECK(clean.pictures.at(0).ram[0xf62a]!=altered.pictures.at(0).ram[0xf62a]);
    bool first=false;
    try {clean.compare(altered);}
    catch(const std::runtime_error& e) {
        first=std::string_view(e.what()).starts_with("frame 1 half tick 25800 event 835 field music frame ram ");
    }
    CHECK(first);
    std::cout<<"Live wait byte localized to frame 1 event 835 before read 843\n";
    CHECK(s.word(0xde10)==257 && s.word(0xde56)==1 && f.trace().reached(0xf5e0));
    quiet(4);
    CHECK(s.word(0xde40)==1 && s.word(0xde56)==1 && !f.trace().reached(0xf5dc));
    tick();
    CHECK(!s.word(0xde10) && s.word(0xde04)==1 && s.word(0xde56)==2);
    CHECK(s.word(0xe000)==1 && s.word(0xe032)==4 && f.trace().reached(0x1132a));
    tick();
    CHECK(s.word(0xde50)==4 && s.word(0xde56)==2);
    const auto parent=s.video.image;
    tick(confirm);
    CHECK(s.word(0xde80)==0 && !s.word(0xde54) && s.byte(0xf603)==32);
    window_faults(f,0x11080);
    tick();
    CHECK(s.word(0xde10)==258 && s.word(0xde54)==2 && s.word(0xde56)==1);
    quiet(5);
    CHECK(s.word(0xde04)==2 && s.word(0xde50)==2 && s.word(0xde56)==2 && parent!=s.video.image);
    tick(cancel);
    CHECK(s.word(0xde10)==0x8001 && s.word(0xde54)==1 && s.word(0xde58)==1);
    quiet(5);
    CHECK(s.word(0xde04)==1 && s.word(0xde50)==4 && !s.word(0xde10));
    tick(cancel);
    CHECK(s.word(0xde10)==0x8001 && !s.word(0xde54) && !s.word(0xde58));
    quiet(5);
    CHECK(s.word(0xde40)==1 && s.word(0xde10)==0x8001 && !s.word(0xde04));
    // The first eligible press reopens the parent on the very update
    // that finishes restoring it. A hold must not supply another edge.
    tick(confirm);
    CHECK(s.word(0xf602)==0x2020 && s.word(0xde10)==257 && s.word(0xde56)==1);
    tick(confirm);
    CHECK(s.word(0xf602)==0x2000 && s.word(0xde56)==1);
    tick();
    CHECK(!s.word(0xf602) && s.word(0xde56)==1);
    quiet(4);
    CHECK(s.word(0xde50)==4 && s.word(0xde54)==1);
    tick(confirm);
    quiet(6);
    CHECK(s.word(0xde04)==2 && s.word(0xde50)==2 && s.word(0xde54)==2);
    tick(2);
    CHECK(s.word(0xde50)==0x102);
    tick(confirm);
    CHECK(s.word(0xde82)==1 && !s.word(0xde54));
    tick();
    CHECK(s.word(0xcd00) && s.word(0xde5a)==1 && s.word(0xde54)==8);
    for(U i=0;i<16 && s.word(0xde10);++i) tick();
    CHECK(s.word(0xde04)==3 && s.word(0xcd10) && !s.word(0xcd00) &&
          s.longword(0xcd12)==0xffffcd40 && f.trace().reached(0x110ee));
    tick();
    CHECK(s.longword(0xcd12)==0xffffcd41 && f.trace().reached(0xfb56));
    tick(confirm);
    CHECK(s.word(0xcd20)==1 && s.word(0xcd10));
    tick(confirm);
    CHECK(!s.byte(0xf603) && !s.word(0xcd20));
    tick();
    CHECK(!s.word(0xf602));
    CHECK(f.frames==60);
    latch_control();
    std::cout<<f.frames<<" field updates, nested cursor, both cancellations, immediate reopen, "
                "message queue, taps, hold and release matched\n";
}
} // namespace frame_tests
