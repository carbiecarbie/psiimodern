// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "display.h"

namespace frame_tests {
// Force only the interrupt arrival. Both processors execute the
// interrupted instruction, the register saves and the complete service.
inline void suspended_selections(const Cartridge& cart) {
    struct Trial {
        U before, resume, source, bad;
        const char* reason;
    };
    // Sources 0 and 1 denote data registers. Other numbers are RAM bytes.
    constexpr Trial trials[]{
        {0xf5ac,0xf5b0,0xde11,117,"Invalid layout request"},
        {0xf5b4,0xf5ba,0xde11,117,"Invalid claimed layout"},
        {0xf5ba,0xf5bc,0xde11,117,"Invalid claimed layout"},
        {0xf5bc,0xf5c0,0,117,"Invalid claimed layout"},
        {0xf5ce,0xf5d2,0xde55,117,"Invalid retained layout"},
        {0xf5d6,0xf5d8,0,2,"Invalid saved layout index"},
        {0xf5d8,0xf5dc,0,2,"Invalid saved layout index"},
        {0x99ea,0x99ee,1,5,"Invalid pending field phase"},
        {0x99ee,0x9a20,0xde81,5,"Invalid field choice"},
        {0x9a20,0x9a24,1,5,"Invalid pending field phase"},
        {0x9a20,0x9a24,0,5,"Invalid saved field index"},
        {0x9a24,0x9a26,0,2,"Invalid saved field index"},
        {0x9a26,0x9a2a,0,2,"Invalid saved field index"},
        {0x9b00,0x9b02,0xde68,127,"Invalid field item"},
        {0x9b02,0x9b06,0,127,"Invalid field item"},
        {0xa612,0xa614,0xde66,52,"Invalid field technique"},
        {0xa614,0xa618,0,52,"Invalid field technique"}
    };
    U rejected=0,accepted=0;
    for(auto t:trials) {
        auto pair=std::make_unique<music_tests::Pair>(cart);
        const bool panel=t.before>=0xf5ac;
        auto in=screen(panel?0xf5ac:0x7d86);
        in.cpu.sr=0x2500;
        in.state.image={}; // Identical empty records with valid checksums.
        if(panel) {
            put(in.state,0xde10,t.resume==0xf5d2?0:33,2);
            put(in.state,0xde54,33,2);
        }
        const bool technique=t.before>=0xa600 && !panel;
        put(in.state,0xde58,technique?3:t.before>=0x9b00?4:1,2);
        put(in.state,0xde80,technique?2:0,2);
        put(in.state,0xde5a,technique?1:0,2);
        put(in.state,0xde68,5,1);
        put(in.state,0xde66,39,1);
        put(in.state,0xc002,19,2);
        pair->start(in);
        auto snap=std::make_unique<Snapshot>();
        for(auto lane:{&pair->a,&pair->b}) {
            lane->until(t.before);
            lane->checkpoint(*snap);
            snap->state.video.irq=true;
            snap->state.vertical.visible=lane->m.time()+1;
            lane->restore(*snap);
            lane->m.step();
            CHECK(lane->pc()==t.resume);
            lane->m.step();
            CHECK(lane->pc()==vertical_entry);
        }
        for(U point:{vertical_entry,0x5a94u,0xb9886u,0x5b16u,vertical_return}) {
            pair->a.until(point);
            pair->b.until(point);
            pair->check();
            const auto& clean=pair->y;
            const unsigned level=panel?1:2;
            const auto& irq=clean.progress.stack[level];
            CHECK(irq.kind==FrameKind::Interrupt && irq.target==t.resume);
            if(point==0xb9886) CHECK(clean.progress.depth>level+1);
            const bool stacked=point!=vertical_entry && point!=vertical_return;
            auto edit=[&](Snapshot& x,U source,U value) {
                if(source>1) x.state.ram[source]=B(value);
                else if(stacked) x.state.ram[(irq.sp-62+4*source+3)&65535]=B(value);
                else Original::selection_byte(x,pair->b.source,source,value);
            };
            auto probe=[&](bool beam,bool invalid,bool unused) {
                auto copy=std::make_unique<Snapshot>(clean);
                if(invalid) edit(*copy,t.source,t.bad);
                if(unused) {
                    if(t.resume==0xf5bc) edit(*copy,0,255);
                    else edit(*copy,0xde11,255);
                }
                if(beam) {
                    copy->state.dirty=true;
                    auto& v=copy->state.video;
                    v.row=v.line=223;v.slot=164;v.sub=0;v.crossed_top=true;v.vblank=false;
                    CHECK(v.wide() && consistent(copy->state.image));
                }
                auto lane=std::make_unique<Lane>(cart);
                Original::permit_directed_restore(lane->m);
                lane->restore(*copy);
                if(!beam) Original::awaiting_publication(lane->m,copy->state.image);
                const auto before=lane->m.executions();
                try {lane->m.step();}
                catch(const std::runtime_error& e) {
                    if(!invalid || !std::string_view(e.what()).starts_with(t.reason)) throw;
                    CHECK(lane->m.failed() && !lane->saved && lane->discarded==1);
                    CHECK(lane->trace.steps.empty() && lane->m.time()==copy->state.clock.now);
                    CHECK(lane->m.executions()==before && lane->m.state().ram==copy->state.ram);
                    ++rejected;
                    return;
                }
                CHECK(!invalid && lane->saved==1 && !lane->discarded && lane->trace.steps.size()==1);
                ++accepted;
            };
            for(bool beam:{false,true}) {
                probe(beam,false,false);
                probe(beam,true,false);
                if(t.resume==0xf5bc || t.resume==0xf5c0) probe(beam,false,true);
            }
        }
        for(auto lane:{&pair->a,&pair->b}) {
            lane->m.step();
            CHECK(lane->pc()==t.resume);
            lane->m.step();
        }
        pair->check();
    }
    CHECK(rejected==170 && accepted==190);
    std::cout<<rejected<<" suspended selections rejected before retirement or publication, "
             <<accepted<<" clean or unused changes accepted at five handler positions\n";
}
} // namespace frame_tests
