// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../original.h"
#include "compare.h"
#include <iostream>

namespace verification {
// Independently replay the opening of the exchange input. No disk writer
// or observation from this pass supplies state to the three replay lanes.
struct CheckpointOutput final : Output, Observer {
    const Replay& pad;
    unsigned frames{},saved{},discarded{},retired{};
    explicit CheckpointOutput(const Replay& input):pad(input){}
    std::uint8_t frame(const Machine&,unsigned n) override {
        frames=n+1;
        return pad.at(n+1);
    }
    void save(const Image&) override {++saved;}
    void discard() override {++discarded;}
    void completed(const Machine&,unsigned,Routine,bool) override {++retired;}
};

inline void check_balance(const Machine& m,Position pos) {
    const auto& counts=m.executions();
    auto outstanding=counts.entries;
    const auto& progress=m.continuation();
    for(unsigned i=0;i<progress.depth;++i)
        if(progress.stack[i].owner!=Routine::None) --outstanding[unsigned(progress.stack[i].owner)];
    for(unsigned i=0;i<owner_count;++i)
        if(outstanding[i]!=counts.exits[i]+counts.abandoned[i]+counts.cancelled[i])
            pos.fail("call balance");
}

// On the recorded exchange, schedule an interrupt on either side of
// the request read. The interrupted processor has already claimed it.
inline void paused_layout(const Cartridge& cart,const Replay& pad,const Snapshot& start,unsigned resume) {
    auto snap=std::make_unique<Snapshot>(start);
    snap->state.video.irq=true;
    snap->state.vertical.visible=start.state.clock.now+1;
    CheckpointOutput out(pad);
    auto base=std::make_unique<Machine>(cart,start.state.image,out);
    base->restore(*snap);
    base->step();
    CHECK(base->main().getPC()==resume);
    base->step();
    CHECK(base->main().getPC()==vertical_entry);
    base->step();
    CHECK(base->main().getPC()==0x5a94);
    base->checkpoint(*snap);
    const unsigned reg=(base->main().getISP()+3)&65535;
    const unsigned source=resume==0xf5bc?0xde11:reg;
    CHECK(reg==0xfdb9 && snap->state.byte(source)==33);
    for(bool beam:{false,true}) for(unsigned key:{33,116,117,255}) {
        auto copy=std::make_unique<Snapshot>(*snap);
        if(key==255) copy->state.ram[source==reg?0xde11:reg]=255; // stale copy
        else copy->state.ram[source]=key;
        if(beam) {
            copy->state.dirty=true;
            auto& v=copy->state.video;
            v.row=v.line=223;v.slot=164;v.sub=0;v.crossed_top=true;v.vblank=false;
            CHECK(v.wide() && consistent(copy->state.image));
        }
        CheckpointOutput witness(pad);
        auto probe=std::make_unique<Machine>(cart,copy->state.image,witness,&witness);
        probe->restore(*copy);
        if(!beam) Original::awaiting_publication(*probe,copy->state.image);
        try {probe->step();}
        catch(const std::runtime_error& e) {
            if(key!=117 || !std::string_view(e.what()).starts_with("Invalid claimed layout")) throw;
            CHECK(!witness.retired && !witness.saved && witness.discarded==1);
            CHECK(probe->time()==base->time() && probe->executions()==base->executions());
            continue;
        }
        CHECK(key!=117 && witness.retired==1 && witness.saved==1 && !witness.discarded);
        unsigned limit=50000;
        while(probe->main().getPC()!=0xf5c8 && --limit) probe->step();
        CHECK(limit && probe->state().word(0xde54)==(key==255?33:key));
    }
}

inline void rewind_exchange(const Cartridge& cart,const Image& image,const Replay& pad) {
    CheckpointOutput output(pad);
    auto m=std::make_unique<Machine>(cart,image,output);
    m->pipeline(nullptr,WorkerConfig{.synchronous=true});
    m->buttons(pad.at(0));
    auto snap=std::make_unique<Snapshot>();
    bool call=false,tail=false,local=false,irq=false,interaction=false,layout=false,claim=false;
    while(output.frames<2100 && !(call && tail && local && irq && interaction && layout)) {
        const auto pc=m->main().getPC();
        const bool interrupt=m->main().sampled_level()>(m->main().getSR()>>8&7);
        if(!interrupt && !claim && pc==0xf5ba) {
            CHECK(output.frames==1352);
            m->checkpoint(*snap);
            paused_layout(cart,pad,*snap,0xf5bc);
            claim=true;
        }
        const bool handoff=pc==0x2ae;
        if(interrupt ? irq : ((pc!=0xf5dc || call) && (!handoff || tail) &&
            (pc!=0x2c6 || local) && (pc!=0xd7fa || interaction) && (pc!=0xf5bc || layout))) {
            m->step();
            continue;
        }
        m->checkpoint(*snap);
        const auto before=m->executions();
        const auto sp=m->main().getISP();
        auto balanced=[&] {check_balance(*m,{output.frames+1,m->time(),0,pc});};
        balanced();
        auto publish=[&](bool damage,bool force_boundary) {
            auto copy=std::make_unique<Snapshot>(*snap);
            if(damage) {
                if(pc==0xd7fa) copy->state.ram[(sp+3)&65535]=0x92;
                else copy->state.ram[0xde11]=117;
            }
            if(force_boundary) {
                copy->state.dirty=true;
                auto& v=copy->state.video;
                v.row=v.line=223;v.slot=164;v.sub=0;v.crossed_top=true;v.vblank=false;
                CHECK(v.wide() && consistent(copy->state.image));
            }
            CheckpointOutput witness(pad);
            auto probe=std::make_unique<Machine>(cart,image,witness,&witness);
            probe->restore(*copy);
            if(!force_boundary) Original::awaiting_publication(*probe,image);
            try {probe->step();}
            catch(const std::runtime_error& e) {
                if(!damage || !std::string_view(e.what()).starts_with(
                    pc==0xd7fa?"Changed stacked return":"Invalid claimed layout")) throw;
                CHECK(!witness.saved && witness.discarded==1 && !witness.retired);
                CHECK(probe->time()==copy->state.clock.now && probe->executions()==before);
                return;
            }
            CHECK(!damage && witness.saved==1 && !witness.discarded && witness.retired==1);
            if(pc==0xd7fa) {
                CHECK(probe->main().getPC()==0x7d8e);
                probe->step();
                CHECK(probe->main().getPC()==0xf5ac);
            } else CHECK(probe->main().getPC()==0xf5c0);
        };
        if(!interrupt && pc==0xd7fa && snap->state.longword(sp)!=0x7d8e) {
            m->step();
            continue;
        }
        if(!interrupt && (pc==0xd7fa || pc==0xf5bc)) {
            if(pc==0xd7fa) {
                CHECK(sp==0xfffdf8 && snap->progress.top().owner==Routine::Town &&
                      snap->progress.top().entry==0xd7be && !snap->progress.top().tail &&
                      snap->progress.top().caller==0x7d8a && snap->progress.depth==3);
                interaction=true;
            } else {
                CHECK(claim && snap->state.word(0xde10)==0x121);
                paused_layout(cart,pad,*snap,0xf5c0);
                std::cout<<"Boundary 1352 interrupted before and after request read, both save paths matched\n";
                layout=true;
            }
            for(bool boundary:{false,true}) for(bool damage:{false,true}) publish(damage,boundary);
        }
        if(!interrupt && pc==0xf5dc) {
            auto reset=std::make_unique<Snapshot>(*snap);
            reset->state.reset_at=m->time()+m68k_cycle;
            m->restore(*reset);
            m->step();
            balanced();
            const auto cancelled=m->executions();
            CHECK(cancelled.cancelled!=before.cancelled);
            m->restore(*reset);
            CHECK(m->executions()==before);
            balanced();
            m->step();
            CHECK(m->executions()==cancelled);
            balanced();
            m->restore(*snap);
            call=true;
        }
        if(interrupt) irq=true;
        else if(handoff) tail=true;
        else if(pc==0x2c6) local=true;
        m->step();
        if(!interrupt && handoff) CHECK(m->continuation().depth==2 && m->continuation().stack[1].tail==pc);
        if(!interrupt && pc==0x2c6)
            CHECK(m->main().getPC()==0x7c14 && m->continuation().depth==2 && !m->continuation().stack[1].tail);
        balanced();
        const auto after=m->executions();
        const auto state=m->main().boundary();
        const auto position=m->continuation();
        m->restore(*snap);
        CHECK(before==m->executions() && snap->progress==m->continuation());
        balanced();
        m->step();
        CHECK(after==m->executions() && position==m->continuation() && state==m->main().boundary());
        balanced();
    }
    CHECK(call && tail && local && irq && interaction && layout);
    std::cout<<"Balanced call, tail, local jump, interrupt and reset rewinds. Interaction return and claimed layout "
                "checked with both pending and frame-triggered saves\n";
}
} // namespace verification
