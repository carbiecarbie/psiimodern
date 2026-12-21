// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/timebase.h"
#include "check.h"
#include <iostream>
#include <vector>

using namespace psii;
namespace {
// These clocks have different periods. Verify every emitted edge from a
// separate arithmetic calculation and check the order of coincident events.
struct Probe {
    Timeline t;
    std::array<Time,5> count{}, start{};
    Time last{};
    unsigned kind{};
    std::vector<std::pair<Time,unsigned>> boundaries;

    explicit Probe(Time shift) {
        t.video=t.input=steady_frame;
        t.fm+=shift;
        t.psg+=shift;
        t.z80+=shift;
        start={t.video,t.input,t.fm,t.psg,t.z80};
    }
    void event(unsigned which, Time at) {
        constexpr Time periods[]={steady_frame,steady_frame,fm_step,psg_step,z80_edge};
        CHECK(at==start[which]+count[which]*periods[which]);
        CHECK(at>last || (last==at && kind<which));
        ++count[which];
        last=at;
        kind=which;
        if (at%steady_frame==0) boundaries.emplace_back(at,which);
    }
    Time video_event(Time at) {event(0,at);return at+steady_frame;}
    Time input_event(Time at) {event(1,at);return at+steady_frame;}
    void fm_event(Time at) {event(2,at);}
    void psg_event(Time at) {event(3,at);}
    void z80_event(Time at) {event(4,at);}
    void run(Time end) {t.advance(end,*this);}
    bool operator==(const Probe&) const = default;
};

// A video callback can move a different deadline into the same interval.
// Re-evaluate the other clocks even if another video edge is already due.
struct Relatch {
    Timeline t;
    std::vector<unsigned> order;
    Time video_event(Time at) {
        order.push_back(0);
        if(at==1) t.input=2;
        if(at==3) t.fm=t.psg=t.z80=3;
        return at+2;
    }
    Time input_event(Time at) { CHECK(at==2); order.push_back(1); return never; }
    void fm_event(Time at) { CHECK(at==3); order.push_back(2); }
    void psg_event(Time at) { CHECK(at==3); order.push_back(3); }
    void z80_event(Time at) { CHECK(at==3); order.push_back(4); }
};

void compare(Time shift) {
    Probe stepped(shift),cut(shift),fast(shift);
    constexpr auto end=14*steady_frame;
    for (Time at=1;at<=end;++at) stepped.run(at);
    fast.run(end);
    for (Time at=steady_frame;at<=end;at+=steady_frame) {
        cut.run(at);
        cut.run(at); // Re-observation cannot dispatch an edge twice.
    }
    CHECK(stepped==cut && cut==fast);
    CHECK(stepped.count[0]==14);
    CHECK(stepped.count[2]==(end-shift)/fm_step);
    CHECK(stepped.count[3]==(end-shift)/psg_step);
    CHECK(stepped.count[4]==(end-shift)/z80_edge);
    if (!shift) {
        const auto n=cut.boundaries.size();
        CHECK(n>=5);
        for(unsigned i=0;i<5;++i) CHECK(cut.boundaries.at(n-5+i).second==i);
    }
}
}

int main() try {
    Relatch callback;
    callback.t.video=1;
    callback.t.advance(5,callback);
    CHECK(callback.order==std::vector<unsigned>({0,1,0,2,3,4,0}));
    CHECK(callback.t.now==5 && callback.t.video==7);
    for (Time phase : {0,1,7,13}) compare(phase);
    Probe left(0),right(1),a(0),b(1);
    for (int n=1;n<=14;n++) {
        left.run(n*steady_frame);
        right.run(n*steady_frame);
    }
    a.run(14*steady_frame); b.run(14*steady_frame);
    CHECK(a==left && b==right);
    bool rejected=false;
    try {a.run(1);} catch (const std::logic_error&) {rejected=true;}
    CHECK(rejected);
    rejected=false;
    try {(void)later(never-1,2);} catch (const std::overflow_error&) {rejected=true;}
    CHECK(rejected);
    std::cout<<"14 frames: every half tick, frame cuts, one interval, interleaving, four phases and ties passed\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
