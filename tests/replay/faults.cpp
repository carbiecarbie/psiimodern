// SPDX-License-Identifier: GPL-3.0-or-later
#include "compare.h"
#include "../original.h"
#include <iostream>

namespace {
using namespace verification;
unsigned count{};
template<class Run>
void reject(Run run,const char* field,std::string_view position={}) {
    try { run(); }
    catch(const std::runtime_error& e) {
        std::string_view text=e.what();
        CHECK(text.starts_with("frame 17 half tick ") && text.find(" event ")!=text.npos);
        CHECK(text.find(position)!=text.npos);
        CHECK(text.find(std::string("field ")+field)!=text.npos);
        ++count;
        return;
    }
    throw std::logic_error(std::string("Accepted damage to ")+field);
}
void instructions() {
    const std::vector<Retired> clean{{1200,{},0x6bb8,false},{1280,{},0x6bbc,false}};
    auto changed=clean;
    auto compare=[&]{compare_steps(clean,changed,{17,0,200});};
    compare();
    auto fault=[&](auto mutate,std::string_view field){
        mutate(changed.front());
        reject(compare,"completed instruction",field);
        changed=clean;
    };
#define CHANGE(member) fault([](auto& x){x.member^=1;},#member)
    CHANGE(pc);CHANGE(at);CHANGE(interrupt);
    CHANGE(state.pc);fault([](auto& x){++x.state.a[0];},"state.a");fault([](auto& x){++x.state.d[0];},"state.d");CHANGE(state.usp);CHANGE(state.ssp);
    CHANGE(state.sr);CHANGE(state.opcode);CHANGE(state.prefetch);CHANGE(state.pins);
    CHANGE(state.sampled);CHANGE(state.check);CHANGE(state.data);CHANGE(state.fc);
    CHANGE(state.input);CHANGE(state.output);
#undef CHANGE
    changed.pop_back();
    reject(compare,"completed instruction","missing step");
    const std::vector<Event> bus{
        {Event::Dispatch,0x6bb8,1000}, {Event::Main,0x6bb8,1010}, {Event::Main,0x6bb8,1100},
        {Event::Dispatch,0x6bbc,1200}, {Event::Main,0x6bbc,1220}};
    auto altered=bus;
    auto combined=[&]{compare_steps(clean,changed,{17,0,200},bus,altered);};
    changed=clean;
    ++changed.back().state.d[1];
    reject(combined,"completed instruction","half tick 1280 event 205");
    ++altered[2].b;
    reject(combined,"b","half tick 1100 event 202");
    ++changed.front().state.sampled;
    altered=bus;
    ++altered[4].a;
    reject(combined,"completed instruction","half tick 1200 event 203");
    verify_execution(0x6b98,Routine::Draw,false,false,0);
    verify_execution(0x6b98,Routine::None,true,false,0);
    verify_execution(0x6b98,Routine::None,false,true,1);
    for(auto owner:{Routine::None,Routine::Draw}) {
        bool rejected=false;
        try {verify_execution(0x6b98,owner,false,false,1);}
        catch(const std::logic_error&) {rejected=true;}
        CHECK(rejected);
        ++count;
    }
    auto slots=std::to_array(registry);
    CHECK(valid_registry(slots));
    slots[1]=slots[0];
    CHECK(!valid_registry(slots));
    slots=std::to_array(registry);
    slots[1].entry=slots[0].entry+2;
    slots[1].end=slots[0].end+2;
    CHECK(!valid_registry(slots));
    const Region disjoint[]{
        {Processor::Main,Space::Cartridge,0x100,0x104,Routine::Draw,"2"},
        {Processor::Main,Space::Cartridge,0x106,0x108,Routine::Draw,"1"},
        {Processor::Main,Space::Work,0x100,0x104,Routine::Encounter,"11"},
        {Processor::Sound,Space::SoundRam,0x101,0x102,Routine::Draw,"1"}
    };
    CHECK(valid_registry(disjoint));
    CHECK(!region(0x6b99) && !region(0x6b9a) && blocked(0x6b99) && blocked(0x6b9a));
    CHECK(!region(0x6b98,Processor::Sound) && !region(0x6b98,Processor::Main,Space::Work));
}
void continuations() {
    Progress p;
    for(unsigned i=0;i<Progress::capacity;++i) {
        p.push({FrameKind::Converted,Routine::Draw});
        CHECK(p.top().depth==i+1);
    }
    const auto full=p;
    bool caught=false;
    try {p.push({});} catch(const std::logic_error&) {caught=true;}
    CHECK(caught && p==full);
    while(p.depth) p.pop();
    CHECK(p==Progress{});
    caught=false;
    try {p.pop();} catch(const std::logic_error&) {caught=true;}
    CHECK(caught && p==Progress{});
    for(auto g:entrances()) {
        CHECK(entrance(g.source) && !region(g.source) && region(g.destination));
        CHECK(!entrance(g.source+1));
    }
    for(auto& area:registry) {
        auto pc=area.entry;
        for(auto n:area.lengths) {
            auto site=region(pc);
            CHECK(site && site->owner==area.owner && site->size==2*(n-'0'));
            for(unsigned i=1;i<site->size;++i) CHECK(!region(pc+i) && blocked(pc+i));
            pc+=site->size;
        }
        CHECK(pc==area.end);
    }
}
// Use the real dispatcher, checkpoint validation, publication and failure
// callbacks. The only synthetic data are the reset vectors and caller.
void publication() {
    struct Witness final : Output,Observer {
        unsigned saves{},discards{},retired{};
        void save(const Image&) override {++saves;}
        void discard() override {++discards;}
        void completed(const Machine&,unsigned,Routine,bool) override {++retired;}
    } output;
    auto cart=Original::empty_cartridge();
    auto machine=std::make_unique<Machine>(cart,Image{},output);
    auto snap=std::make_unique<Snapshot>();
    machine->checkpoint(*snap);
    MainCpu seed(*machine);
    MainRegisters registers{};
    registers.pc=0x110fa;
    registers.ssp=0xfff800;
    registers.sr=0x2700;
    seed.initialize(registers);
    Original::replace_main(*snap,seed);
    const unsigned caller=0xf7cc, resume=caller+region(caller)->size;
    for(unsigned i=0;i<4;++i) snap->state.ram[0xf800+i]=resume>>(24-i*8);
    machine->restore(*snap);
    Original::directed_child(*machine,caller);
    machine->checkpoint(*snap);
    constexpr const char* reasons[]{"","Stale converted call","Changed stacked return",
        "Unregistered caller","Invalid continuation owner","Broken routine continuation",
        "Truncated continuation stack"};
    for(unsigned n=0;n<std::size(reasons);++n) {
        auto trial=std::make_unique<Snapshot>(*snap);
        auto& frame=trial->progress.top();
        switch(n) {
        case 1:frame.caller=0xfb32;break;
        case 2:trial->state.ram[0xf803]^=2;break;
        case 3:frame.caller|=0x1000000;break;
        case 4:frame.owner=Routine::Layout;break;
        case 5:++frame.depth;break;
        case 6:--trial->progress.depth;break;
        }
        if(n!=6) Original::match_frames(*trial);
        Witness w;
        auto test=std::make_unique<Machine>(cart,Image{},w,&w);
        Original::permit_directed_restore(*test);
        test->restore(*trial);
        Original::awaiting_publication(*test,Image{});
        const auto before=test->executions();
        try {test->step();}
        catch(const std::runtime_error& e) {
            if(!n || !std::string_view(e.what()).starts_with(reasons[n])) throw;
            CHECK(test->failed() && !w.retired && !w.saves && w.discards==1);
            CHECK(test->time()==trial->state.clock.now && test->executions()==before);
            ++count;
            continue;
        }
        CHECK(n==0 && w.saves==1 && !w.discards && w.retired==1 && test->main().getPC()==resume);
    }
    std::cout<<"Publication control and six restored-call rejections before retirement matched\n";
}

void mode_contracts() {
    constexpr unsigned sp=0xfff800;
    const Site branch{Routine::Boot,0x87ac,Flow::ConditionalTail,4};
    CHECK(field_exit.in_mode(0x2c6) && !field_exit.in_mode(0x7c13) &&
          field_exit.in_mode(0x7c14) && field_exit.in_mode(0x7e00) && !field_exit.in_mode(0x7e02));
    const Continuation mode{FrameKind::Converted,Routine::Boot,{},0x2a8,0x2c6,0x7df2,2,
                            sp,0x2ac,sp};
    CHECK(branch.allows(mode.pc,0x7df6) && !branch.leaves(0x7df6));
    CHECK(branch.allows(mode.pc,0x87ac) && branch.leaves(0x87ac));
    CHECK(mode.allows_helper_tail(mode.pc,branch) && mode.can_tail(sp,sp));
    CHECK(!mode.can_tail(sp-4,sp-4) && !mode.can_tail(sp,sp+4));
    auto after=mode;
    after.transfer(0x7df2,0x87ac,Routine::None);
    CHECK(!after.can_tail(sp,sp) && after.tail==mode.pc && after.target==mode.target &&
          after.entry==mode.entry && after.caller==mode.caller && after.kind==FrameKind::Helper);
    for(unsigned n=0;n<10;++n) {
        auto site=branch;
        auto frame=mode;
        switch(n) {
        case 0: site.target+=2;break;
        case 1: site.owner=Routine::Objects;break;
        case 2: site.size=2;break;
        case 3: site.slots=1;break;
        case 4: frame.pc+=2;break;
        case 5: frame.caller+=2;break;
        case 6: frame.entry+=8;break;
        case 7: frame.target=0x7df6;break;
        case 8: frame.target|=0x1000000;break;
        case 9: site.target=0x8bba;break;
        }
        CHECK(!frame.allows_helper_tail(frame.pc,site));
    }
    static_assert(std::size(map_tables)==25);
    unsigned slots=0,previous=0;
    for(auto table:map_tables) {
        const auto pc=table.pc;
        CHECK(pc>previous && map_object_code(pc-6) && map_object_code(pc));
        previous=pc;
        slots+=table.count;
        const auto extension=(pc==0x36de || pc==0x3b00) ? 12u : 4u;
        for(unsigned n=0;n<65536;++n) {
            const bool valid=n<table.count;
            CHECK(table.accepts(pc-6,n,34)==valid);
            CHECK(table.accepts(pc-2,n,0)==valid);
            CHECK(table.accepts(pc,n,extension)==(!(n%4) && n<4*table.count));
        }
        CHECK(!table.accepts(pc-6,0,36) && !table.accepts(pc,0,extension+2));
    }
    CHECK(slots==69);
}

void town_contracts() {
    constexpr unsigned sp=0xfffdf8;
    const Site branch{Routine::Town,party_entry,Flow::ConditionalTail,2};
    for(bool desk:{false,true}) {
        const Continuation f{FrameKind::Converted,Routine::Town,{},
                             desk?0x83ecu:0x7d8au,desk?0xaee4u:0xd7beu,0xdda6,3,
                             sp,desk?0x83f0u:0x7d8eu,sp};
        CHECK(f.allows_helper_tail(f.pc,branch) && f.can_tail(sp,sp));
        CHECK(branch.allows(f.pc,0xdda8) && !branch.leaves(0xdda8));
        CHECK(branch.allows(f.pc,party_entry) && branch.leaves(party_entry));
        CHECK(!branch.allows(f.pc,0xddb2));
        CHECK(f.at_desk(sp)==desk && !f.at_desk(sp+2));
        if(desk) {
            auto bad=f;
            bad.next_sp-=4;
            CHECK(!bad.at_desk(sp));
            bad=f;bad.owner=Routine::Room;
            CHECK(!bad.at_desk(sp));
            bad=f;bad.tail=0x2ce;
            CHECK(!bad.at_desk(sp));
        }
        auto helper=f;
        helper.transfer(f.pc,party_entry,Routine::None);
        CHECK(helper.kind==FrameKind::Helper && helper.target==f.target && helper.sp==sp &&
              helper.tail==0xdda6 && !helper.can_tail(sp,sp) && !helper.at_desk(sp));
        for(unsigned k=0;k<10;++k) {
            auto bad=f;
            auto link=branch;
            switch(k) {
            case 0: bad.caller=desk?0x7d8a:0x83ec;break;
            case 1: bad.entry=desk?0xd7be:0xaee4;break;
            case 2: bad.target=desk?0x7d8e:0x83f0;break;
            case 3: bad.target|=0x1000000;break;
            case 4: bad.pc+=2;break;
            case 5: link.target+=2;break;
            case 6: link.owner=Routine::Boot;break;
            case 7: link.size+=2;break;
            case 8: link.stack_change=4;break;
            case 9: link.slots=1;break;
            }
            CHECK(!bad.allows_helper_tail(bad.pc,link));
            if(k<4) CHECK(!bad.at_desk(sp));
        }
    }
    for(unsigned before:{0u,0x123456u,desk_stack}) {
        CHECK(valid_user_stack(0xb65e,before,desk_stack,desk_stack,0x2700,0xb660));
        CHECK(!valid_user_stack(0xb65e,before,0,desk_stack,0x2700,0xb660));
        CHECK(!valid_user_stack(0xb65e,before,desk_stack,0,0x2700,0xb660));
        CHECK(!valid_user_stack(0xb65e,before,desk_stack,desk_stack,0x2500,0xb660));
        CHECK(!valid_user_stack(0xb65e,before,desk_stack,desk_stack,0x2700,0xb662));
        CHECK(!valid_user_stack(0xb658,before,before+2,desk_stack,0x2700,0xb65e));
        CHECK(desk_state(0xb654,0x2504,0,before) && desk_state(0xb658,0x2700,0,before));
        CHECK(desk_state(0xb65e,0x2700,desk_stack,before));
        CHECK(desk_state(0xb660,0x2700,desk_stack,before)==(before==desk_stack));
    }
    const Site restart{Routine::Town,0x206,Flow::Restart,6};
    CHECK(desk_jump(0xb660,restart,0x206,sp,sp));
    CHECK(!desk_jump(0xb65e,restart,0x206,sp,sp));
    CHECK(!desk_jump(0xb660,restart,0x200,sp,sp));
    CHECK(!desk_jump(0xb660,restart,0x206,sp,sp+4));
    for(unsigned k=0;k<6;++k) {
        auto bad=restart;
        switch(k) {
        case 0: bad.target=0x200;break;
        case 1: bad.size=4;break;
        case 2: bad.slots=1;break;
        case 3: bad.stack_change=2;break;
        case 4: bad.owner=Routine::Room;break;
        case 5: bad.flow=Flow::Tail;break;
        }
        CHECK(!desk_jump(0xb660,bad,0x206,sp,sp));
    }
    CHECK(!desk_step(0xb656) && !desk_state(0xb658,0x2500,0,0));
    CHECK(!desk_state(0xb65e,0x2700,0,desk_stack));
    CHECK(!desk_state(0xb660,0x2704,desk_stack,desk_stack));
    CHECK(!desk_state(0xb660,0x2700,0,desk_stack));
    CHECK(!party_scan_step(0xddae) && !party_scan_step(0xddb2) && party_scan_step(0xddce));
    static_assert(std::size(town_tables)==24);
    unsigned total=0,prev=0;
    for(auto t:town_tables) {
        CHECK(t.pc>prev && t.read()<t.pc && t.count>0);
        prev=t.pc;
        const unsigned first=t.pc==0xe998 || (t.read()==0xaef6 && t.extension!=0x1018);
        CHECK(first==t.first());
        for(unsigned n=0;n<=65535;++n) {
            const bool raw=n>=first && n<first+t.count;
            const bool scaled=!(n%4) && n>=4*first && n<4*(first+t.count);
            CHECK(t.accepts(t.pc-6,n,0)==raw);
            CHECK(t.accepts(t.pc-4,n,t.mask)==scaled);
            CHECK(t.accepts(t.pc,n,t.extension)==scaled);
            if(raw) {
                unsigned offset=n*4;
                CHECK((offset&t.mask)==offset && !t.accepts(t.pc,offset,t.extension^1));
                CHECK(!t.accepts(t.pc-4,offset,t.mask^4));
                CHECK(town_operand(t.pc,t.reg()?65535:offset,t.reg()?offset:65535,t.extension));
                ++total;
            }
        }
    }
    CHECK(total==273);
    std::cout<<"Desk restart, both party callers and all 16-bit indices in 24 town tables checked\n";
}

void transfers() {
    constexpr unsigned sp=0xfff800;
    unsigned branches=0;
    for(auto edge:window_transfers()) {
        CHECK(window_transfer(edge.source) && !window_transfer(edge.source|0xff000000));
        CHECK(!window_transfer(edge.source+1));
        const auto slot=edge.kind==Flow::Call ? sp-4 : sp;
        CHECK(edge.allows(edge.destination,sp,slot,edge.expected_return));
        CHECK(!edge.allows(edge.destination^1,sp,slot,edge.expected_return));
        CHECK(!edge.allows(edge.destination|0x1000000,sp,slot,edge.expected_return));
        CHECK(!edge.allows(edge.destination,sp,slot,edge.expected_return|0x1000000));
        CHECK(!edge.allows(edge.destination,sp,slot,edge.expected_return^2));
        CHECK(!edge.allows(edge.destination,sp,slot-4,edge.expected_return));
        if(edge.kind!=Flow::ConditionalTail) continue;
        ++branches;
        CHECK(edge.fallthrough==edge.source+4);
        Site site{Routine::Selection,edge.destination,edge.kind,4};
        CHECK(site.allows(edge.source,edge.destination) && site.leaves(edge.destination));
        CHECK(site.allows(edge.source,edge.fallthrough) && !site.leaves(edge.fallthrough));
        CHECK(!site.allows(edge.source,edge.fallthrough+2));
        CHECK(!edge.allows(edge.fallthrough,sp,sp+4,edge.expected_return));
        Progress before;
        before.push({FrameKind::Helper,Routine::None,{},0,0x8266,edge.source,0,sp+4,0x2ac,sp});
        for(bool take:{false,true}) {
            auto p=before;
            p.original_transfer(edge,take?edge.destination:edge.fallthrough,sp,sp,edge.expected_return);
            CHECK(p.depth==1 && p.top().next_sp==sp+4*take);
            CHECK(p.top().pc==(take?edge.expected_return:edge.fallthrough));
        }
    }
    CHECK(branches==57);
    CHECK(!entrance(0x9546) && helper_joins().empty() && !helper_return(0x937a,0x9478));
    // Every mapped caller is converted. No original gateway is left.
    CHECK(entrances().empty());
    for(unsigned pc:{0xd88a,0xdfa4,0xe0a6,0xe550,0xe7c4,0xe982}) {
        CHECK(!helper_join(pc,0xd7be,0x7d8e) && !entrance(pc));
        CHECK(region(pc) && region(pc)->owner==Routine::Town && window_transfer(pc));
    }
    CHECK(!helper_return(0xd7be,0xd7fa) && !helper_return(0x8266,0x8406));
    CHECK(!entrance(0xb660) && region(0xb660)->flow==Flow::Restart);
    auto gate=*window_transfer(0x9546);
    auto join=[&](unsigned helper,unsigned resume) {
        Progress p;
        p.push({FrameKind::Helper,Routine::None,{},0,helper,gate.source,0,sp,resume,sp});
        return p;
    };
    for(unsigned resume:{0x5ba4,0x5bae,0x5c0e,0x86aa}) {
        CHECK(!helper_join(0x9546,0x937a,resume));
        CHECK(gate.allows(0x6d38,sp,sp,resume));
        CHECK(!gate.allows(0x6d38,sp,sp-4,resume));
        CHECK(!gate.allows(0x6d38,sp,sp,resume+2));
    }
    for(unsigned n=0;n<8;++n) {
        auto p=join(0x937a,0x5ba4);
        auto& f=p.top();
        auto resume=f.target;
        std::string_view why="Undeclared helper join";
        switch(n) {
        case 0: f.entry=0x8266;break;
        case 1: f.target=0x5bae;break;
        case 2: f.next_sp-=4;why="Lost helper stack";break;
        case 3: f.pc+=2;why="Unexpected helper caller";break;
        case 4: f.kind=FrameKind::Converted;why="Original call outside a helper";break;
        case 5: f.sp-=4;why="Lost helper stack";break;
        case 6: f.sp+=2;why="Lost helper stack";break;
        case 7: f.target=resume=0x86aa;break;
        }
        const auto before=p;
        try {p.original_transfer(gate,gate.destination,sp,sp,resume);}
        catch(const std::logic_error& e) {CHECK(e.what()==why && p==before);++count;continue;}
        throw std::logic_error("Accepted invalid join");
    }
    auto f=join(0x937a,0x5ba4).top();
    CHECK(!f.can_tail(sp,sp));
    f.kind=FrameKind::Converted;
    CHECK(f.can_tail(sp,sp) && !f.can_tail(sp-4,sp-4) && !f.can_tail(sp,sp+4));
    f.tail=0x2be;
    CHECK(f.helper()==0x7590 && !f.can_tail(sp,sp));
    CHECK(!helper_return(0xad3e,0xad4a));
    CHECK(!helper_return(0x71d0,0x7222) && !helper_return(0x71d0,0x7276));
    for(unsigned pc:{0x7222,0x7276}) CHECK(region(pc)->flow==Flow::Return);
    CHECK(region(0x7274)->flow==Flow::Next && !helper_return(0x71d0,0x7274));
    // The defeat screen is converted. It returns through its own site.
    CHECK(!helper_return(0x87ac,0x88b2) && region(0x88b2)->flow==Flow::Return);
    unsigned field_slots=0;
    for(auto t:field_tables) {
        auto link=region(t.pc);
        CHECK(link && link->owner==Routine::Field && link->slots==t.count);
        for(unsigned k=0;k<65536;++k) {
            CHECK(t.valid(k)==(k>=t.first && k<t.first+t.count));
            const bool valid=k%4==0 && k/4>=t.phase() && k/4<t.phase()+t.count;
            CHECK(t.scaled(k)==valid);
        }
        for(unsigned n=0;n<t.count;++n) {
            CHECK(link->slot(n)==t.pc+4+4*n);
            CHECK(!link->allows(t.pc,link->slot(n)+2));
            ++field_slots;
        }
    }
    CHECK(field_slots==68 && !region(0xa3d8)->allows(0xa3d8,0xa3e4));
    CHECK(region(0xa3dc)->target==0xa3e4 && region(0xa3e4)->target==0x110c0);
    CHECK(region(0xa3e0)->target==0xa3e8 && region(0xa3e4)->flow==Flow::Tail);
    CHECK(!helper_join(0x9546,f.helper(),0x5ba4));
    CHECK(!helper_join(0x9544,0x937a,0x5ba4));
    f.tail=0;
    f.pc=0x10efc;
    f.target=0xf5e0;
    f.transfer(0x10efc,0x11350,Routine::Text);
    CHECK(f.target==0xf5e0 && f.sp==sp && f.tail==0x10efc && f.pc==0x11350 &&
          f.owner==Routine::Text && f.kind==FrameKind::Converted);
    for(unsigned n=0;n<4;++n) {
        auto bad=f;
        if(n!=0) bad.tail=0;
        if(n==1) bad.kind=FrameKind::Helper;
        const auto saved=bad;
        try {bad.transfer(n==2?0x11352:0x11350,0x100,n==3?Routine::Text:Routine::Selection);}
        catch(const std::logic_error& e) {
            CHECK(std::string_view(e.what())=="Invalid owner change" && bad==saved);
            ++count;
            continue;
        }
        throw std::logic_error("Accepted forged owner change");
    }
    CHECK(!entrance(0xfd74) && !entrance(0x10efc));
    auto layout=window_transfer(0xfd74);
    CHECK(layout->accepts(0xfd10) && layout->accepts(0xffe4) && !layout->accepts(0xf5e0));
    CHECK(region(0x10efc)->flow==Flow::ConditionalTail);
    CHECK(region(0x10efc)->leaves(0x11350) && !region(0x10efc)->leaves(0x10f00));
    CHECK(!helper_return(0xf5ac,0xf5ec) && !helper_return(0x110c0,0x110be));
    CHECK(!helper_return(0xd128,0xd138) && !helper_return(0xd128,0xd136));
    CHECK(region(0x105fe)->target==0xd128 && region(0xd128)->owner==Routine::Town);
    CHECK(region(0xd138)->flow==Flow::Return && region(0xd136)->flow==Flow::Next);
    for(unsigned n=0;n<=65535;++n) {
        CHECK(valid_layout(n)==(n<117));
        CHECK(valid_layout_offset(n)==(n<=464 && n%4==0));
        CHECK(valid_layout_request(0,n)==(n<117));
        if(n) CHECK(valid_layout_request(n,117)==(n>=32768 || (n&256) || (n&255)<117));
    }
    auto dispatch=region(0xf5dc);
    CHECK(dispatch->slots==117 && !dispatch->allows(0xf5dc,0xf7c2));
    for(unsigned n=0;n<117;++n) {
        auto entry=0xf5ee + 4*n;
        CHECK(dispatch->slot(n)==entry && dispatch->allows(0xf5dc,entry));
        CHECK(!dispatch->allows(0xf5dc,entry+2) && !dispatch->allows(0xf5dc,entry|0x1000000));
    }
    CHECK(window_transfer(0xad1a)->allows(0x110c0,sp,sp-4,0xad1e));
    CHECK(!window_transfer(0xad1a)->allows(0x110c0,sp,sp,0xad1e));
    for(unsigned n=0;n<2;++n) {
        try {verify_execution(0x110ee,n?Routine::Text:Routine::None,false,false,n);}
        catch(const std::logic_error&) {++count;continue;}
        throw std::logic_error("Accepted text fallback");
    }
}
void states() {
    auto a=std::make_unique<FrameProof>(),b=std::make_unique<FrameProof>();
    a->count=17;
    a->boundary.clock.now=2400;
    a->after.state.clock.now=2440;
    a->boundary.sound.pins.request=true;
    a->after.cpu.push_back(5);
    *b=*a;
    auto check=[&]{ compare_frame(*a,*b,{17,2400,903},905); };
    check();
    ++b->boundary.ports.buttons;
    reject(check,"before pad ports","half tick 2400 event 903 ");
    *b=*a;
    ++b->after.state.ports.buttons;
    reject(check,"after instruction ports","half tick 2440 event 905 ");
    *b=*a;
    auto fault=[&](auto change,const char* field) {
        change(*b);
        reject(check,field);
        *b=*a;
    };
    fault([](auto& x){++x.count;},"frame number");
    fault([](auto& x){++x.at_boundary;},"sample count at boundary");
    fault([](auto& x){++x.samples;},"sample count after instruction");
    fault([](auto& x){++x.registers.pc;},"68000 registers");
    fault([](auto& x){++x.registers.prefetch;},"68000 registers");
    fault([](auto& x){++x.working.input;},"in-flight 68000 state");
    fault([](auto& x){++x.level;},"interrupt level");
    fault([](auto& x){++x.instruction;},"instruction");
    fault([](auto& x){++x.after.cpu[0];},"68000 internal state");
    fault([](auto& x){++x.writes;},"save publications");
#define FAULT(field,op) do { \
    fault([](auto& x){ x.boundary.field op; },"before pad"); \
    fault([](auto& x){ x.after.state.field op; },"after instruction"); \
} while(false)
    FAULT(clock.now,++); FAULT(clock.input,--); FAULT(clock.video,--);
    FAULT(clock.z80,++); FAULT(clock.fm,++); FAULT(clock.psg,++);
    FAULT(refresh.cart_due,++); FAULT(refresh.work_due,++);
    FAULT(vertical.visible,--); FAULT(ports.direction[2],++); FAULT(ports.data[0],++);
    FAULT(ports.buttons,++); FAULT(sound.pins.grant,=true);
    FAULT(sound.pins.reset,=false); FAULT(sound.ram[8191],++);
    FAULT(sound.fm,.reset(false)); FAULT(sound.psg.latch,++);
    FAULT(sound.mixer.phase,++); FAULT(sound.mixer.right,++);
    FAULT(video.row,++); FAULT(video.slot,++); FAULT(video.sub,++);
    FAULT(video.phase,++); FAULT(video.request,=true); FAULT(video.granted,=true);
    FAULT(video.receiving,=true); FAULT(video.claim,--); FAULT(video.pending.word,++);
    FAULT(video.fifo[2].eligible,++); FAULT(video.read_due,--);
    FAULT(video.ram[65535],++); FAULT(video.scroll[39],++); FAULT(video.palette[63],++);
    FAULT(video.reg[23],++); FAULT(video.image.back(),++); FAULT(video.sprite_cache[17],++);
    FAULT(ram[0xf636],++); FAULT(image[8191],++); FAULT(dirty,=true); FAULT(saving,=true);
    FAULT(open,++); FAULT(control,++); FAULT(high,=true); FAULT(reset_at,--); FAULT(resets,++);
#undef FAULT
    fault([](auto& x){x.boundary.sound.pins.request=false;},"before pad sound.pins.request");
    fault([](auto& x){x.after.state.sound.pins.request=true;},"after instruction sound.pins.request");
    auto z=[](auto& s) { auto v=s.cpu.checkpoint(); ++v.core.reg_r; s.cpu.restore(v); };
    fault([&](auto& x){z(x.boundary.sound);},"before pad sound.cpu");
    fault([&](auto& x){z(x.after.state.sound);},"after instruction sound.cpu");
    check();
}
void events() {
    const std::vector<Event> source{
        {Event::Dispatch,100,2380,0,0,0,0,0}, {Event::Sample,100,2399,0,4,7,0,0},
        {Event::Pad,100,2400,0,16,2,4,0}, {Event::Main,100,2401,0,24,4,2,1}};
    auto copy=source;
    auto check=[&]{ compare_events(source,copy,{17,0,901}); };
    check();
    auto fault=[&](auto change,const char* field){
        change(copy);
        reject(check,field);
        copy=source;
    };
    fault([](auto& v){v.pop_back();},"missing or extra event");
    fault([](auto& v){v.push_back(v.back());},"missing or extra event");
    fault([](auto& v){v.erase(v.begin()+1);},"kind");
    fault([](auto& v){std::swap(v[1],v[2]);},"kind");
    fault([](auto& v){++v[0].pc;},"PC");
    fault([](auto& v){++v[0].at;},"time");
    fault([](auto& v){v[1].at=2401;},"time");
    fault([](auto& v){++v[1].phase;},"phase");
    fault([](auto& v){++v[1].a;},"a");
    fault([](auto& v){++v[1].b;},"b");
    fault([](auto& v){++v[2].c;},"c");
    fault([](auto& v){++v[3].d;},"d");
    auto p=std::make_unique<Proof>();
    auto& pf=*p->frame;
    pf.boundary.sound.native=pf.after.state.sound.native=false;
    pf.count=17;
    pf.samples=pf.at_boundary=1;
    pf.boundary.clock.now=2400;
    pf.boundary.ports.buttons=2;
    pf.after.state.ports.buttons=4;
    pf.after.state.clock.now=2440;
    auto& m=pf.after.state.sound.mixer;
    m.last=2440;
    m.phase=m.last*Mixer::rate%Mixer::frequency;
    pf.after.cpu.push_back(7);
    p->fingerprint=pf.fingerprint();
    p->events=source;
    auto expected=p->row();
    p->expected=expected;
    p->check(p->row());
    p->expected[0]='9';
    reject([&]{p->check(p->row());},"history number");
    p->expected=p->fingerprint;
    p->expected[0]^=1;
    reject([&]{p->check(p->row());},"historical frame hash");
    p->fingerprint[0]^=1;
    reject([&]{p->row();},"reduced frame SHA-256");
    p->fingerprint=pf.fingerprint();
    auto validate=[&]{p->row();};
    auto change=[&](auto modify,const char* field) {
        modify(p->events);
        reject(validate,field);
        p->events=source;
    };
    change([](auto& v){v[1].at=2000;},"ordered device time");
    change([](auto& v){v.back().at=2441;},"ordered device time");
    change([](auto& v){++v[1].phase;},"sample index");
    change([](auto& v){++v[2].a;},"pad boundary");
    change([](auto& v){++v[2].b;},"pad boundary");
    change([](auto& v){++v[2].c;},"pad boundary");
    change([](auto& v){++v[2].at;},"pad boundary");
    change([](auto& v){v.insert(v.begin()+2,v[2]);},"pad boundary");
    change([](auto& v){v.erase(v.begin()+2);},"incomplete frame");
    change([](auto& v){v.erase(v.begin()+1);},"pad boundary");
    CHECK(p->row()==expected);
}
}
int main() try {
    // The last physical change in town.rec has no subsequent release.
    const psii::Replay held{{{7370,4}},{},7450};
    CHECK(held.at(7369)==0 && held.at(7370)==4 && held.at(7449)==4);
    CHECK(held.at(7450)==0 && held.at(7451)==0);
    instructions();
    continuations();
    publication();
    mode_contracts();
    town_contracts();
    transfers();
    states();
    events();
    std::cout<<count<<" deliberate changes rejected\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
