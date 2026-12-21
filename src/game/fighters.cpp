// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/battle.h"

namespace psii::timing {
namespace {
constexpr unsigned fighter=0, victim=1, victim_sprite=2, member=3;
constexpr unsigned command_record=5, weapon_record=6;
constexpr unsigned weapon=3, group=5;
}

Step Battle::member_command() {
    constexpr unsigned command=0;
    switch(r.pc) {
    // Find the member's 16-byte command record. Publish the entire
    // command before narrowing it to a four-byte table offset.
    case 0x1d34: return local_point(command_record);
    case 0x1d38: return move(command,load(field(fighter),2));
    case 0x1d3c: return logical_shift(command,4);
    case 0x1d3e: return offset(command_record,r.d[command]);
    case 0x1d40: return move(command,take(command_record,2));
    case 0x1d42: return publish(r.d[command],2);
    case 0x1d46: return logical_shift(command,2);
    case 0x1d48: return filter(command);
    case 0x1d4c:
        if(r.prefetch&0x8800) throw std::logic_error("Invalid battle selector");
        return dispatch_offset(r.d[command],false);
    // Keep each landing separate. The four destinations come from the
    // cartridge, and the selector above still checks the registry.
    case 0x1d50: return relative(); // Attack.
    case 0x1d54: return relative(); // Technique.
    case 0x1d58: return relative(); // Item.
    case 0x1d5c: return relative(); // Defend.
    default: throw std::logic_error("Unknown member command step");
    }
}

Step Battle::choose_weapon() {
    constexpr unsigned index=0, kind=0, effect=6;
    switch(r.pc) {
    // Locate the 64-byte member record and stop defending even if
    // the chosen hand will turn out to have no usable weapon.
    case 0x1d60: return local_point(member);
    case 0x1d64: return move(index,load(field(fighter),2));
    case 0x1d68: return logical_shift(index,6);
    case 0x1d6a: return offset(member,r.d[index]);
    case 0x1d6c: return object_flag(Bit::Clear,member);

    // Start with the right hand. The increment and the one-bit mask
    // are two visible writes. An odd result keeps the right hand.
    case 0x1d72: return move(weapon,0,32);
    case 0x1d74: return move(weapon,load(field(member),1),8);
    case 0x1d78: return adjust_at(r.a[command_record],1,false);
    case 0x1d7a: return mask_next(command_record,false);
    case 0x1d7e: return branch(!(r.sr&Zero));

    // Left hand only. A kind-3 item cancels this swing without taking
    // the other hand or undoing the change to the command record.
    case 0x1d80: return move(weapon,load(field(member),1),8);
    case 0x1d84: return move(index,r.d[weapon]);
    case 0x1d86: return logical_shift(index,4);
    case 0x1d88: return point(weapon_record);
    case 0x1d8e: return offset(weapon_record,r.d[index]);
    case 0x1d90: return move(kind,load(r.a[weapon_record],1),8);
    case 0x1d92: return keep(kind);
    case 0x1d96: return compare(r.d[kind],literal());
    case 0x1d9a: return relative(r.sr&Zero);

    // Subtract 86. A borrow or an index above 66 cancels the attack.
    // Store the valid index before scaling by the 12-byte record size.
    case 0x1d9e: return point(weapon_record);
    case 0x1da4: return move(index,r.d[weapon]);
    case 0x1da6: return change(index,literal(),true,16);
    case 0x1daa: return relative(r.sr&Carry);
    case 0x1dae: return compare(r.d[index],literal(),16);
    case 0x1db2: return relative(!(r.sr&(Carry|Zero)));
    case 0x1db6: return write_field(r.d[index],fighter,false,2);
    case 0x1dba: return product(index,literal());
    case 0x1dbe: return offset(weapon_record,r.d[index]);

    // A nonzero effect transfers control to the special weapon path.
    case 0x1dc0: return move(effect,0,32);
    case 0x1dc2: return move(effect,take(weapon_record,1),8);
    case 0x1dc4: return relative(!(r.sr&Zero));
    default: throw std::logic_error("Unknown weapon selection step");
    }
}

Step Battle::weapon_range() {
    constexpr unsigned range=0;
    switch(r.pc) {
    // Range zero retains the member animation. Other ranges use 9,
    // but only range one redirects the blow to the entire group.
    case 0x1dc8: return copy_object();
    case 0x1dce: return move(range,0,32);
    case 0x1dd0: return move(range,take(weapon_record,1),8);
    case 0x1dd2: return branch(r.sr&Zero);
    case 0x1dd4: return field_literal(2);
    case 0x1dda: return change(range,1,true,16);
    case 0x1ddc: return branch(r.sr&Zero);
    default: throw std::logic_error("Unknown weapon range step");
    }
}

Step Battle::attack_one() {
    constexpr unsigned target_number=1;
    switch(r.pc) {
    // Choose a living enemy. Record the position and number its
    // fighter after the eight party slots before marking it.
    case 0x1dde: return call();
    case 0x1de2: return write_field(load(field(victim_sprite),2),fighter,true,2);
    case 0x1de8: return change(target_number,8,false,16);
    case 0x1dea: return write_field(r.d[target_number],fighter,false,2);
    case 0x1dee: return object_flag(Bit::Set,victim_sprite);

    // A miss skips the damage draw. Both outcomes update the total.
    case 0x1df4: return call(); // Accuracy.
    case 0x1df8: return branch(r.sr&Negative);
    case 0x1dfa: return call(); // Damage.
    case 0x1dfe: return call(); // Group total.
    case 0x1e02: return relative();
    default: throw std::logic_error("Unknown single attack step");
    }
}

Step Battle::attack_group() {
    constexpr unsigned position=6, displacement=0, target_number=1;
    switch(r.pc) {
    // Choose the group once and visit positions four down to zero.
    // The loop counter and each target's hit roll must survive calls.
    case 0x1e06: return call();
    case 0x1e0a: return move(position,4,32);
    case 0x1e0c: return move(displacement,r.d[position]);
    case 0x1e0e: return move(target_number,r.d[displacement]);
    case 0x1e10: return change(target_number,8,false,16);

    // Skip a dead slot before looking up its fighter. Check group
    // membership before writing any mark or consuming a draw.
    case 0x1e12: return local_point(victim);
    case 0x1e16: return logical_shift(displacement,6);
    case 0x1e18: return offset(victim,r.d[displacement]);
    case 0x1e1a: return test(load(field(victim),2));
    case 0x1e1e: return branch(r.sr&Zero);
    case 0x1e20: return local_point(victim_sprite);
    case 0x1e24: return add(displacement,r.d[displacement]);
    case 0x1e26: return offset(victim_sprite,r.d[displacement]);
    case 0x1e28: return compare(r.d[group],load(field(victim_sprite),2),16);
    case 0x1e2c: return branch(!(r.sr&Zero));

    case 0x1e2e: return write_field(r.d[target_number],fighter,false,2);
    case 0x1e32: return object_flag(Bit::Set,victim_sprite);
    case 0x1e38: return write_field(load(field(victim_sprite),2),fighter,true,2);
    case 0x1e3e: return call(); // Accuracy for this target.
    case 0x1e42: return branch(r.sr&Negative);
    case 0x1e44: return call(); // Damage.
    case 0x1e48: return call(); // Group total.
    case 0x1e4c: return repeat(position);
    case 0x1e50: return relative();
    default: throw std::logic_error("Unknown group attack step");
    }
}

Step Battle::fighters() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,negative=r.sr&Negative,carry=r.sr&Carry;
    switch(r.pc) {
    // A fighter object runs one of four states chosen by the word at offset 34:
    // setup ($1AE6), waiting ($1B2E), acting ($26B4) or fallen ($26E2).
    case 0x1aca: return move(0,load(field(0),2));
    case 0x1ace: return behavior_index();

    // Save the home position, set the strike offset, animation and timer, then wait.
    // A member whose record ($C000 + 64 per member) has no current life starts fallen.
    case 0x1ae6: return field_literal(1);
    case 0x1aec: case 0x1af2: case 0x1afe: return copy_object();
    case 0x1af8: case 0x1b04: case 0x1b0a: case 0x1b10: case 0x1b26: return field_literal(2);
    case 0x1b16: return local_point(3);
    case 0x1b1a: return move(0,load(field(0),2));
    case 0x1b1e: return logical_shift(0,6);
    case 0x1b20: return offset(3,d[0]);
    case 0x1b22: return test(load(r.a[3],2));
    case 0x1b24: return branch(!zero);

    // Between actions ($CC02 zero) put the fighter back at home, visible, at frame zero.
    case 0x1b2e: return test(load(address(),2));
    case 0x1b32: return branch(!zero);
    case 0x1b34: case 0x1b3a: return copy_object();
    case 0x1b40: return field_literal(1);
    case 0x1b46: return field_literal(2);

    // During an action a member that was hit counts down offset 48. At zero it may fall,
    // with message $1206 unless bit 3 is set, and releases one pending step of $CC06.
    case 0x1b4e: case 0x1b7c: return field_literal(2);
    case 0x1b54: case 0x1b9c: return field_literal(1);
    case 0x1b5a: case 0x1b64: case 0x1b74: return object_flag();
    case 0x1b60: case 0x1b6a: return relative(zero);
    case 0x1b6e: return adjust_word(field(0));
    case 0x1b72: return branch(!negative);
    case 0x1b7a: return branch(zero);
    case 0x1b82: return object_flag(Bit::Clear);
    case 0x1b88: return branch(!zero);
    case 0x1b8a: return publish(load(field(0),2),2);
    case 0x1b90: case 0x1b96: return publish(literal(),2);
    case 0x1ba2: return increment(-1);

    // While the count runs a damaged member flashes: color $FB00 alternates $000E and $0200
    // with sound $BA. Formation $103 also sets or clears the four color longs at $FB70.
    case 0x1ba8: return object_flag();
    case 0x1bae: case 0x1bbe: case 0x1bd0: case 0x1bf6: return branch(!zero);
    case 0x1bb0: return move(0,load(field(0),2));
    case 0x1bb4: return filter(0);
    case 0x1bb8: return branch(zero);
    case 0x1bba: return compare(d[0],literal(),16);
    case 0x1bc0: return move(0,immediate(),32);
    case 0x1bc6: case 0x1c0a: return publish(d[0],2);
    case 0x1bca: case 0x1bf0: return compare_local();
    case 0x1bd2: case 0x1bd6: case 0x1bda: case 0x1bde: case 0x1bfa: case 0x1bfe: case 0x1c02:
    case 0x1c06: return publish(d[0],4);
    case 0x1be4: return publish(literal(),1);
    case 0x1bea: return publish(literal(),2);
    case 0x1bf8: return move(0,0,32);
    case 0x1c0e: return field_literal(2);
    case 0x1c14: return field_literal(1);

    // Act only when the acting bit is set. A nonzero low status byte blocks a normal action;
    // with an attack command the word at $CC10+4 toggles first and every second turn is lost.
    case 0x1c1c: return copy_object();
    case 0x1c22: return object_flag();
    case 0x1c28: return branch(zero);
    case 0x1c2a: return local_point(3);
    case 0x1c2e: return move(0,load(field(0),2));
    case 0x1c32: return publish(d[0],2);
    case 0x1c36: return logical_shift(0,6);
    case 0x1c38: return offset(3,d[0]);
    case 0x1c3a: return move(0,load(r.a[3],2));
    case 0x1c3c: return test(d[0],8);
    case 0x1c3e: case 0x1c64: return relative(zero);
    case 0x1c42: return local_point(5);
    case 0x1c46: return move(1,load(field(0),2));
    case 0x1c4a: return logical_shift(1,4);
    case 0x1c4c: return offset(5,d[1]);
    case 0x1c4e: return test(load(r.a[5],2));
    case 0x1c50: return branch(!zero);
    case 0x1c52: return adjust_at(field(5),1,false);
    case 0x1c56: return mask_at(5,true,2,false);
    case 0x1c5c: return relative(!zero);
    case 0x1c60: return register_bit(0,Bit::Test);

    // Status bit 4: one draw in 16 clears bits 0-4 and 10 in all eight records ($122A). Else
    // bits 0-2 pick $1223+n: 0 acts normally, 4 and 6 cut a value by 40, 5 seals techniques.
    case 0x1c68: case 0x1ca4: return move(2,d[0]);
    case 0x1c6e: case 0x1c9c: return filter(0);
    case 0x1c72: case 0x1cb4: case 0x1cce: case 0x1cde: return branch(!zero);
    case 0x1c74: case 0x1c7a: case 0x1c80: case 0x1d10: return publish(literal(),2);
    case 0x1c86: return local_point(1);
    case 0x1c8a: return move(1,7,32);
    case 0x1c8c: return mask_at(1,false,2,false);
    case 0x1c90: return offset(1,literal());
    case 0x1c94: return repeat(1);
    case 0x1c9a: return move(0,d[2]);
    case 0x1ca0: return relative(zero);
    case 0x1ca6: return move(0,literal());
    case 0x1caa: return change(0,d[2]);
    case 0x1cac: return publish(d[0],2);
    case 0x1cb0: case 0x1cca: case 0x1cda: return compare(d[2],literal());
    case 0x1cb6: case 0x1cd0: case 0x1ce0: return mask_at(3,false,2,false);
    case 0x1cba: case 0x1ce4: return adjust_field(3,true);
    case 0x1cc0: case 0x1cea: return branch(!carry);
    case 0x1cc2: case 0x1cec: return field_literal(2,3);
    case 0x1cd4: return mask_at(3,false,2,true);
    case 0x1cf2: return copy_object();
    case 0x1cf8: case 0x1cfe: return object_flag(Bit::Set);
    case 0x1d04: case 0x1d0a: return field_literal(2);

    // Count the low status byte down; at zero announce the recovery ($1222). No action follows.
    // A clear low byte with status bit 14 set also loses the action.
    case 0x1d18: return adjust(field(),1,true,true);
    case 0x1d1c: case 0x1d32: return branch(!zero);
    case 0x1d1e: case 0x1d24: return publish(literal(),2);
    case 0x1d2e: return register_bit(0,Bit::Test);

    // A nonzero first byte makes a special weapon. Value 1 with one strike paralyzes one enemy
    // (rate $99, refused when $CB18 is zero); other values deal fixed damage at $284C.
    case 0x1e54: return field_literal(2);
    case 0x1e5a: return move(4,0,32);
    case 0x1e5c: return move(4,take(6,1),8);
    case 0x1e5e: return change(4,1,true,16);
    case 0x1e60: case 0x1e7c: case 0x1eae: case 0x1ece: return branch(!zero);
    case 0x1e66: return write_field(load(field(2),2),0,true,2);
    case 0x1e6c: return change(1,8,false,16);
    case 0x1e6e: return write_field(d[1],0,false,2);
    case 0x1e72: case 0x1e90: return object_flag(Bit::Set,2);
    case 0x1e78: return compare(d[6],literal(),16);
    case 0x1e7e: return move(2,0,32);
    case 0x1e80: return move(2,literal(),8);
    case 0x1e84: return publish(literal(),1);
    case 0x1e8e: case 0x1ec4: return branch(negative);
    case 0x1e96: return test(load(address(),2));
    case 0x1e9a: return branch(zero);
    case 0x1e9c: return object_flag(Bit::Clear,2);
    case 0x1ea6: return move(0,load(field(1),1),8);
    case 0x1eaa: return filter(0);
    case 0x1eb0: return register_bit(1,Bit::Set);
    case 0x1eb4: return merge_byte(field(1),d[1],true);
    case 0x1eb8: return publish(literal(),2);
    case 0x1eca: return compare(d[3],literal(),16);
    case 0x1ed0: return adjust_at(field(2),1,false);

    // Multi-strike weapons hit random enemies of the group again and again. A target already
    // struck (offset 50, also set by weapon 122) needs no hit roll. Stop if the group is gone.
    case 0x1eda: case 0x1ee0: case 0x1ee6: return field_literal(2);
    case 0x1ef0: return move(0,load(field(2),2));
    case 0x1ef4: return compare(d[0],load(field(0),2),16);
    case 0x1ef8: return branch(!carry);
    case 0x1efa: return write_field(d[0],0,false,2);
    case 0x1efe: return object_flag(Bit::Set,2);
    case 0x1f04: return move(0,~U{},32);
    case 0x1f06: return object_flag(Bit::Test,2);
    case 0x1f0c: case 0x1f12: case 0x1f2a: return branch(!zero);
    case 0x1f0e: return test(load(field(2),2));
    case 0x1f18: return branch(negative);
    case 0x1f1e: return adjust_at(field(2),1,false);
    case 0x1f2c: return repeat(4);

    // Finish an attack: weapon sound to $F642, graphics through $608A, animation data at
    // offsets 68, 118, 122 and 124, then switch to the acting state.
    case 0x1f30: return publish(take(6,1),1);
    case 0x1f34: return quick_advance(6,1);
    case 0x1f36: case 0x1f4a: return move(0,load(r.a[6],1),8);
    case 0x1f38: return filter(0);
    case 0x1f40: return copy_long(take(6,4),0);
    case 0x1f44: return write_field(d[5],0,false,2);
    case 0x1f48: return move(0,0,32);
    case 0x1f4c: return write_field(d[0],0,false,2);
    case 0x1f50: return copy_long(load(r.a[6],4),0);
    case 0x1f54: case 0x1f5a: return field_literal(2);

    // End the member's action without any effect: clear $CC06 and the acting bit.
    case 0x1f62: return publish(literal(),2);
    case 0x1f68: return object_flag(Bit::Clear);

    // Technique: when sealed (status bit 10) or short of points, reset the command at $F4F8 and
    // redo. Read cost, flags and power from $1356D (255 means 500), then jump by number.
    case 0x1f70: return object_flag(Bit::Test,3);
    case 0x1f76: return relative(!zero);
    case 0x1f7a: return move(3,take(5,2));
    case 0x1f7c: return publish(d[3],1);
    case 0x1f80: case 0x1fb0: return point(6);
    case 0x1f86: case 0x1fb6: case 0x1fde: return move(0,d[3]);
    case 0x1f88: case 0x1fe2: return filter(0);
    case 0x1f8c: return logical_shift(0,3);
    case 0x1f8e: case 0x1fc0: return offset(6,d[0]);
    case 0x1f90: return move(1,0,32);
    case 0x1f92: return move(1,take(6,1),8);
    case 0x1f94: return publish(d[1],1);
    case 0x1f98: return move(0,take(6,1),8);
    case 0x1f9a: return keep(0);
    case 0x1f9e: return publish(d[0],1);
    case 0x1fa2: return move(6,0,32);
    case 0x1fa4: return move(6,load(r.a[6],1),8);
    case 0x1fa6: return compare(d[6],literal(),8);
    case 0x1faa: case 0x1fce: return branch(!zero);
    case 0x1fac: return move(6,literal());
    case 0x1fb8: return write_field(d[0],0,false,2);
    case 0x1fbc: return product(0,literal());
    case 0x1fc2: return field_literal(2);
    case 0x1fc8: return compare_local();
    case 0x1fd0: return move(2,load(field(3),2));
    case 0x1fd4: return change(2,d[1],true,16);
    case 0x1fd6: return relative(carry);
    case 0x1fda: return move(2,0,32);
    case 0x1fdc: return move(2,take(6,1),8);
    case 0x1fe0: return logical_shift(0,2);
    case 0x1fea: return move(1,load(field(0),2));

    // Single-target techniques: one random living enemy of the chosen group, success roll at
    // $27AA, damage at $2836, result recorded at $288E.
    case 0x20cc: return write_field(load(field(2),2),0,true,2);
    case 0x20d2: return change(1,8,false,16);
    case 0x20d4: return write_field(d[1],0,false,2);
    case 0x20d8: return object_flag(Bit::Set,2);
    case 0x20e2: return branch(negative);

    // Group techniques cast with the technique command hit every living enemy of the chosen
    // group. Through an item they hit all enemies instead ($2142).
    case 0x20f0: return compare_local();
    case 0x20f6: case 0x211c: return branch(!zero);
    case 0x20fc: case 0x2102: return field_literal(2);
    case 0x2108: return local_point(1);
    case 0x210c: return local_point(2);
    case 0x2110: return move(4,4,32);
    case 0x2112: return test(load(field(1),2));
    case 0x2116: return branch(zero);
    case 0x2118: return compare(d[5],load(field(2),2),16);
    case 0x211e: return object_flag(Bit::Set,2);
    case 0x2128: return branch(negative);
    case 0x2132: return offset(1,literal());
    case 0x2136: return offset(2,literal());
    case 0x213a: return repeat(4);

    // Hit all five enemy records with the technique. Then copy the damage word $CB20 to $CB22
    // when a second group exists ($CB14), and clear $CB20 when the first is gone ($CB10).
    case 0x2148: return move(5,0,32);
    case 0x214a: case 0x2150: return field_literal(2);
    case 0x2156: return move(0,~U{},32);
    case 0x2158: return local_point(1);
    case 0x215c: return local_point(2);
    case 0x2160: return move(4,4,32);
    case 0x2162: return test(load(field(1),2));
    case 0x2166: return branch(zero);
    case 0x2168: return object_flag(Bit::Set,2);
    case 0x2172: return branch(negative);
    case 0x217c: return offset(1,literal());
    case 0x2180: return offset(2,literal());
    case 0x2184: return repeat(4);
    case 0x2188: case 0x2196: return test(load(address(),2));
    case 0x218c: return relative(negative);
    case 0x2190: return copy_local();
    case 0x219a: return branch(!negative);
    case 0x219c: return publish(literal(),2);

    // Technique 13 on the user: after a success roll at $27C8 add 20 to the words at offsets
    // 20, 24, 26 and 28 of its record and show $1209.
    case 0x21a4: return move(0,load(field(0),2));
    case 0x21a8: return write_field(d[0],0,false,2);
    case 0x21b4: return branch(negative);
    case 0x21b6: return object_flag(Bit::Set,2);
    case 0x21bc: return publish(literal(),2);
    case 0x21c2: return move(0,20,32);
    case 0x21c4: case 0x21c8: case 0x21cc: case 0x21d0: return add_to_word(field(3),d[0]);

    // Drain: damage one enemy, then add the same amount to the user's current life, capped
    // at its maximum (offset 4).
    case 0x21dc: return write_field(load(field(2),2),0,true,2);
    case 0x21e2: return change(1,8,false,16);
    case 0x21e4: return write_field(d[1],0,false,2);
    case 0x21e8: return object_flag(Bit::Set,2);
    case 0x21f2: return branch(negative);
    case 0x21f8: return add_to_word(field(3),d[0]);
    case 0x21fc: return move(1,load(field(),2));
    case 0x2200: return compare(d[1],load(field(3),2),16);
    case 0x2204: return branch(!carry);
    case 0x2206: return write_field(d[1],3,false,2);

    // Status techniques against one enemy. This one sets bit 3 of the enemy's status byte
    // and shows $120A.
    case 0x2212: return move(3,literal());
    case 0x2216: return move(4,3,32);

    // Bit 4 with message $120B, shown from a fixed horizontal position ($120).
    case 0x221a: return move(3,literal());
    case 0x221e: return move(4,4,32);
    case 0x2224: return field_literal(2);

    // Bit 4 with message $120B. Shared part: after a success roll at $27AA the bit is set,
    // except when $CB18 is zero, which leaves the enemy unchanged.
    case 0x222c: return move(3,literal());
    case 0x2230: return move(4,4,32);
    case 0x2236: return write_field(load(field(2),2),0,true,2);
    case 0x223c: return change(1,8,false,16);
    case 0x223e: return write_field(d[1],0,false,2);
    case 0x2242: case 0x224e: return object_flag(Bit::Set,2);
    case 0x224c: return branch(negative);
    case 0x2254: return test(load(address(),2));
    case 0x2258: return branch(zero);
    case 0x225a: return object_flag(Bit::Clear,2);
    case 0x2260: return flag(field(1),d[4],Bit::Set);
    case 0x2264: return publish(d[3],2);

    // Paralysis: on success, unless $CB18 is zero, draw a length of 1 to 3 at $2D64 and OR it
    // into the enemy's low status byte, adding bit 3 if none was set. Show $120C.
    case 0x2270: return write_field(load(field(2),2),0,true,2);
    case 0x2276: return change(1,8,false,16);
    case 0x2278: return write_field(d[1],0,false,2);
    case 0x227c: case 0x2288: return object_flag(Bit::Set,2);
    case 0x2286: return branch(negative);
    case 0x228e: return test(load(address(),2));
    case 0x2292: return branch(zero);
    case 0x2294: return object_flag(Bit::Clear,2);
    case 0x229e: return move(0,load(field(1),1),8);
    case 0x22a2: return filter(0);
    case 0x22a6: return branch(!zero);
    case 0x22a8: return register_bit(1,Bit::Set);
    case 0x22ac: return merge_byte(field(1),d[1],true);
    case 0x22b0: return publish(literal(),2);

    // Escape technique on the user: if $CB18 allows escape and the roll at $27AA succeeds,
    // show $1202 and set both the fight phase $CC00 and $DE58 to 2.
    case 0x22ba: return move(0,load(field(0),2));
    case 0x22be: return write_field(d[0],0,false,2);
    case 0x22c6: return object_flag(Bit::Set,2);
    case 0x22cc: return test(load(address(),2));
    case 0x22d0: return branch(zero);
    case 0x22d6: return branch(negative);
    case 0x22d8: case 0x22e4: return publish(literal(),2);
    case 0x22de: return publish(literal(),1);

    // Defense raise for the member named in the command record: one pass of the loop below.
    case 0x22ee: return move(4,0,32);

    // For the whole party ($C608, $C600): each success roll at $27C8 adds 20 to offset 30
    // of the record and shows $120D.
    case 0x22f2: return local_point(5);
    case 0x22f6: return move(4,load(address(),2));
    case 0x22fa: return write_field(load(r.a[5],2),0,true,2);
    case 0x22fe: return move(0,take(5,2));
    case 0x2308: return branch(negative);
    case 0x230a: return object_flag(Bit::Set,2);
    case 0x2310: return publish(literal(),2);
    case 0x2316: return adjust_field(1,false);
    case 0x231c: return repeat(4);

    // Every party member: a success roll at $27C8 sets bit 9 of the status word.
    case 0x2324: return local_point(5);
    case 0x2328: return move(4,load(address(),2));
    case 0x232c: return write_field(load(r.a[5],2),0,true,2);
    case 0x2330: return move(0,take(5,2));
    case 0x233a: return branch(negative);
    case 0x233c: return object_flag(Bit::Set,2);
    case 0x2342: return object_flag(Bit::Set,1);
    case 0x2348: return repeat(4);

    // Agility raise for the member named in the command record: one pass of the loop below.
    case 0x2350: return move(4,0,32);

    // For the whole party: each success roll adds 10 to offset 20 and shows $120E.
    case 0x2354: return local_point(5);
    case 0x2358: return move(4,load(address(),2));
    case 0x235c: return write_field(load(r.a[5],2),0,true,2);
    case 0x2360: return move(0,take(5,2));
    case 0x236a: return branch(negative);
    case 0x236c: return object_flag(Bit::Set,2);
    case 0x2372: return publish(literal(),2);
    case 0x2378: return adjust_field(1,false);
    case 0x237e: return repeat(4);

    // Healing for the member named in the command record: one pass of the loop below.
    case 0x2386: return move(4,0,32);

    // Party healing. Power 500 becomes 10,000. A living target that passes $27C8 gains it up
    // to its maximum, but status bit 15 blocks the gain. No living target: fall back ($1FEA).
    case 0x238a: return local_point(5);
    case 0x238e: return move(4,load(address(),2));
    case 0x2392: return compare(d[6],literal(),16);
    case 0x2396: return branch(!zero);
    case 0x2398: return move(6,literal());
    case 0x239c: return move(3,0,32);
    case 0x239e: return write_field(load(r.a[5],2),0,true,2);
    case 0x23a2: return move(0,take(5,2));
    case 0x23ac: case 0x23be: return branch(negative);
    case 0x23ae: return test(load(field(1),2));
    case 0x23b2: return branch(zero);
    case 0x23b4: return move(3,1,32);
    case 0x23b6: return object_flag(Bit::Set,2);
    case 0x23bc: return test(load(r.a[1],2));
    case 0x23c0: return add_to_word(field(1),d[6]);
    case 0x23c4: return move(1,load(field(1),2));
    case 0x23c8: return compare(d[1],load(field(1),2),16);
    case 0x23cc: return branch(!carry);
    case 0x23ce: return write_field(d[1],1,false,2);
    case 0x23d2: return repeat(4);
    case 0x23d6: return test(d[3]);
    case 0x23d8: return relative(zero);

    // Full refill for the member named in the command record: one pass of the loop below.
    case 0x23e0: return move(4,0,32);

    // Refill each living target that passes $27C8 (not with status bit 15). Then the user's
    // life drops to zero without a loss message and $120F is shown.
    case 0x23e4: return local_point(5);
    case 0x23e8: return move(4,load(address(),2));
    case 0x23ec: return move(3,0,32);
    case 0x23ee: return write_field(load(r.a[5],2),0,true,2);
    case 0x23f2: return move(0,take(5,2));
    case 0x23fc: case 0x240e: return branch(negative);
    case 0x23fe: return test(load(field(1),2));
    case 0x2402: return branch(zero);
    case 0x2404: return move(3,1,32);
    case 0x2406: return object_flag(Bit::Set,2);
    case 0x240c: return test(load(r.a[1],2));
    case 0x2410: return write_field(load(field(1),2),1,true,2);
    case 0x2416: return repeat(4);
    case 0x241a: return test(d[3]);
    case 0x241c: return relative(zero);
    case 0x2420: return publish(literal(),2);
    case 0x2426: return field_literal(2,3);
    case 0x242c: return mask_at(0,true,1,false);
    case 0x2432: return mask_at(0,true,1,true);

    // Clear status bit 15 of the chosen living member. A fallen target makes the user fall
    // back through $1FEA.
    case 0x243c: return write_field(load(r.a[5],2),0,true,2);
    case 0x2440: return move(0,take(5,2));
    case 0x2446: return test(load(field(1),2));
    case 0x244a: return relative(zero);
    case 0x244e: return object_flag(Bit::Set,2);
    case 0x2454: return object_flag(Bit::Clear,1);

    // Revive the chosen fallen member at full life and restart its object in the waiting
    // state. A living target makes the user fall back through $1FEA.
    case 0x245e: return write_field(load(r.a[5],2),0,true,2);
    case 0x2462: return move(0,take(5,2));
    case 0x2468: return test(load(field(1),2));
    case 0x246c: return relative(!zero);
    case 0x2470: return write_field(load(field(2),2),2,true,2);
    case 0x2476: case 0x247c: return object_flag(Bit::Set,2);
    case 0x2482: return write_field(load(field(1),2),1,true,2);
    case 0x2488: return write_field(literal(),2,false,2);

    // Power 400 against all enemies, then halve the life of each party member, never below
    // one. A party word of zero is skipped, and so are records with no life.
    case 0x2492: return move(6,literal());
    case 0x249a: return copy_object();
    case 0x24a0: return field_literal(2);
    case 0x24a6: return local_point(5);
    case 0x24aa: return move(4,load(address(),2));
    case 0x24ae: return move(0,take(5,2));
    case 0x24b0: case 0x24ba: return branch(zero);
    case 0x24b6: return move(0,load(field(1),2));
    case 0x24bc: return logical_shift(0,1,true);
    case 0x24be: return write_field(d[0],1,false,2);
    case 0x24c2: return branch(!zero);
    case 0x24c4: return adjust_at(field(1),1,false);
    case 0x24c8: return repeat(4);

    // Support effects end here. An item numbered below 23 is removed from the bag ($AEA0) and,
    // like a technique, the next command is rechecked at $F4F8. Other items skip both.
    case 0x24d0: return compare_local();
    case 0x24d6: return branch(zero);
    case 0x24d8: return move(2,load(address(),1),8);
    case 0x24dc: return compare(d[2],literal());
    case 0x24e0: return branch(!carry);
    case 0x24e2: return move(0,load(field(0),2));
    case 0x24e8: case 0x24f2: return move(1,load(field(0),2));

    // Find the item in $DE68 among the user's 16 bag bytes at $C028; $DE84 gets its place.
    case 0x24fe: return local_point(2);
    case 0x2502: return logical_shift(0,6);
    case 0x2504: return offset(2,d[0]);
    case 0x2506: return publish(literal(),2);
    case 0x250c: return move(0,15,32);
    case 0x250e: return compare(d[2],take(2,1),8);
    case 0x2510: return branch(zero);
    case 0x2512: return increment(1);
    case 0x2516: return repeat(0);

    // Techniques spend their cost from offset 6; when the rest could not pay again, $F4F8
    // resets the command. Load sound, graphics and animation data and start acting.
    case 0x251c: return compare_local();
    case 0x2522: return branch(!zero);
    case 0x2524: return move(1,0,32);
    case 0x2526: return move(1,load(address(),1),8);
    case 0x252a: return add_to_word(field(3),d[1],true);
    case 0x252e: return move(2,load(field(3),2));
    case 0x2532: return change(2,d[1],true,16);
    case 0x2534: return branch(!carry);
    case 0x2536: return move(1,load(field(0),2));
    case 0x2540: return publish(take(6,1),1);
    case 0x2544: case 0x2558: return move(0,load(r.a[6],1),8);
    case 0x2546: return filter(0);
    case 0x254e: return copy_long(take(6,4),0);
    case 0x2552: return write_field(d[5],0,false,2);
    case 0x2556: return move(0,0,32);
    case 0x255a: return write_field(d[0],0,false,2);
    case 0x255e: return copy_long(load(r.a[6],4),0);
    case 0x2562: case 0x2568: return field_literal(2);

    // Item command: the number goes to $DE68. Only items whose record at $12D74 has bit 4 work
    // in battle. Numbers below 32 use the table at $25CC, below 54 the one at $25A8.
    case 0x2570: return move(0,take(5,2));
    case 0x2572: return publish(d[0],1);
    case 0x2576: return move(2,d[0]);
    case 0x2578: return logical_shift(2,4);
    case 0x257a: return point(1);
    case 0x2580: return offset(1,d[2]);
    case 0x2582: return bit_at(1,Bit::Test);
    case 0x2586: return branch(zero);
    case 0x2588: case 0x2594: return point(2);
    case 0x258e: case 0x259a: return compare(d[0],literal(),16);
    case 0x2592: case 0x259e: return branch(carry);
    case 0x25a0: return relative(zero);

    // Equipment with a battle effect is matched by number: 54 to 57, 79, 80, 81 and 103
    // each select a technique below. Anything else has no effect.
    case 0x25a4: case 0x25ac: case 0x25b4: case 0x25bc: case 0x25c4: case 0x25cc: case 0x25d4:
        return compare(d[0],literal(),16);
    case 0x25a8: case 0x25b0: case 0x25b8: case 0x25c0: case 0x25c8: case 0x25d0: case 0x25d8:
        return relative(zero);

    // No effect: request window 104, restore the member's starting command at $F570 and play
    // the item animation.
    case 0x25dc: return publish(literal(),2);
    case 0x25e2: return move(1,load(field(0),2));
    case 0x25ec: case 0x25f2: return field_literal(2);

    // Jump through the item table: four bytes per item number from the chosen base.
    case 0x25fa: return logical_shift(0,2);
    case 0x25fc: return filter(0);

    // Item slots choose a technique and enter the technique code at $1F7C. Item 17: 39.
    case 0x263c: return move(3,39,32);

    // Item 18: technique 40.
    case 0x2642: return move(3,40,32);

    // Item 19: technique 41.
    case 0x2648: return move(3,41,32);

    // Item 20: technique 47.
    case 0x264e: return move(3,47,32);

    // Item 21: technique 44.
    case 0x2654: return move(3,44,32);

    // Item 22: technique 48.
    case 0x265a: return move(3,48,32);

    // Items 32, 54, 79 and 81: technique 40 aimed at the user.
    case 0x2660: return write_word(5,load(field(0),2));
    case 0x2664: return move(3,40,32);

    // Item 33: technique 36.
    case 0x266a: return move(3,36,32);

    // Item 34: technique 4.
    case 0x2670: return move(3,4,32);

    // Item 35: technique 38.
    case 0x2676: return move(3,38,32);

    // Item 36: technique 5.
    case 0x267c: return move(3,5,32);

    // Items 55 to 57: technique 7. Item 80: technique 31. Item 103: technique 1.
    case 0x2682: return move(3,7,32);
    case 0x2688: return move(3,31,32);
    case 0x268e: return move(3,1,32);

    // Defense: set the defending bit in the member's status word and end the action.
    case 0x2694: return local_point(3);
    case 0x2698: return move(0,load(field(0),2));
    case 0x269c: return logical_shift(0,6);
    case 0x269e: return offset(3,d[0]);
    case 0x26a0: return object_flag(Bit::Set,3);
    case 0x26a6: return publish(literal(),2);
    case 0x26ac: return object_flag(Bit::Clear);

    // Acting state: animate from $27126. Low animations rise to height $100. When the acting
    // bit clears, return to height $128 and the waiting state.
    case 0x26b4: return point(1);
    case 0x26be: return compare_field();
    case 0x26c4: return branch(!carry);
    case 0x26c6: case 0x26d4: case 0x26da: return field_literal(2);
    case 0x26cc: return object_flag();
    case 0x26d2: return branch(!zero);

    // Fallen state: keep the object hidden.
    case 0x26e2: return field_literal(1);
    default: throw std::logic_error("Unknown fighters continuation");
    }
}
} // namespace psii::timing
