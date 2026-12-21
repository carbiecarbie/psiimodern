// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "music_pair.h"

namespace music_tests {
template<class Check> void reject_change(Check verify,Time at,size_t where,std::string field,unsigned frame=1) {
    try {verify();}
    catch(const std::runtime_error& e) {
        const auto prefix="frame "+std::to_string(frame)+" half tick "+std::to_string(at)+" event "+
                          std::to_string(where)+" field "+field;
        if(!std::string_view(e.what()).starts_with(prefix))
            throw std::runtime_error("Expected "+prefix+", received "+e.what());
        std::cout<<e.what()<<'\n';
        return;
    }
    throw std::runtime_error("Undetected "+field);
}

inline void damage_trace(const Trace& control,Trace& actual) {
    // Mutate a clean live comparison one field at a time. In particular
    // keep the instruction history intact when testing missing bus reads.
    const Trace clean=actual;
    auto verify=[&]{control.compare(actual);};
    auto& events=actual.events;
    auto find=[&](auto match) {
        auto i=std::find_if(events.begin(),events.end(),match);
        CHECK(i!=events.end());
        return size_t(i-events.begin());
    };
    auto edit=[&](size_t at,auto change,std::string field) {
        change(at);
        reject_change(verify,std::min(clean.events.at(at).at,events.at(at).at),at,field);
        actual=clean;
        verify();
    };
    verify();
    auto slot=find([](auto e){return e.kind==Event::Main && e.pc==0xb9eea && e.a==0xb9f36;});
    edit(slot,[&](auto i){events[i].a-=4;},"a");
    auto read=find([](auto e){return e.kind==Event::Main && e.pc==0xb9eee && e.a==stream;});
    auto next_field=[&](size_t i) {
        return events[i].kind==events[i+1].kind ? "time" : "kind";
    };
    edit(read+1,[&](auto i){auto copy=events[read];events.insert(events.begin()+i,copy);},next_field(read));
    edit(read,[&](auto i){events.erase(events.begin()+i);},next_field(read));
    auto ret=find([](auto e){return e.kind==Event::Main && e.pc==0xb9ef0 && e.a==stack-2;});
    edit(ret,[&](auto i){events[i].b=0x9a34;},"b");
    edit(read,[&](auto i){++events[i].at;},"time");
    auto push=find([](auto e){return e.kind==Event::Main && e.pc==0xb9eea && e.a==stack-8;});
    edit(push,[&](auto i){events.erase(events.begin()+i);},next_field(push));
    auto low=find([](auto e){return e.kind==Event::Main && e.pc==0xb9eea && e.a==stack-6;});
    edit(push,[&](auto i){std::swap(events[i],events[low]);},"time");
    auto last=actual.steps.back();
    actual.steps.pop_back();
    reject_change(verify,last.at,events.size(),"completed instruction");
    actual=clean;
    verify();
}

inline void invalid_destinations(const Cartridge& cart) {
    // A bare checkpoint cannot manufacture a call by pointing at a
    // valid routine, one of its operands, or one of the eight gaps.
    for(unsigned pc:{0xb9886,0xb98b4,0xb9888,0xb9eea,0xb9eee,0xba1b6,0xba1fc,0x5e12,
                     0xb9cb8,0xb9eb6,0xba002,0xba060,0xba148,0xba2dc,0xba49c,0xba814}) {
        auto lane=std::make_unique<Lane>(cart);
        auto snap=std::make_unique<Snapshot>();
        lane->checkpoint(*snap);
        auto r=lane->m.main().registers();
        r.pc=pc;r.opcode=cart.word(pc);r.prefetch=cart.word(pc+2);
        lane->source.initialize(r);
        snap->cpu=lane->source.checkpoint();
        lane->restore(*snap);
        Original::awaiting_publication(lane->m,Image{});
        bool rejected=false;
        try {lane->m.step();} catch(const std::runtime_error&) {rejected=true;}
        CHECK(rejected && lane->m.failed() && !lane->saved && lane->discarded==1);
        CHECK(lane->trace.steps.empty() && !lane->m.time());
    }
    for(unsigned pc:{0xb9c4a,0xb9cf8,0xb9eea,0xba418,0xba8b8}) {
        for(unsigned offset:{2u,4u*region(pc)->slots,0xfffcu}) {
            auto lane=std::make_unique<Lane>(cart);
            Input in(pc);
            in.cpu.d[pc==0xba418?0:5]=offset;
            lane->start(in);
            Original::awaiting_publication(lane->m,Image{});
            bool rejected=false;
            try {lane->m.step();} catch(const std::runtime_error& e) {
                rejected=std::string_view(e.what()).find("Invalid sound selector")!=std::string_view::npos;
            }
            CHECK(rejected && lane->m.failed() && !lane->saved && lane->discarded==1);
        }
    }
}

inline void save_refusals(const Cartridge& cart,const Snapshot& checkpoint,const fs::path& root) {
    const auto n=checkpoint.progress.depth;
    CHECK(n>=2);
    for(unsigned fault=0;fault<19;++fault) {
        auto path=root/std::to_string(fault);
        SaveStore disk(path);
        Image last{},next{};
        disk.store(last);
        next[0]=next[4096]=next[0x39f]=next[4096+0x39f]=1;
        auto lane=std::make_unique<Lane>(cart);
        lane->disk=&disk;
        if(fault!=18) Original::permit_directed_restore(lane->m);
        Snapshot s=checkpoint;
        auto& p=s.progress;
        auto& inner=p.stack[n-1];
        auto& outer=p.stack[n-2];
        CHECK(inner.target==0xb9eee && outer.target==0xb9962);
        switch(fault) {
        case 0: break; // Clean publication through the actual store.
        case 1: put(s.state,outer.sp,0xb9a34);break;
        case 2: put(s.state,inner.sp,0xb9a34);break;
        case 3: --p.depth;break;
        case 4: ++inner.depth;break;
        case 5: ++outer.pc;break;
        case 6: p.stack[n-2]={};break;
        case 7: inner.caller=0xb995e;break;
        case 8: p.depth=Progress::capacity+1;break;
        case 9: outer.target=0xb9a34;put(s.state,outer.sp,outer.target);break;
        case 10: inner.caller=0;break;
        case 11: inner.next_sp+=2;break;
        case 12: inner.entry=0xba1b6;break;
        // These substitutions can form a different, internally consistent
        // stack. Only the call captured at this checkpoint may resume.
        case 13: inner.entry=0xb9f36;break;
        case 14:
            CHECK(n>=3);
            outer.caller=0xb9a30;
            p.stack[n-3].pc=outer.target=0xb9a34;
            put(s.state,outer.sp,outer.target);
            break;
        case 15: p.stack[0].entry=0xba832;break;
        case 16: inner.rules.experience=4;break;
        case 17: outer.pc=0xba1fc;break;
        case 18: break; // A test-only caller cannot enter an ordinary player.
        }
        lane->restore(s);
        Original::awaiting_publication(lane->m,next);
        bool failed=false;
        try {lane->m.step();}
        catch(const std::runtime_error& e) {
            CHECK(std::string_view(e.what()).find("half tick")!=std::string_view::npos);
            failed=true;
        }
        CHECK(failed==bool(fault) && lane->m.failed()==failed);
        CHECK(lane->saved==!failed && lane->discarded==failed);
        CHECK(disk.image()==(failed?last:next));
        CHECK(Replay::initial(path/"psii.sav")==disk.image());
    }
}
} // namespace music_tests
