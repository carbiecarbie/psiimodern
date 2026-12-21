// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "crossings.h"

namespace frame_tests {
// A save can already be pending, or become due on the first instruction
// of the restored frame. A bad continuation must fail before either.
inline void map_save(const Cartridge& cart,const Snapshot& start,std::string_view reason={}) {
    for(bool boundary:{false,true}) {
        auto copy=std::make_unique<Snapshot>(start);
        if(boundary) {
            copy->state.dirty=true;
            auto& v=copy->state.video;
            v.row=v.line=223;v.slot=164;v.sub=0;v.crossed_top=true;v.vblank=false;
            CHECK(v.wide() && consistent(copy->state.image));
        }
        auto lane=std::make_unique<Lane>(cart);
        Original::permit_directed_restore(lane->m);
        lane->restore(*copy);
        if(!boundary) Original::awaiting_publication(lane->m,copy->state.image);
        auto before=lane->m.executions();
        try {lane->m.step();}
        catch(const std::runtime_error& e) {
            if(reason.empty() || !std::string_view(e.what()).starts_with(reason)) throw;
            CHECK(lane->m.failed() && !lane->saved && lane->discarded==1);
            CHECK(lane->trace.steps.empty() && lane->trace.events.size()==1 && lane->trace.strobes.empty());
            CHECK(lane->m.time()==copy->state.clock.now && lane->m.executions()==before);
            CHECK(lane->m.state().ram==copy->state.ram);
            continue;
        }
        CHECK(reason.empty() && lane->saved==1 && !lane->discarded && lane->trace.steps.size()==1);
    }
}

inline void map_choices(const Cartridge& cart) {
    Edges seen;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,seen);
    std::set<U> handlers;
    U calls=0,faults=0,isolated=0;
    Fixture bus(cart);
    auto probe=std::make_unique<Lane>(cart);
    for(auto table:map_tables) {
        auto in=screen(table.pc-6);
        in.cpu.a[0]=0xffffe800;
        in.cpu.d[0]=0xdeafffff;
        for(U i=0;i<table.count;++i) {
            const auto slot=table.pc+(table.pc==0x36de || table.pc==0x3b00 ? 14 : 6)+4*i;
            const auto handler=slot+2+std::int16_t(cart.word(slot+2));
            put(in.state,0xe822,i,2);
            test->start(in,table.pc);
            test->suffix([&](Lane& lane) {
                CHECK(lane.m.main().getD(0)==0xdeaf0000+4*i);
                lane.m.step();
                CHECK(lane.pc()==slot && lane.m.main().getISP()==stack-4);
                CHECK(lane.m.state().longword(stack-4)==table.pc+4);
                lane.m.step();
                CHECK(lane.pc()==handler && lane.m.main().getISP()==stack-4);
                if(!lane.original) {
                    auto p=lane.m.continuation();
                    CHECK(p.depth==2 && p.top().entry==slot && p.top().caller==table.pc);
                }
            });
            handlers.insert(handler);
            ++calls;
        }
        // High bytes survive the byte shift. Reject aliases as well as
        // the first out-of-range value at all three possible restarts.
        auto fail=[&](U pc,U value) {
            auto invalid=screen(pc);
            invalid.cpu.a[0]=0xffe800;
            probe->start(invalid);
            probe->checkpoint(test->changed);
            if(pc==table.pc-6) put(test->changed.state,0xe822,value,2);
            else Original::object_register(test->changed,probe->source,false,value);
            reject_checkpoint(cart,test->changed,"Invalid map object phase");
            ++faults;
            if(pc==table.pc-6) return;
            invalid.cpu.d[0]=value;
            bus.begin(invalid.cpu,0);
            auto before=bus.w;
            try {execute_routine(region(pc)->owner,bus.w,bus);}
            catch(const std::logic_error& e) {
                CHECK(std::string_view(e.what())==(pc==table.pc?"Invalid display selector":"Invalid object phase"));
                CHECK(bus.w==before && bus.events.empty() && !bus.now);
                ++isolated;
                return;
            }
            throw std::logic_error("Invalid object selector accepted");
        };
        for(U raw:{table.count,64u,128u,256u,65535u}) {
            fail(table.pc-6,raw);
            fail(table.pc-2,raw);
        }
        for(U offset:{4*table.count,2u,256u,65534u}) fail(table.pc,offset);
    }
    CHECK(calls==69 && handlers.size()==55 && faults==350 && isolated==225);
    CHECK(test->converted.m.executions().transfers.empty());
    std::cout<<calls<<" object choices, "<<handlers.size()<<" destinations and "<<faults
             <<" invalid phases or offsets checked\n";
}

inline void paused_object(const Cartridge& cart) {
    U count=0;
    for(U call:{0x36de,0x56ce}) for(U offset:{6,2,0}) {
        auto pair=std::make_unique<music_tests::Pair>(cart);
        const U before=call-(offset==6?8:offset==2?6:2);
        auto in=screen(before);
        in.state.image={};
        in.cpu.sr=0x2504;
        in.cpu.a[0]=0xffffe800;
        in.cpu.d[0]=0xace00001;
        put(in.state,0xe822,1,2);
        in.state.video.irq=true;
        in.state.vertical.visible=1;
        pair->start(in);
        for(auto lane:{&pair->a,&pair->b}) {
            lane->m.step();
            CHECK(lane->pc()==call-offset);
            lane->m.step();
            CHECK(lane->pc()==vertical_entry);
        }
        for(U at:{vertical_entry,0x5a94u,0xb9886u,0x5b16u,vertical_return}) {
            pair->a.until(at);pair->b.until(at);
            pair->check();
            const auto& good=pair->y;
            const auto& irq=good.progress.stack[1];
            CHECK(irq.kind==FrameKind::Interrupt && irq.target==call-offset);
            const bool stored=at!=vertical_entry && at!=vertical_return;
            auto bad=std::make_unique<Snapshot>(good);
            auto replace=[&](bool address,U value) {
                if(stored) put(bad->state,irq.sp-62+(address?32:0),value);
                else Original::object_register(*bad,pair->b.source,address,value);
            };
            if(offset==6) put(bad->state,0xe822,64,2);
            else replace(false,offset==2?64:2);
            map_save(cart,*bad,"Invalid map object phase");
            *bad=good;
            if(offset==6) {
                for(U a:{0xffe801,0x2000}) {
                    replace(true,a);
                    map_save(cart,*bad,"Invalid map object address");
                }
                *bad=good;
                replace(false,0xffffffff); // not yet loaded
            } else put(bad->state,0xe822,65535,2); // old record
            map_save(cart,*bad);
            map_save(cart,good);
            ++count;
        }
        for(auto lane:{&pair->a,&pair->b}) {
            lane->m.step();
            CHECK(lane->pc()==call-offset);
            lane->until(region(call)->slot(1));
        }
        pair->check();
    }
    CHECK(count==30);
    std::cout<<count<<" suspended object choices, live and saved addresses and both save paths matched\n";
}
} // namespace frame_tests
