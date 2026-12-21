// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/sound_bus.h"
#include "check.h"
#include <cstdio>
#include <iostream>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif

using namespace psii;
namespace {
unsigned polls{},early{},successful{},contended{},legal{},resumed{},checked{};
void run(int delay,bool cold) {
    SoundBus board{.native=false};
    const std::uint8_t program[]{0x3e,0x61,0x32,0x80,0x01,0x3a,0x80,0x01,0x18,0xf6};
    std::copy(std::begin(program),std::end(program),board.ram.begin());
    unsigned accesses{};
    const int release=85+delay*2+64;
    bool ran=false;
    for(int t=0;t<4200;t++) {
        if(t%7 && t%15) continue;
        if(!(t%15)) board.edge([&](SoundAccess op) {
            if(op.write) CHECK(op.address==0x180 && op.value==0x61);
            if(t>=release*7) ran=true;
        });
        if(!(t%7)) {
            int k=t/7;
            if(k==(cold?53:85+delay*2)) board.control(0xa11100,true);
            if(k==(cold?85+delay*2:53)) board.control(0xa11200,true);
            if(k==release) board.control(0xa11100,false);
            if(k==565) board.control(0xa11200,false);
        }
        const int ref=getchar();
        CHECK(ref!=EOF);
        const auto pins=board.pins;
        if((ref&7)!=(pins.reset+2*pins.request+4*pins.grant)) {
            std::cerr<<"Request offset "<<delay<<", cold "<<cold<<", half tick "<<t
                     <<" expected "<<(ref&7)<<" got "<<pins.reset+2*pins.request+4*pins.grant<<'\n';
            throw std::runtime_error("Control pin discrepancy");
        }
        if(ref&8) {
            ++polls;
            auto poll=board.pins.poll(0xaacc);
            CHECK((poll&0xfeff)==0xaacc && bool(poll&256)==bool(ref&16));
            if(poll&256) ++early; else ++successful;
        }
        if(ref&32) {
            bool allowed=true;
            auto old=board.ram[0x182];
            try {
                board.transfer({0x182,0x5a,true,true});
            } catch(const std::logic_error&) { allowed=false; }
            CHECK(allowed==bool(ref&64));
            if(allowed) {
                ++legal;
                CHECK(board.transfer({0x2182,0,false,true})==0x5a);
                ++accesses;
            } else {
                CHECK(board.ram[0x182]==old);
                ++contended;
            }
        }
        ++checked;
    }
    CHECK(ran && accesses);
    ++resumed;
}
}
int main() try {
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
#endif
    for(int cold=0;cold<=1;cold++)
        for(int delay=0;delay<120;delay++) run(delay,cold);
    CHECK(getchar()==EOF && early && successful && contended && legal && resumed==240);
    std::cout<<checked<<" edge checks, "<<polls<<" poll samples, "<<contended
             <<" denied and "<<legal<<" granted access samples, "<<resumed<<" resumes\n";
    return 0;
} catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
