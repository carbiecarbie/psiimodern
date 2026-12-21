// SPDX-License-Identifier: GPL-3.0-or-later
#include "music_restore.h"
#include "music_faults.h"
#include "music_requests.h"
#include "music_board.h"
#include "music_systems.h"

namespace music_tests {
constexpr unsigned readers[]{0xb995e,0xb9a30,0xb9aa6,0xb9b5a,0xb9bb2};
constexpr Edge helpers[]{
    {0xb9fa4,0xba7b4},{0xb9fba,0xba7b4},{0xba054,0xba954},{0xba09c,0xba8ae},
    {0xba0c8,0xba8ae},{0xba0f6,0xba8ae},{0xba182,0xba5cc},{0xba1a4,0xba832},
    {0xba1e2,0xba954},{0xba1f6,0xba776},{0xb9fb6,0xba4f8},{0xba12e,0xba9ec},
    {0xba144,0xba9ec},{0xba1b6,0xba832},{0xba1c0,0xba8ae},{0xba2b6,0xba8ae},
    {0xba2f6,0xbaa04}
};

Input command(unsigned reader,unsigned cmd,unsigned variant=0) {
    Input in(reader-8);
    auto& s=in.state;
    in.cpu.d[5]=0x76541100|cmd;
    s.ram[0xc000]=0;
    if(cmd==0xe1 || cmd==0xf2) s.ram[0xd01b]=variant&1;
    if(cmd==0xe0 && variant) {
        s.ram[0xc000]=1;
        s.ram[0xd000]=variant==1?0x81:0;
    }
    if(cmd==0xe5 && variant) s.ram[0xc000]=3;
    if((cmd==0xe6 || cmd==0xe7) && variant) s.ram[0xc000]=0x80;
    if(cmd==0xe8) {
        s.ram[0xc000]=variant%2;
        if(variant) {
            for(unsigned n=0;n<9;++n) s.ram[0xd060+48*n]=n==1?0x84:0x80;
            if(variant==3) s.ram[0xd1e0]=0;
        }
    }
    if(cmd==0xef && variant) s.ram[0xd231]=2;
    if(cmd==0xf7) s.ram[0xc001]=variant?2:1;
    if(cmd==0xf7 && variant==2) s.ram[0xd232]=2;
    if(cmd==0xee || cmd==0xfc || cmd==0xfd) s.ram[0xc000]=variant;
    if(cmd==0xf1) s.ram[0xc000]=0x5b;
    return in;
}
unsigned next_reads(const Trace& trace) {
    unsigned reads=0;
    for(auto e:trace.events) if(e.kind==Event::Main && e.pc==0xb9eee && !(e.d&256) && e.d==5) {
        CHECK(e.c==1);
        ++reads;
    }
    return reads;
}
// The ninth active record in the scan is also the one selected by
// $BA0AA. First prove that the original sees the same bit twice, with
// no write to it in between. Independently clear it at the settled
// boundary on both lanes to force the other arm of the second test.
void ninth_record(Pair& pair) {
    for(bool inject:{false,true}) {
        pair.start(command(readers[0],0xe8,1));
        for(auto lane:{&pair.a,&pair.b}) {
            lane->until(0xba0b0);
            auto& trace=lane->trace;
            constexpr unsigned flag=0xffd1e0;
            CHECK(lane->m.main().getA(3)==flag);
            unsigned reads=0;
            for(const auto& e:trace.events) if(e.kind==Event::Main && e.d==5 && e.pc==0xba080) {
                CHECK(e.c==1 && e.a==0xffd060+48*reads && (e.b&128));
                ++reads;
            } else if(reads==9 && e.kind==Event::Main && (e.d&256)) {
                CHECK(e.a>flag || e.a+e.c<=flag);
            }
            CHECK(reads==9 && (lane->m.state().byte(flag)&128));
            if(inject) {
                auto snap=std::make_unique<Snapshot>();
                lane->checkpoint(*snap);
                auto prefix=std::move(trace);
                snap->state.ram[flag&65535]&=127;
                lane->restore(*snap);
                trace=std::move(prefix);
            }
            lane->until(readers[0]+4);
            CHECK(trace.reached(0xba0b6) && trace.reached(0xba0cc));
            CHECK(trace.reached(0xba0ba)==!inject);
        }
        pair.check();
    }
    CHECK(pair.visits.contains({0xba0b6,0xba0ba}) && pair.visits.contains({0xba0b6,0xba0cc}));
    std::cout<<"Ninth track rechecked unchanged, then cleared before the second test\n";
}
void dispatch(Pair& pair) {
    std::set<unsigned> slots;
    for(unsigned reader:readers) {
        // The last note must bypass the table, even with high bits set.
        pair.prove(command(reader,0xdf),reader+6);
        CHECK(!pair.b.trace.reached(reader) && !pair.b.trace.reached(0xb9eea));
        for(unsigned cmd=0xe0;cmd<=0xff;++cmd) {
            for(unsigned v=0;v<(reader==readers[0]?4u:1u);++v) {
                try {pair.prove(command(reader,cmd,v),reader+4);}
                catch(...) {
                    std::cerr<<"reader $"<<std::hex<<reader<<" command $"<<cmd<<" variant "<<v<<'\n';
                    throw;
                }
                const auto& t=pair.b.trace;
                unsigned slot=0xb9ef2+4*(cmd-0xe0);
                CHECK(t.reached(reader) && t.reached(slot));
                auto it=std::find_if(t.steps.begin(),t.steps.end(),[](auto& e){return e.pc==0xb9eea;});
                CHECK(it!=t.steps.end() && it->state.pc==slot && it->state.ssp==stack-8);
                CHECK(t.steps.back().state.ssp==stack);
                CHECK(next_reads(t)==unsigned(!t.reached(0xba1fa)));
                slots.emplace(slot);
            }
        }
    }
    CHECK(slots.size()==32);
    ninth_record(pair);
    Edges delivered;
    for(auto [pc,dest]:pair.visits) {
        if(pc<0xb9ede || pc>=0xba2fa) continue;
        auto site=region(pc);
        CHECK(site);
        if(site->flow!=Flow::Return && (dest<0xb9ede || dest>=0xba2fa))
            delivered.emplace(pc,dest);
    }
    CHECK(delivered==Edges(std::begin(helpers),std::end(helpers)));
    CHECK(pair.visits.contains({0xba796,0xba1b6}));
    for(auto [pc,dest]:delivered) CHECK(pair.b.m.executions().edges.contains({pc,dest}));
    for(auto r:{Routine::Command,Routine::Sequence}) {
        auto& c=pair.b.m.executions();
        unsigned i=unsigned(r);
        CHECK(c.entries[i] && c.entries[i]==c.exits[i]+c.abandoned[i]);
    }
    std::cout<<"Paired 32/32 slots, 5/5 readers, 10 calls, 7 tails, helper re-entry and lower bound\n";
}

void returns(Pair& pair) {
    std::set<unsigned> resumed;
    for(auto reader:readers) for(auto cmd:{0xe1,0xf2,0xf1}) for(unsigned helper:{0,1}) {
        if(helper && cmd==0xf1) continue;
        const bool ordinary=cmd==0xf1;
        pair.prove(command(reader,cmd,helper),reader+4);
        const auto& t=pair.b.trace;
        CHECK(t.reached(0xba1f6)==bool(helper) && t.reached(0xba796)==bool(helper));
        CHECK(t.reached(0xba1c4)==ordinary && t.reached(0xb9eee)==ordinary);
        CHECK(t.reached(0xba1fa)!=ordinary && t.reached(0xba1fc)!=ordinary);
        CHECK(t.reached(0xba1c6)==(cmd==0xe1) && t.reached(0xba1ce)==!ordinary);
        CHECK(next_reads(t)==unsigned(ordinary));
        std::vector<unsigned> reads;
        for(auto e:t.events) if(e.kind==Event::Main && !(e.d&256) && e.d==5 &&
            (e.pc==0xba1c4 || e.pc==0xba1fa || e.pc==0xba1fc || e.pc==0xb9ef0 || e.pc==0xb9eee))
            reads.push_back(e.a);
        std::vector<unsigned> expected{stack-8,stack-6};
        if(ordinary) expected.push_back(stream);
        expected.insert(expected.end(),{stack-4,stack-2});
        CHECK(reads==expected);
        CHECK(pair.y.state.longword(stack-4)==reader+4 && pair.y.state.longword(stack-8)==0xb9eee);
        for(auto& s:t.steps) {
            if(s.pc==reader) CHECK(s.state.ssp==stack-4 && s.state.pc==0xb9ede);
            if(s.pc==0xba1c4) CHECK(s.state.ssp==stack-4 && s.state.pc==0xb9eee);
            if(s.pc==0xba1fa) CHECK(s.state.ssp==stack-4 && s.state.pc==0xba1fc && s.state.d[0]==0xb9eee);
        }
        auto& end=t.steps.back();
        CHECK(end.pc==(ordinary?0xb9ef0:0xba1fc) && end.state.ssp==stack && end.state.pc==reader+4);
        CHECK(end.state.a[4]==stream+unsigned(ordinary));
        if(ordinary) CHECK(end.state.d[5]==0x5b);
        else resumed.insert(end.state.pc);
    }
    CHECK(resumed.size()==5);
    std::cout<<"Ordinary read, two stops with and without helper, both stacked words and 5/5 outer targets\n";
}
void restore_calls(const Cartridge& cart,const fs::path& tape,const fs::path& output,Edges& visits) {
    auto test=std::make_unique<Restore>(cart,Mode::Standard,visits);
    for(unsigned target:{0xb995e,0xb9ede,0xb9eea,0xb9f36,0xba1c4,0xb9eee,0xb9ef0,
                         0xba1f6,0xba776,0xba796,0xba1b6,0xba832,0xba79a,0xba1fa,0xba1fc}) {
        auto input=command(readers[0],target>=0xba1f6 || target==0xba1b6 ? 0xf2 : 0xf1,1);
        test->start(input,target);
        test->suffix([](Lane& lane){lane.until(0xb9962);});
    }
    // A synthetic video phase places the pad boundary between the two
    // data strobes of the discard, with the next return still pending.
    test->start(command(readers[0],0xe1),0xba1fa);
    test->capture();
    for(auto snap:{&test->original,&test->changed,&test->plain}) {
        auto& v=snap->state.video;
        v.row=v.line=223;v.crossed_top=true;v.slot=133;v.sub=0;v.reg[1]=4;
        snap->state.clock.video=v.next=snap->state.clock.now+49;
    }
    test->rewind();
    test->suffix([](Lane& lane){lane.until(0xb9962);});
    const auto& t=test->converted.trace;
    CHECK(t.boundaries.size()==1 && t.boundaries[0].ssp==stack-8);
    std::vector<Time> edges;
    for(auto e:t.events) if(e.kind==Event::Pad ||
        (e.kind==Event::Main && e.pc==0xba1fa && e.d==5)) edges.push_back(e.at);
    CHECK(edges.size()==3 && edges[0]<edges[1] && edges[1]<edges[2]);
    // Move the second read across the pad latch, keeping all other
    // events and the retired instruction unchanged.
    auto damaged=t.events;
    auto before=std::find_if(damaged.begin(),damaged.end(),[](auto e){return e.kind==Event::Pad;});
    CHECK(before!=damaged.end());
    auto after=std::find_if(before,damaged.end(),[](auto e){
        return e.kind==Event::Main && e.pc==0xba1fa && e.a==stack-6;
    });
    CHECK(after!=damaged.end());
    auto index=after-damaged.begin();
    auto check=[&]{compare_events(t.events,damaged,{1,0,0});};
    check();
    after->at=before->at-1;
    reject_change(check,after->at,index,"time");
    // Reset in that transfer discards the entire nested command.
    test->start(command(readers[0],0xe1),0xba1fa);
    test->capture();
    for(auto snap:{&test->original,&test->changed,&test->plain})
        snap->state.reset_at=snap->state.clock.now+4*m68k_cycle;
    test->rewind();
    test->suffix([](Lane& lane){lane.m.step();});
    CHECK(test->player.pc()==0x206 && !test->changed.progress.depth && test->plain.state.resets==1);
    std::cout<<"15 call boundaries, mid-read frame and reset verified"<<std::endl;
    deep_call(cart,tape,output,visits);
}
void faults(Pair& pair,const fs::path& path) {
    pair.prove(command(0xb995e,0xf1),0xb9962);
    damage_trace(pair.a.trace,pair.b.trace);
    invalid_destinations(pair.b.cart);
    pair.start(command(0xb995e,0xe1));
    pair.b.until(0xba1fa);
    pair.b.checkpoint(pair.y);
    save_refusals(pair.b.cart,pair.y,path);

    // The single-voice tail must still resume the original caller on the
    // stack now that both ends of the former helper are converted.
    pair.start(command(0xb995e,0xf2,1));
    pair.b.until(0xba796);
    pair.b.until(0xba832);
    for(unsigned i=0;i<20000 && pair.b.pc()!=0xba888 && pair.b.pc()!=0xba914;++i)
        pair.b.m.step();
    CHECK(pair.b.pc()==0xba888 || pair.b.pc()==0xba914);
    pair.b.checkpoint(pair.y);
    auto& pending=pair.y.progress.top();
    CHECK(pending.target==0xba79a);
    put(pair.y.state,pending.sp,0xb9eee);
    pair.b.restore(pair.y);
    bool refused=false;
    try {pair.b.m.step();} catch(const std::runtime_error&) {refused=true;}
    CHECK(refused && pair.b.m.failed() && !pair.b.saved && pair.b.discarded==1);
    std::cout<<"Verified trace mutations, damaged continuations and last good save\n";
}
} // namespace music_tests

int main(int argc,char** argv) try {
    using namespace music_tests;
    CHECK(argc==5);
    auto cart=Cartridge::load(argv[1]);
    std::string_view mode=argv[2];
    auto pair=std::make_unique<Pair>(cart);
    if(mode=="dispatch") dispatch(*pair);
    else if(mode=="returns") returns(*pair);
    else if(mode=="faults") faults(*pair,argv[3]);
    else if(mode=="requests") request_cases(*pair);
    else if(mode=="board") {
        simultaneous(cart,pair->visits);
        board_cases(cart,argv[4],Mode::SinglePhase,pair->visits);
        board_cases(cart,argv[4],Mode::Worker,pair->visits);
    }
    else if(mode=="systems") {
        selectors(*pair);song_cases(*pair);track_cases(*pair);
        timing_cases(*pair);branch_cases(*pair);caller_returns(*pair);
    }
    else if(mode=="restore") restore_calls(cart,argv[4],argv[3],pair->visits);
    else throw std::logic_error("Unknown sound case");
    save_edges(fs::path(argv[3])/"edges.txt",pair->visits);
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
