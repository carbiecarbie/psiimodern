// SPDX-License-Identifier: GPL-3.0-or-later
// The player takes whole turns of the game's wait for the next picture
// together. A machine without the sound worker has no such shortcut, so
// run both on the same recording and compare them wherever the player stops.
#include "app/replay.h"
#include "check.h"
#include "console/machine.h"
#include <charconv>
#include <iostream>
#include <memory>
#include <numeric>
#include <string_view>
using namespace psii;

namespace {
struct Lane final : Output {
    const Replay& replay;
    unsigned frames{};
    std::vector<Stereo> samples;
    explicit Lane(const Replay& r):replay(r) {}
    std::uint8_t frame(const Machine&,unsigned index) override {
        CHECK(index==frames);
        return replay.at(++frames);
    }
    Options settings(Options) override {return replay.options_at(frames);}
    void sample(Stereo v) override {samples.push_back(v);}
};
Time steps(const Machine& m) {
    const auto& s=m.executions().steps;
    return std::accumulate(s.begin(),s.end(),Time{});
}
void compare(const Cartridge& rom,const Replay& replay,unsigned limit,unsigned reset_every) {
    Lane quick{replay},plain{replay};
    auto a=std::make_unique<Machine>(rom,blank_save(),quick);
    auto b=std::make_unique<Machine>(rom,blank_save(),plain);
    a->pipeline(nullptr,WorkerConfig{});
    for(auto* m:{a.get(),b.get()}) {
        m->options(replay.options_at(0));
        m->buttons(replay.at(0));
    }
    auto x=std::make_unique<Snapshot>(),y=std::make_unique<Snapshot>();
    Time stops{},waits{};
    unsigned pressed{};
    while(quick.frames<limit) {
        const auto frame=quick.frames;
        a->step();
        ++stops;
        while(b->time()<a->time()) b->step();
        CHECK(a->time()==b->time() && a->instruction()==b->instruction() &&
              a->main().boundary()==b->main().boundary() && a->executions()==b->executions());
        const bool waiting=a->main().getPC()==0x6b90;
        waits+=waiting;
        // A button press can land on any turn of the wait.
        if(reset_every && waiting && quick.frames/reset_every>pressed && waits%7==pressed%7) {
            ++pressed;
            a->reset();
            b->reset();
        }
        if(quick.frames==frame) continue;
        CHECK(plain.frames==quick.frames);
        a->checkpoint(*x);
        b->checkpoint(*y);
        CHECK(x->state==y->state && x->cpu==y->cpu && x->progress==y->progress);
        CHECK(quick.samples==plain.samples);
        quick.samples.clear();
        plain.samples.clear();
    }
    CHECK(a->state().resets==pressed && bool(pressed)==bool(reset_every));
    const auto total=steps(*a);
    CHECK(waits && stops*2<total && steps(*b)==total);
    std::cout<<limit<<" frames, "<<pressed<<" resets, "<<total<<" instructions with "<<stops<<" stops\n";
}
}

int main(int argc,char** argv) try {
    CHECK(argc==5);
    const auto number=[](std::string_view text) {
        unsigned n{};
        const auto r=std::from_chars(text.data(),text.data()+text.size(),n);
        CHECK(r.ec==std::errc{} && r.ptr==text.data()+text.size());
        return n;
    };
    const auto rom=Cartridge::load(argv[1]);
    const auto replay=Replay::load(argv[2],blank_save(),rom.id());
    compare(rom,replay,number(argv[3]),number(argv[4]));
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
