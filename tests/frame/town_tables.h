// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "map_calls.h"

namespace frame_tests {
// Keep the actual callers even for an isolated update. The service and
// field share the final leader test but have different continuations.
inline Input town_update(bool room,U pc) {
    auto in=screen(pc);
    in.state.image={};
    in.caller=room?0x83ec:0x7d8a;
    put(in.state,stack,in.caller+4);
    put(in.state,stack+4,stop);
    return in;
}

inline void town_choices(const Cartridge& cart) {
    Edges visits;
    auto test=std::make_unique<Restore>(cart,Mode::Standard,visits);
    auto bus=std::make_unique<Fixture>(cart);
    auto lane=std::make_unique<Lane>(cart);
    std::set<U> handlers;
    U choices=0,closing=0,bad=0;
    for(auto t:town_tables) {
        const auto site=region(t.pc);
        CHECK(site && site->owner==Routine::Town && site->flow==Flow::Jump && site->slots==t.count);
        for(U i=0;i<t.count;++i) {
            // The dispatcher reads a word one larger than its phase
            // index. Four shops put an exit before the first phase.
            const bool service=t.read()==0xaef6;
            const bool exit=service && !t.first() && !i;
            auto in=town_update(t.pc<0xd7be,t.pc<0xd7be?0xaee4:0xd7be);
            in.cpu.d[0]=0xfadeffff;
            in.cpu.d[1]=0x9876ffff;
            if(t.pc==0xaf24) {
                put(in.state,0xf760,i,2);
                put(in.state,0xde58,2,2);
            } else if(service) {
                U desk=0;
                auto outer=region(0xaf24);
                for(;desk<outer->slots;++desk) {
                    U slot=outer->slot(desk),next=slot+2+std::int16_t(cart.word(slot+2));
                    if(next==t.pc-6 || next==t.pc-14) break;
                }
                CHECK(desk<outer->slots);
                put(in.state,0xf760,desk,2);
                put(in.state,0xde58,exit?2:i+t.first()+1,2);
                if(exit) put(in.state,0xde5a,1,2);
            } else if(t.pc==0xb0f6) {
                put(in.state,0xf760,1,2);
                put(in.state,0xde58,6,2);
                put(in.state,0xdec4,i,2);
            } else {
                put(in.state,0xde70,1,2);
                put(in.state,0xde6e,t.pc==0xd86e?i*256:t.pc==0xd8a2?i:0x301+i,2);
            }
            const auto slot=site->slot(i);
            const U handler=slot+2+std::int16_t(cart.word(slot+2));
            if(exit) {
                // Compare the real arrival and, separately, force the
                // indexed selection of the very same branch.
                test->start(in,slot);
                test->suffix([&](Lane& l){l.m.step();CHECK(l.pc()==0xd066);});
                ++closing;
                in=town_update(true,t.pc-6);
                in.cpu.d[1]=0xdead0000;
            }
            test->start(in,t.pc);
            test->suffix([&](Lane& l) {
                CHECK(W(l.m.main().getD(t.reg()))==4*(i+t.first()));
                l.m.step();
                CHECK(l.pc()==slot && l.m.main().getISP()==stack);
                l.m.step();
                CHECK(l.pc()==handler && l.m.main().getISP()==stack);
            });
            handlers.insert(handler);
            ++choices;
        }
        auto reject=[&](U pc,U value) {
            auto in=screen(pc);
            in.cpu.d[t.reg()]=t.first()*(pc==t.pc-6?1:4);
            in.state.image={};
            lane->start(in);
            lane->checkpoint(test->changed);
            lane->source.restore(test->changed.cpu);
            lane->source.setD(t.reg(),value);
            Original::desk_registers(test->changed,lane->source);
            in.cpu.d[t.reg()]=value;
            map_save(cart,test->changed,"Invalid town table index");
            bus->begin(in.cpu,0);
            const auto before=bus->w;
            try {execute_routine(Routine::Town,bus->w,*bus);}
            catch(const std::logic_error& e) {
                CHECK(std::string_view(e.what())=="Invalid town table index");
                CHECK(bus->w==before && bus->events.empty() && !bus->now);
                ++bad;
                return;
            }
            throw std::logic_error("Accepted invalid town table index");
        };
        for(U raw:{t.count+t.first(),0x4001u,65535u}) reject(t.pc-6,raw);
        for(U offset:{4u*(t.count+t.first()),2u,65532u}) {
            reject(t.pc-4,offset);
            reject(t.pc,offset);
        }
    }
    // Catch a forged service, party choice or speaker in RAM before
    // the read. A later mask could make the same number look valid.
    struct Read {U pc,addr,bytes,limit;};
    constexpr Read inputs[]{
        {0xaf1a,0xf760,2,19},{0xb0ec,0xdec4,2,3},{0xd864,0xde6e,1,4},
        {0xd890,0xde6f,1,65},{0xe988,0xde6f,1,4}
    };
    for(auto [pc,addr,bytes,limit]:inputs) {
        auto in=screen(pc);
        in.state.image={};
        put(in.state,addr,limit-1,bytes);
        lane->start(in);
        lane->checkpoint(test->changed);
        map_save(cart,test->changed);
        for(U invalid:{limit,bytes==1?255u:65535u}) {
            put(test->changed.state,addr,invalid,bytes);
            map_save(cart,test->changed,"Invalid town selection");
            ++bad;
        }
    }
    CHECK(choices==273 && handlers.size()==255 && closing==4 && bad==226);
    std::cout<<choices<<" town slots, "<<handlers.size()<<" destinations, four closing paths and "
             <<bad<<" invalid indices checked\n";
}
// At entry and interrupt return the live registers still belong to
// the caller. During the handler the saved copy on the stack is decisive.
inline void suspended_town(const Cartridge& cart) {
    U checks=0;
    auto pair=std::make_unique<music_tests::Pair>(cart);
    for(auto table:town_tables) for(unsigned delta:{4,0}) {
        auto in=screen(table.pc-(delta?6:4));
        in.state.image={};
        in.cpu.sr=0x2504;
        in.cpu.d[table.reg()]=0xaba00000+table.first()*(delta?1:4);
        in.state.video.irq=true;
        in.state.vertical.visible=1;
        pair->start(in);
        for(auto l:{&pair->a,&pair->b}) {
            l->m.step();
            CHECK(l->pc()==table.pc-delta);
            l->m.step();
            CHECK(l->pc()==vertical_entry);
        }
        for(U point:{vertical_entry,0x5a94u,0xb9886u,0x5b16u,vertical_return}) {
            pair->a.until(point);
            pair->b.until(point);
            pair->check();
            const auto& saved=pair->y;
            const auto& irq=saved.progress.stack[1];
            CHECK(irq.kind==FrameKind::Interrupt && irq.target==table.pc-delta);
            map_save(cart,saved);
            auto bad=std::make_unique<Snapshot>(saved);
            if(point==vertical_entry || point==vertical_return)
                Original::selection_byte(*bad,pair->b.source,table.reg(),2);
            else put(bad->state,irq.sp-62+4*table.reg()+2,2,2);
            map_save(cart,*bad,"Invalid town table index");
            ++checks;
        }
        for(auto l:{&pair->a,&pair->b}) {
            l->m.step();
            CHECK(l->pc()==table.pc-delta);
            l->until(region(table.pc)->slot(0));
        }
        pair->check();
    }
    CHECK(checks==240);
    std::cout<<checks<<" suspended town selectors checked before save publication\n";
}
} // namespace frame_tests
