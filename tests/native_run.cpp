// SPDX-License-Identifier: GPL-3.0-or-later
// Compile once with the player libraries and separately with both cores.
// No fixture imports a CPU checkpoint from the other configuration.
#include "console/machine.h"
#include "check.h"
#ifdef PSII_REFERENCE_BOARD
#include "original.h"
#endif
#include <iostream>
#include <numeric>
#include <utility>
using namespace psii;

namespace {
struct Capture final : Output,Observer,BoardObserver {
    unsigned frames{},interrupts{},acknowledged{},writes{},discards{};
    bool invalid_options{};
    Options settings(Options current) override {
        if(invalid_options) current.encounters=Options::quarter+1;
        return current;
    }
    Time steps{},cycles{},samples{};
    Sha256 main,pcm,board;
    template<class ...T> static void add(Sha256& h,const T&... args) {
        (h.update(&args,sizeof(args)),...);
    }
    static void registers(Sha256& h,const Working& w) {
        add(h,w.d,w.a,w.usp,w.ssp,w.pc,w.sr,w.opcode,w.prefetch,
            w.data,w.input,w.output,w.pins,w.sampled,w.fc,w.check);
    }
    void access(const Machine& m,const MainCycle& op) override {
        add(main,m.time(),op.address,op.value,op.function,op.width,op.write);
        ++cycles;
    }
    void interrupt(const Machine& m,unsigned n,bool ack) override {
        CHECK(n==6);
        if(ack) ++acknowledged;
        else ++interrupts;
        add(main,m.time(),n,ack);
    }
    void completed(const Machine& m,unsigned pc,Routine owner,bool irq) override {
#ifdef PSII_REFERENCE_BOARD
        CHECK(owner==Routine::None);
#else
        CHECK(region(pc) && owner==(irq?Routine::None:region(pc)->owner));
#endif
        add(main,m.time(),pc,irq);
        registers(main,m.main().boundary());
        if(!irq) ++steps;
    }
    void sample(Stereo s) override {
        static_assert(sizeof(Stereo)==4);
        add(pcm,s);
        ++samples;
    }
    void sound_at(Time at,const SoundAccess& op) override {
        add(board,at,op.address,op.value,op.write);
    }
    void grant_at(Time at,bool granted) override {add(board,at,granted);}
    void sound(const Machine& m,const SoundAccess& op) override {sound_at(m.time(),op);}
    void grant(const Machine& m,bool granted) override {grant_at(m.time(),granted);}
    void save(const Image& image) override {add(main,image);++writes;}
    void discard() override {++discards;}
    std::uint8_t frame(const Machine& m,unsigned index) override {
        CHECK(index==frames);
        ++frames;
        const auto& s=m.state();
        add(main,index,m.time(),s.ram,s.sound.ram,s.video.image,s.image,s.resets);
        registers(main,m.main().boundary());
        return 0;
    }
    void report(const Machine& m) {
        std::cout<<frames<<" "<<steps<<" "<<cycles<<" "<<interrupts<<" "<<acknowledged
                 <<" "<<samples<<" "<<writes<<" "<<m.time()<<" "<<main.finish()<<" "
                 <<pcm.finish()<<" "<<board.finish()<<std::endl;
        main=Sha256{};pcm=Sha256{};board=Sha256{};
    }
};
}

int main(int argc,char** argv) try {
    CHECK(argc==3);
    const std::string_view mode=argv[2];
    const bool worker=mode!="reset";
    const bool reset=mode!="worker";
    auto cart=Cartridge::load(argv[1]);
    Capture capture;
    auto machine=std::make_unique<Machine>(cart,blank_save(),capture,&capture);
    auto& m=*machine;
#ifdef PSII_REFERENCE_BOARD
    Original::select(m);
#endif
    if(worker) m.pipeline(&capture);
    auto saved=std::make_unique<Snapshot>();
    for(unsigned i=1;i<=180;++i) {
        while(capture.frames<i) {
            m.step();
            CHECK(m.time()<(i+2)*steady_frame);
        }
        m.checkpoint(*saved);
        if(i==90) m.restore(*saved);
        if(reset && i==115) m.reset();
        capture.report(m);
    }
    CHECK(capture.steps && capture.samples && capture.interrupts && capture.acknowledged &&
          !capture.discards && saved->state.resets==unsigned(reset));
#ifndef PSII_REFERENCE_BOARD
    const auto& totals=m.executions().steps;
    CHECK(std::accumulate(totals.begin(),totals.end(),Time{})==capture.steps);
    // A rejected restore must leave the running worker and the old clock intact.
    const auto at=m.time();
    saved->state.clock.now+=m68k_cycle;
    try {
        m.restore(*saved);
        throw std::runtime_error("Accepted mismatched board clocks");
    } catch(const std::invalid_argument& e) {
        CHECK(std::string_view(e.what())=="Invalid native checkpoint");
        CHECK(!m.failed() && m.time()==at && m.main().boundary()==saved->cpu.state);
    }
    saved->state.clock.now=at;
    // The limits of the drawn sprites are worked out again, never believed.
    auto& video=saved->state.video;
    const auto first=std::exchange(video.sprite_min,std::uint16_t{}),last=std::exchange(video.sprite_max,std::uint16_t(Video::width+1));
    m.restore(*saved);
    CHECK(m.state().video.sprite_min==first && m.state().video.sprite_max==last);
    video.sprite_min=first;
    video.sprite_max=last;
    CHECK(m.state().video==video);
    m.step();
    CHECK(m.time()>at);

    // The same valid image must be published once on success and discarded
    // on a failure after the next latch but before the step can commit.
    saved->state.image={};
    saved->state.dirty=true;
    CHECK(consistent(saved->state.image) && !saved->state.saving);
    for(bool reject:{false,true}) {
        Capture out;
        out.frames=capture.frames;
        out.invalid_options=reject;
        auto lane=std::make_unique<Machine>(cart,blank_save(),out,&out);
        if(worker) lane->pipeline(&out);
        lane->restore(*saved);
        try {
            while(out.frames==capture.frames && lane->time()<at+2*steady_frame) lane->step();
        } catch(const std::runtime_error& e) {
            CHECK(reject && std::string_view(e.what()).starts_with("Invalid option change"));
        }
        CHECK(out.frames==capture.frames+1 && out.writes==unsigned(!reject));
        CHECK(out.discards==unsigned(reject) && lane->failed()==reject);
    }

    // Distinguish a missing destination from a generic stale checkpoint.
    saved->cpu.state.pc=0xff8200;
    auto before=capture.steps;
    try {
        m.restore(*saved);
        m.step();
        throw std::runtime_error("Accepted a changed player checkpoint");
    } catch(const std::runtime_error& e) {
        CHECK(std::string_view(e.what()).starts_with("Unregistered player instruction"));
        CHECK(m.failed() && capture.discards==1 && capture.steps==before && !capture.writes);
    }
#endif
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
