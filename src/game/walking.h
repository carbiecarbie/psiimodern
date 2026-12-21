// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/options.h"
#include <cstdint>
#include <initializer_list>

namespace psii {
// Optional movement only. The ordinary actor update still checks the destination,
// handles the final pixel, updates the camera and hands off to the followers.
struct Walking {
    unsigned duration{},tick{},phase{};
    bool extra{},reload{};
    bool operator==(const Walking&) const = default;

    template<class State>
    void apply(unsigned pc,unsigned actor,State& s,const Options& options) {
        auto write=[&](unsigned at,unsigned value) {
            s.ram[at&65535]=value>>8;
            s.ram[(at+1)&65535]=value;
        };
        if(pc==0x36ec || pc==0x36e4 || pc==0x38fa || pc==0x39e2) {
            *this={};
            return;
        }
        // $38FC is reached only after terrain and contact allow a new step.
        if(pc==0x38fc) {
            const auto speed=options.speed();
            if(actor!=0xe400 || s.word(0xf750) || speed==2) {
                *this={};
                return;
            }
            duration=speed==4?8:phase==1?10:11;
            phase=speed==3?(phase+1)%3:0;
            tick=0;
        }
        if(!duration) return;
        // The timer is in pixels too. If a pose changes on the first pixel,
        // account for the second just after the timer is reloaded.
        if(extra && (pc==0x3928 || pc==0x3b82)) {
            reload=!s.word(actor+0x26);
            if(!reload) write(actor+0x26,s.word(actor+0x26)-1);
        }
        if(extra && reload && (pc==0x3936 || pc==0x3b90) && s.word(actor+0x26)==7)
            write(actor+0x26,6);
        if(actor!=0xe400) return;
        if(pc==0x390e) {
            // Distribute 16 pixels over this tile, stopping exactly at its edge.
            auto distance=[&](unsigned n){return (16*n+duration/2)/duration;};
            extra=distance(tick+1)-distance(tick)==2;
            ++tick;
            if(!extra) return;
            const unsigned offset=s.word(0xf740)&252;
            write(0xdd00+offset,s.word(0xe40a));
            write(0xdd02+offset,s.word(0xe40e));
            write(0xf740,(offset+4)&255);
            write(0xe428,s.word(0xe428)-1);
            // Move the first pixel with the same map wrap as the object pass.
            for(unsigned axis:{0u,4u}) {
                int delta=std::int16_t(s.word(0xe414+axis));
                if(!delta) continue;
                int pos=s.word(0xe40a+axis)+delta;
                int limit=s.word(axis?0xf720:0xf722);
                if(pos<0) pos+=limit;
                else if(!(s.byte(0xe402)&16) && pos>=limit) pos-=limit;
                write(0xe40a+axis,pos);
            }
        }
        if(pc==0x39ca && extra) {
            for(unsigned at:{0xf724,0xf726}) write(at,2*s.word(at));
        }
    }
};
} // namespace psii
