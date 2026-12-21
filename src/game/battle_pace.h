// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/routines.h"
#include "console/cartridge.h"

namespace psii {
// Optional changes at game boundaries. The ordinary battle still owns
// targeting, effect scripts, input polling, turn order and every roll.
struct BattlePace {
    bool reveal{};
    unsigned reserve{};
    unsigned cue{};
    bool transferring{};
    std::array<std::uint8_t,16> boss_colors{};
    bool operator==(const BattlePace&) const = default;
    bool active(const Options& o) const {
        return o.battle || o.reduce_flashes || reveal || reserve || transferring || cue;
    }

    template<class State>
    static void put(State& s,unsigned at,unsigned value) {
        s.ram[at]=value>>8;
        s.ram[at+1]=value;
    }

    // Hidden enemies take a shorter path through the object loop. Keep it
    // intact. Fill only empty cells of the pending battle background using
    // the same picture, origin and tile bank as the visible pass at $0572.
    template<class State>
    static void steady_enemies(State& s,const Cartridge& cart) {
        for(unsigned a=0xe800;a<0xec00;a+=128) {
            if(s.word(a)!=15 || !(s.byte(a+2)&2) || !(s.byte(a+3)&64) ||
               (s.byte(a+3)&16) || s.word(a+34)!=1) continue;
            unsigned base=s.longword(a+4);
            unsigned frame=base+2*s.word(a+36);
            if(base>=0xc0000 || frame>=0xbffff) continue;
            unsigned p=base+cart.word(frame);
            if(p>0xc0000-6 || (cart.byte(p)>0 && cart.byte(p)<128)) continue;
            int x=int(s.word(a+32))+std::int16_t(cart.word(p))-128;
            int y=int(s.word(a+30))+std::int16_t(cart.word(p+2))-128;
            unsigned w=cart.byte(p+4)+1,h=cart.byte(p+5)+1;
            p+=6;
            if(w>64 || h>32 || p+2*w*h>0xc0000) continue;
            for(unsigned j=0;j<h;++j) for(unsigned i=0;i<w;++i,p+=2) {
                unsigned col=(x>>3)+i,row=(y>>3)+j;
                if(col>=40 || row>=17) continue;
                unsigned at=0x6000+128*row+2*col;
                auto tile=cart.word(p);
                if(tile && !s.word(at)) put(s,at,tile+s.word(a+8));
            }
        }
    }

    template<class State>
    Presentation prepare(unsigned pc,Working& r,State& s,const Cartridge& cart,const Options& o) {
        using enum Presentation;
        switch(pc) {
        case 0x84cc: case 0xf004: case 0xf4be: *this={}; break;
        case 0x86d8: reveal=o.battle!=Options::original; break;
        case 0x6c50: if(reveal) return RevealTile; break;
        case 0x871e:
            if(reveal) {r.d[5]=0;reveal=false;}
            break;
        case 0x332e:
            if(o.battle==Options::fast) {
                // Return one saved interval before automatic repeat, even
                // when trailing fighters were skipped or lost their turn.
                reserve=24;
                return ShortHit;
            }
            break;
        case 0xeada:
            if(reserve && s.byte(0xcc00)==1 && s.word(0xde58)==4 &&
               !s.word(0xde10) && !s.word(0xde54) && !s.word(0xcd10) && !s.word(0xcc06)) {
                --reserve;
                return HoldRound;
            }
            break;
        case 0x8774:
            if(o.reduce_flashes) steady_enemies(s,cart);
            break;
        case 0x1bc6:
            if(o.reduce_flashes) cue=s.word(r.a[0]+48)==8?0x424:0x200;
            break;
        case 0x1bea: cue=0; break;
        case 0x5c18:
            // The boss color cycle at $6812 tests the original red word.
            // Substitute only during the palette transfer. The interrupted
            // game must see its exact palette again when it resumes.
            if(cue && s.word(0xfb00)==14) {
                transferring=true;
                put(s,0xfb00,cue);
                if(s.word(0xcb00)==0x103) for(unsigned i=0;i<16;++i) {
                    boss_colors[i]=s.ram[0xfb70+i];
                    s.ram[0xfb70+i]=0;
                }
            }
            break;
        case 0x5c40:
            if(transferring) {
                put(s,0xfb00,14);
                if(s.word(0xcb00)==0x103) for(unsigned i=0;i<16;++i)
                    s.ram[0xfb70+i]=boss_colors[i];
                transferring=false;
            }
            break;
        case 0x7126:
            // The floor restores these same colors after one picture.
            if(o.reduce_flashes) for(unsigned a=0xfb00;a<0xfb80;a+=2) {
                unsigned c=s.word(a+128);
                put(s,a,c+((c&14)<14?2:0));
            }
            break;
        }
        return Normal;
    }
};
} // namespace psii
