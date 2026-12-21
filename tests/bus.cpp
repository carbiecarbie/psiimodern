// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/bus.h"
#include "check.h"
#include <array>
#include <iostream>
#include <vector>

using namespace psii;
int main() try {
    Refresh r;
    std::vector<Time> delays;
    for (Time t=0;t<680;) {
        auto delay=r.wait(t,0x100);
        if (delay) { CHECK(delay==2); delays.push_back(t); }
        t+=4+delay;
    }
    CHECK((delays==std::vector<Time>{128,258,384,514,640}));
    // Independently measured 126/130 alternation, VDP access at the
    // deadline, and the chip-model window after a long idle.
    for(Time n=120;n<=280;n++) {
        Refresh one;
        auto c=n%128;
        CHECK(one.wait(n,0x100)==(n<128 ? 0u : c<17 ? 2u : c==17 ? 1u : 0u));
    }
    r={};
    CHECK(!r.wait(130,0xc00000) && !r.wait(135,0));
    for (Time n=0;n<270;n++) {
        Refresh one;
        auto phase=(n+21)%133;
        CHECK(one.wait(n,0xff1234)==(phase<15 ? 3u : phase<20 ? 20-phase : 0u));
        if (n>=112 && n<=126) {
            CHECK(!one.wait(n+115,0xff0010));
            CHECK(one.wait(n+116,0xff0010)==3);
        }
    }
    for (unsigned high=0;high<64;high++) {
        for (unsigned low=0;low<1024;low++) {
            CHECK(video_status(0xfc00|low,(high<<10)|1023)==(high<<10|low));
        }
    }
    std::cout<<"Independent refresh domains, interrupted refresh and status bus passed\n";
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
