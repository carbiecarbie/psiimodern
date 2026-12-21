// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/battle.h"

namespace psii::timing {
Step Battle::update(Routine owner) {
    const U pc=r.pc;
    const auto site=region(pc);
    if(!site || site->owner!=owner) throw std::logic_error("Invalid battle continuation");

    if(pc>=0x1d34 && pc<0x1e54) {
        if(pc<0x1d60) return member_command();
        if(pc<0x1dc8) return choose_weapon();
        if(pc<0x1dde) return weapon_range();
        if(pc<0x1e06) return attack_one();
        return attack_group();
    }
    if(pc>=0x26ec && pc<0x2762) {
        if(pc<0x270c) return member_target();
        if(pc<0x2736) return enemy_target();
        return choose_group();
    }

    // Both physical attacks and techniques can resume inside the last
    // part of a calculation. Keep the random calls and returns with it.
    if(pc>=0x2762 && pc<0x27aa) return pc<0x2790 ? physical_accuracy() : roll_to_hit();
    if(pc>=0x27aa && pc<0x27d4) return pc<0x27c8 ? technique_target() : technique_accuracy();
    if(pc>=0x27d4 && pc<0x2836) {
        if(pc<0x27f6) return physical_damage();
        if(pc<0x2810) return weapon_damage();
        return apply_damage();
    }
    if(pc>=0x2836 && pc<0x2862) return technique_damage();
    if(pc>=0x2862 && pc<0x289e) return pc<0x288e ? living_in_group() : group_total();

    // The object calls use the phase in D0. The other tables jump to
    // an action. Only the item tables use a base chosen earlier in A2.
    // Reject an inconsistent instruction queue before any bus activity.
    // Only the C++ declaration chooses the registers. dispatch_offset
    // still applies the checked numeric displacement at the same time.
    if(site->slots) {
        const bool call=site->flow==Flow::Call;
        auto select=[&](unsigned index,int displacement,bool item=false) {
            constexpr unsigned pc_indexed=(7u<<3)|3, a2_indexed=(6u<<3)|2;
            if((r.opcode&63)!=(item?a2_indexed:pc_indexed) ||
               r.prefetch!=((index<<12)|B(displacement)))
                throw std::logic_error("Invalid battle selector");
            return dispatch_offset(r.d[index],call,item?r.a[2]:0);
        };
        if(call) return select(0,4);
        switch(pc) {
        case 0x1fe6: return select(0,12); // Member technique.
        case 0x2600: return select(0,0,true); // Item effect.
        case 0x2c9e: return select(6,-6); // Enemy action.
        case 0xeb18: return select(0,2); // Battle mode.
        case 0xec70: return select(0,28); // Member command.
        case 0xeb2e: case 0xefdc: case 0xf44c: // Command, round and escape phases.
            return select(1,-2);
        default: throw std::logic_error("Unknown battle table");
        }
    }

    // The static registry supplies the type and length of each link.
    // Only the cartridge supplies the displacement or the address.
    switch(site->flow) {
    case Flow::Call:
        if(site->size==2) return local_call();
        return site->size==4?call():call_absolute();
    case Flow::Return: return finish();
    case Flow::Jump: return site->size==2?branch(true):relative();
    case Flow::Tail:
        if(site->size==2) {
            branch(true);
            return {Exit::Tail};
        }
        return relative(true,Exit::Tail);
    default: break;
    }
    if(pc<0x9ba) return lineup();
    if(pc<0x19fc) return cursors();
    if(pc<0x1ac8) return scenery();
    if(pc<0x26ec) return fighters();
    if(pc<0x2c8e) return strikes();
    if(pc<0x36cc) return enemies();
    if(pc<0x55a2) return cast();
    if(pc<0x79f2) return ending();
    if(pc<0x88e6) return combat();
    if(pc<0xddd0) return living();
    if(pc<0xf270) return turns();
    if(pc>=0xf4be && pc<0xf4e8) return cleanup();
    return levels();
}
} // namespace psii::timing
