// SPDX-License-Identifier: GPL-3.0-or-later
#include "original.h"
#include "check.h"
#include <iostream>
#include <memory>
#include <vector>

using namespace psii;
namespace {
constexpr unsigned entry=0xff8000,seed_address=0xfff636;
struct Controls : Output,Observer {
    Machine m;
    const Cartridge& cart;
    unsigned frames{},saves{},discards{};
    void save(const Image&) override {++saves;}
    void discard() override {++discards;}
    Time vector_read{never};
    bool trace{};
    bool reached(unsigned pc) const {return std::find(places.begin(),places.end(),pc)!=places.end();}
    std::vector<Time> edges,assertions,taken,acks;
    std::vector<unsigned> places;
    struct Write {
        Time t;
        unsigned pc,addr,width,data;
        bool operator==(const Write&) const = default;
    };
    std::vector<Write> stores;
    struct Record {
        Working registers;
        Time tick;
        unsigned pc;
        bool irq;
        // Compare the public observations with the independently executed
        // instruction, in addition to the working register image.
        Time cycles;
        unsigned pc0,previous,sp,ccr,ipl,fc,edb;
        bool operator==(const Record&) const = default;
    };
    std::vector<Record> steps;
    std::vector<Write> transfers;
    void completed(const Machine& m,unsigned pc,Routine owner,bool irq) override {
        // Observe the converted boundary before a checkpoint can flush it.
        if(!trace) return;
        const auto& cpu=m.main();
        if(owner!=Routine::None) {
            const auto w=cpu.boundary();
            CHECK(Time(cpu.getClock())*m68k_cycle==m.time());
            CHECK(cpu.getPC0()==w.pc && cpu.getPrevPC0()==pc);
            CHECK(cpu.getSP()==w.ssp && cpu.getCCR()==(w.sr&31));
            CHECK(cpu.getIPL()==w.pins && cpu.getFC()==w.fc && cpu.getEDB()==w.data);
        }
        steps.push_back({cpu.boundary(),m.time(),pc,irq,Time(cpu.getClock()),
                         cpu.getPC0(),cpu.getPrevPC0(),cpu.getSP(),cpu.getCCR(),
                         cpu.getIPL(),cpu.getFC(),cpu.getEDB()});
    }
    explicit Controls(const Cartridge& c):m(c,blank_save(),*this,this),cart(c){}
    std::uint8_t frame(const Machine&,unsigned) override {++frames;return 0;}
    void dispatch(const Machine&,unsigned pc) override {
        if(trace) places.push_back(pc);
    }
    void interrupt(const Machine& c,unsigned level,bool ack) override {
        CHECK(level==6);
        if(trace) (ack?acks:taken).push_back(c.time());
    }
    void video(const Machine& c,VideoEvent e) override {
        if(!trace) return;
        if(e.kind==VideoEvent::Interrupt) assertions.push_back(c.time());
        if(e.kind==VideoEvent::Boundary) edges.push_back(c.time());
    }
    void access(const Machine& c,const MainCycle& op) override {
        if(!op.write && op.address==0 && c.state().resets && vector_read==never) {
            CHECK(op.width==2 && c.state().sound.pins.reset);
            vector_read=c.time();
        }
        if(trace) transfers.push_back({c.time(),c.instruction(),op.address,
             op.width|(unsigned(op.function)<<8)|(unsigned(op.write)<<16),op.value});
        if(trace && op.write)
            stores.push_back({c.time(),c.instruction(),op.address,op.width,op.value});
    }
    void clear() {
        vector_read=never;
        frames=0;edges.clear();assertions.clear();taken.clear();acks.clear();
        steps.clear();transfers.clear();places.clear();stores.clear();
        trace=true;
    }
    void inject(Snapshot& snap,unsigned pc,unsigned sr=0x2000,unsigned caller=0) {
        auto cpu=std::make_unique<MainCpu>(m);
        MainRegisters r;
        r.d[0]=0x4982;r.d[1]=0x21793;
        r.a[1]=0xff8900;
        r.ssp=0xfffa00;r.sr=sr;r.pc=pc;
        auto fetch=[&](unsigned a) {return a>=0xe00000?snap.state.word(a):cart.word(a);};
        r.opcode=fetch(pc);r.prefetch=fetch(pc+2);
        cpu->initialize(r);
        cpu->setClock(snap.state.clock.now/m68k_cycle);
        Original::replace_main(snap,*cpu);
        m.restore(snap);
        if(caller) Original::directed_child(m,caller);
        else Original::directed_entry(m);
        clear();
    }
};
void reset_timing(const Controls& c,Time assertion) {
    // The board pulse is 128 VCLKs. Moira then spends 16 clocks in
    // reset startup and two more before the first vector data strobe.
    CHECK(c.vector_read==assertion+(128+18)*m68k_cycle);
    CHECK(c.m.state().resets==1 && c.m.state().reset_at==never);
    CHECK(c.m.time()==Time(c.m.main().getClock())*m68k_cycle);
}
void put(ConsoleState& s,unsigned addr,unsigned value) {
    s.ram[addr&65535]=value>>8;s.ram[(addr+1)&65535]=value;
}
void power(const Cartridge& rom) {
    auto c=std::make_unique<Controls>(rom);
    auto& m=c->m;
    auto regs=m.main().registers();
    CHECK(regs.pc==0x206 && regs.sr==0x2704 && regs.ssp==0xfffe00 && !regs.usp);
    CHECK(m.time()==0 && m.state().video.slot==133 && m.state().video.row==192);
    CHECK(m.state().sound.pins.reset && !m.state().sound.pins.request && !m.state().sound.pins.grant);
    m.reset();
    const auto reset=m.state().reset_at;
    CHECK(reset==65536*m68k_cycle);
    while(!m.state().resets) m.step();
    CHECK(m.main().getPC()==0x206 && m.main().getISP()==0xfffe00);
    reset_timing(*c,reset);
    CHECK(m.state().sound.pins.reset && m.state().video.phase>0);
}
void reset_cases(Controls& c,const Snapshot& start) {
    auto snap=std::make_unique<Snapshot>();
    for(unsigned mask=0;mask<4;mask++) {
        *snap=start;
        auto& s=snap->state;
        if(mask&1) s.ports.direction[2]&=~64;
        if(mask&2) s.ram[0xfffc]^=255;
        c.m.restore(*snap);c.clear();
        c.m.reset();
        const auto deadline=c.m.state().reset_at;
        const auto phase=c.m.state().video.phase;
        while(!c.m.state().resets) c.m.step();
        reset_timing(c,deadline);
        CHECK(c.m.state().video.phase>phase);
        CHECK(c.m.main().getPC()==0x206 && c.m.main().getSR()==0x2700 && c.m.state().sound.pins.reset);
        CHECK(c.m.state().longword(0xfffffc)==s.longword(0xfffffc));
        CHECK(c.m.state().ports.direction[2]==s.ports.direction[2]);
        CHECK(c.m.state().image==s.image);
        c.clear();
        for(int i=0;i<32;i++) c.m.step();
        CHECK(c.reached(0x21c) && c.reached(0x226)==!(mask&1));
        CHECK(c.reached(0x232)==bool(mask) && c.reached(0x27a)==!mask);
    }
    *snap=start;
    put(snap->state,entry,0x4afc);
    c.inject(*snap,entry);
    c.m.step();
    const auto sp=c.m.main().getISP();
    CHECK(c.m.main().getPC()==0x200 && sp==0xfff9fa);
    CHECK(c.m.state().word(sp)==0x2000 && c.m.state().longword(sp+2)==entry);
    for(int i=0;i<12;i++) c.m.step();
    CHECK(c.reached(0x206) && !c.reached(entry+2) && !c.m.state().resets);
    *snap=start;
    // Start at the same warm restart, with the desk and room return
    // slots now owned by their real callers. Keep both words in RAM.
    put(snap->state,0xfa00,0);put(snap->state,0xfa02,0x83f0);
    put(snap->state,0xfa04,0);put(snap->state,0xfa06,0x2ac);
    c.inject(*snap,0xb654,0x2000,0x83ec);
    CHECK(c.m.continuation().depth==2 && c.m.continuation().stack[1].entry==0xaee4);
    for(int i=0;i<4;i++) c.m.step();
    CHECK(c.m.main().getPC()==0x206 && c.m.main().getISP()==0xfffa00);
    CHECK(c.m.main().getUSP()==desk_stack && c.m.continuation().depth==1);
    CHECK(c.m.state().longword(0xfa00)==0x83f0 && c.m.state().longword(0xfa04)==0x2ac);
    for(auto owner:{Routine::Room,Routine::Town})
        CHECK(c.m.executions().cancelled[unsigned(owner)]==1);
    for(int i=4;i<32;i++) c.m.step();
    CHECK(c.reached(0x206) && c.reached(0x27a) && !c.reached(0x200) && !c.m.state().resets);
}

struct Result {
    MainRegisters end{},suspended{},returned{};
    unsigned stacked_pc{},stacked_sr{},seed{},inner{};
    Time sampled{},accepted{},ack{},finish{};
    std::vector<Controls::Write> words;
    bool operator==(const Result&) const = default;
};

Result draw(Controls& c,const Snapshot& start,unsigned seed,unsigned padding,bool interrupt) {
    auto snap=std::make_unique<Snapshot>(start);
    auto& s=snap->state;
    auto& v=s.video;
    s.vertical.clear();v.irq=false;
    v.crossed_top=true;
    v.row=v.line=223;
    v.slot=padding==4?124:164;v.sub=0;
    if(interrupt) v.reg[1]|=32;
    else v.reg[1]&=~32;
    s.ram[0xf62a]=0;
    put(s,seed_address,seed>>16);
    put(s,seed_address+2,seed);
    // Synthetic foreground in work RAM, calling the unmodified routine.
    const unsigned jsr=entry+2*padding,after=jsr+6,done=after+96;
    for(unsigned a=entry;a<=done+4;a+=2) put(s,a,0x4e71);
    put(s,jsr,0x4eb9);put(s,jsr+2,0);put(s,jsr+4,0x6b98);
    c.inject(*snap,entry);
    Original::draw_caller(c.m,jsr);
    Result r;
    bool entered=false,resumed=false;
    bool saved=false;
    for(unsigned i=0;i<25000 && c.m.main().getPC()!=done;i++) {
        auto& cpu=c.m.main();
        const unsigned pc=cpu.getPC();
        const bool accepting=cpu.sampled_level()==6 && (cpu.getSR()&0x700)<0x600;
        if(accepting && !entered) {
            r.sampled=c.m.time();
            r.suspended=cpu.registers();
        }
        if(pc==0x5a90) {
            CHECK(!entered && !c.taken.empty() && !c.acks.empty());
            entered=true;
            auto sp=cpu.getISP();
            r.stacked_sr=c.m.state().word(sp);
            r.stacked_pc=c.m.state().longword(sp+2);
            CHECK(sp+6==r.suspended.ssp);
            if(c.m.continuation().depth && padding==16) {
                auto damaged=std::make_unique<Snapshot>();
                c.m.checkpoint(*damaged);
                damaged->progress.depth=0;
                auto probe=std::make_unique<Controls>(c.cart);
                probe->m.restore(*damaged);
                Original::awaiting_publication(probe->m,Image{});
                bool rejected=false;
                try {probe->m.step();}
                catch(const std::runtime_error& e) {
                    rejected=std::string_view(e.what()).find("Truncated continuation")!=std::string_view::npos;
                }
                CHECK(rejected && probe->m.failed() && probe->discards==1 && !probe->saves);
            }
            CHECK(r.stacked_pc==r.suspended.pc && r.stacked_sr==r.suspended.sr);
        }
        if(pc==0x5b0c) r.inner=c.m.state().longword(seed_address);
        if(entered && pc==r.stacked_pc && !resumed && cpu.getISP()==r.suspended.ssp) {
            resumed=true;
            r.returned=cpu.registers();
            CHECK(r.returned==r.suspended);
        }
        if(!saved && pc==0x6bb8) {
            c.m.checkpoint(*snap);
            c.m.restore(*snap);
            saved=true;
        }
        c.m.step();
    }
    CHECK(saved);
    r.end=c.m.main().registers();
    r.finish=c.m.time();
    r.seed=c.m.state().longword(seed_address);
    CHECK(r.end.pc==done && r.end.ssp==0xfffa00);
    CHECK(c.edges.size()==1 && c.assertions.size()==1 && c.edges[0]<c.assertions[0]);
    CHECK(r.finish==Time(c.m.main().getClock())*m68k_cycle);
    if(interrupt) {
        CHECK(resumed && c.reached(0x5b0c) && c.reached(0x5b10));
        CHECK(c.taken.size()==1 && c.acks.size()==1);
        r.accepted=c.taken[0];r.ack=c.acks[0];
        CHECK(r.sampled>=c.assertions[0]+4*m68k_cycle && r.accepted>=r.sampled && r.ack>=r.accepted);
    } else CHECK(c.taken.empty() && !entered);
    for(auto w:c.stores) if(w.pc==0x6bb8) r.words.push_back(w);
    CHECK(r.words.size()==(interrupt?4:2));
    for(unsigned i=0;i<r.words.size();i++) {
        CHECK(r.words[i].addr==seed_address+2*(i%2) && r.words[i].width==2);
        if(i) CHECK(r.words[i].t>r.words[i-1].t);
    }
    return r;
}
void forced(Controls& c,const Snapshot& start) {
    auto reference=std::make_unique<Controls>(c.cart);
    Original::main_only(reference->m);
    for(unsigned seed:{0u,0x16317895u}) {
        for(unsigned n:{40u,24u,16u,4u}) {
            auto plain=draw(c,start,seed,n,false);
            auto second=draw(c,start,plain.seed,n,false);
            auto test=draw(c,start,seed,n,true);
            CHECK(test==draw(c,start,seed,n,true));
            CHECK(test==draw(*reference,start,seed,n,true));
            CHECK(c.steps==reference->steps && c.transfers==reference->transfers);
            CHECK(c.m.state()==reference->m.state());
            CHECK(reference->m.executions()==Counts{} && !c.m.continuation().depth);
            const auto& counts=c.m.executions();
            CHECK(counts.entries[unsigned(Routine::Draw)]);
            for(auto owner:original_conversions) {
                const unsigned k=unsigned(owner);
                CHECK(counts.entries[k]==counts.exits[k] && !counts.abandoned[k]);
            }
            CHECK(c.m.executions().transfers.contains(0x5a90));
            const bool before=n==40,after=n==4;
            unsigned jsr=entry+2*n;
            if(before) CHECK(test.stacked_pc>=entry && test.stacked_pc<=jsr);
            else if(after) CHECK(test.stacked_pc>=jsr+6 && test.stacked_pc<test.end.pc);
            else CHECK(test.stacked_pc>=0x6b9c && test.stacked_pc<=0x6bb8);
            CHECK(test.inner==(after?plain.seed:seed));
            CHECK(test.seed==(before||after?second.seed:plain.seed));
            CHECK(test.end==(before?second.end:plain.end));
            const auto& w=test.words;
            CHECK(((w[0].data<<16)|w[1].data)==plain.seed);
            CHECK(((w[2].data<<16)|w[3].data)==test.seed);
            CHECK(after?(w[1].t<test.accepted):(w[0].t>test.ack));
            CHECK(c.edges.front()<test.accepted);
        }
    }
    std::cout<<"Eight frame crossings with two seed controls, ordered split stores and exact replay\n";
}
}
int main(int argc,char** argv) try {
    CHECK(argc==2);
    auto cart=Cartridge::load(argv[1]);
    power(cart);
    auto c=std::make_unique<Controls>(cart);
    while(c->frames<150) c->m.step();
    auto start=std::make_unique<Snapshot>();
    c->m.checkpoint(*start);
    reset_cases(*c,*start);
    forced(*c,*start);
    // Assert reset during the seed store, once between the two strobes.
    for(unsigned cycle:{7u,11u}) {
        auto snap=std::make_unique<Snapshot>(*start);
        put(snap->state,0xfa00,0xff);
        put(snap->state,0xfa02,0x8000);
        c->inject(*snap,0x6b98,0x2700);
        while(c->m.main().getPC()!=0x6bb8) c->m.step();
        c->m.checkpoint(*snap);
        CHECK(snap->progress.depth==1);
        snap->progress.selected={3,2,4};
        snap->progress.victory=Options{1,4,2};
        snap->state.refresh.work_due=snap->state.clock.now/m68k_cycle+100;
        snap->state.reset_at=snap->state.clock.now+cycle*m68k_cycle;
        c->m.restore(*snap);
        c->clear();
        c->m.step();
        CHECK(!c->m.continuation().depth && c->m.main().getPC()==0x206);
        CHECK(!c->m.continuation().victory && c->m.continuation().selected==snap->progress.selected);
        CHECK(c->stores.size()==(cycle==7?1:2));
    }
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
