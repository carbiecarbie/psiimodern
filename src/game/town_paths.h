// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/registry.h"

namespace psii {
// Both routes can test the leader. A service reaches the test by way
// of $CF92 without giving up its caller's slot. On a miss the original
// party scan gets that very same slot, not a new call.
constexpr bool service_call(unsigned caller,unsigned entry,unsigned resume) {
    return caller==0x83ec && entry==0xaee4 && resume==0x83f0;
}
constexpr bool party_exit(unsigned source,const Site& site,unsigned caller,unsigned entry,unsigned resume) {
    return source==0xdda6 && site.owner==Routine::Town && site.flow==Flow::ConditionalTail &&
           site.target==party_entry && site.size==2 && !site.slots && !site.stack_change &&
           (service_call(caller,entry,resume) ||
            (caller==0x7d8a && entry==0xd7be && resume==0x7d8e));
}

// Two conditional exits hand their caller's one physical slot to another
// routine: the field to a battle at $7DF2 and the leader test to the party
// scan at $DDA6. Check the caller on both arms, whatever runs the target.
constexpr bool inherited_exit(unsigned pc) {return pc==field_exit.edge.source || pc==0xdda6;}

// The desk loads the user stack pointer while the supervisor stack
// stays active. Declining to continue leaves the two return words in RAM.
constexpr unsigned desk_stack=0xfffe00;
constexpr bool valid_user_stack(unsigned pc,unsigned before,unsigned after,
                                unsigned a0,unsigned status,unsigned dest) {
    if(pc!=0xb65e) return before==after;
    return a0==desk_stack && after==a0 && status==0x2700 && dest==0xb660;
}
constexpr bool party_scan_step(unsigned pc) {
    switch(pc) {
    case 0xddb0: case 0xddb4: case 0xddb8: case 0xddbc: case 0xddbe:
    case 0xddc2: case 0xddc4: case 0xddc8: case 0xddca: case 0xddce: return true;
    default: return false;
    }
}
constexpr bool desk_step(unsigned pc) {
    return pc==0xb654 || pc==0xb658 || pc==0xb65e || pc==0xb660;
}
constexpr bool desk_state(unsigned pc,unsigned status,unsigned a0,unsigned user) {
    return pc==0xb654 || (status==0x2700 &&
           (pc==0xb658 || (a0==desk_stack && (pc==0xb65e || (pc==0xb660 && user==desk_stack)))));
}
constexpr bool desk_jump(unsigned pc,const Site& site,unsigned dest,unsigned before,unsigned after) {
    return pc==0xb660 && site.flow==Flow::Restart && site.owner==Routine::Town &&
           site.size==6 && !site.slots && !site.stack_change &&
           dest==0x206 && site.target==dest && before==after;
}

// The service loop subtracts one from its saved phase before selecting
// a handler. Phase zero has its own exit. The speaker table instead
// uses D1 starting at zero. Check the entire word before it can wrap.
struct TownTable {
    unsigned pc,count,mask,extension;
    constexpr unsigned reg() const {return extension>>12;}
    // Four shops reach their first branch by falling through the
    // closing path. It also occupies offset zero in the jump table.
    constexpr unsigned first() const {
        return reg() && pc!=0xd8a2 && pc!=0xba62 && pc!=0xbbf8 && pc!=0xbd8e && pc!=0xc144;
    }
    constexpr unsigned read() const {
        switch(pc) {
        case 0xaf24: return 0xaf1a;
        case 0xb0f6: return 0xb0ec;
        case 0xd86e: return 0xd864;
        case 0xd8a2: return 0xd890;
        case 0xe998: return 0xe988;
        default: return 0xaef6;
        }
    }
    constexpr bool valid(unsigned n) const {return n>=first() && n-first()<count;}
    constexpr bool accepts(unsigned at,unsigned n,unsigned operand) const {
        if(at==pc-6) return valid(n);
        if(n%4 || !valid(n/4)) return false;
        return (at==pc-4 && operand==mask) || (at==pc && operand==extension);
    }
};
inline constexpr TownTable town_tables[]{
    {0xaf24,19,124,2},     {0xaf7a,4,28,0x10fe},  {0xb01e,11,60,0x10fe},
    {0xb0f6,3,12,2},       {0xb3f8,14,60,0x1014}, {0xb674,8,60,0x1014},
    {0xb836,11,60,0x1014}, {0xba62,11,60,0x1018}, {0xbbf8,11,60,0x1018},
    {0xbd8e,17,124,0x1018},{0xc04a,6,28,0x10fe},  {0xc144,17,124,0x1018},
    {0xc3a4,10,60,0x1014}, {0xc4fc,5,60,0x1014},  {0xc64e,15,60,0x1014},
    {0xc8ae,6,60,0x10fe},  {0xc96e,7,28,0x10fe},  {0xca7c,6,60,0x1024},
    {0xcbd4,4,28,0x10fe},  {0xcc50,10,60,0x10fe}, {0xceee,6,28,0x10fe},
    {0xd86e,4,12,6},       {0xd8a2,65,508,0x1002},{0xe998,3,124,0x10fe}
};
constexpr bool town_operand(unsigned pc,unsigned choice,unsigned phase,unsigned extension) {
    for(const auto& t:town_tables) {
        if(pc<t.pc-6) break;
        if(pc==t.pc-6 || pc==t.pc-4 || pc==t.pc)
            return t.accepts(pc,t.reg()?phase:choice,extension);
    }
    return true;
}
} // namespace psii
