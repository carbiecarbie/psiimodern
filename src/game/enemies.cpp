// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/battle.h"

namespace psii::timing {
Step Battle::enemies() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,negative=r.sr&Negative,carry=r.sr&Carry;
    switch(r.pc) {
    // Enemy technique: play its sound. Codes 2-19 jump through the 18 entries from $2CA2.
    case 0x2c8e: return publish(load(field(0),1),1);
    case 0x2c94: return move(6,U(std::int8_t(d[6])));
    case 0x2c96: return branch(negative);
    case 0x2c98: return logical_shift(6,2);
    case 0x2c9a: return keep(6,16);

    // Negative code: its magnitude is the power. Odd hits every member; even picks one member,
    // checks resistance and deals damage.
    case 0x2cea: return negate(6);
    case 0x2cec: return register_bit(6,Bit::Clear);
    case 0x2cf0: return branch(!zero);
    case 0x2cfa: return branch(negative);
    case 0x2d00: return field_literal(2);

    // Every member: mark each living one and, when it fails to resist, deal damage at D6.
    case 0x2d08: case 0x2d0e: case 0x2d36: return field_literal(2);
    case 0x2d14: return local_point(5);
    case 0x2d18: return move(4,load(address(),2));
    case 0x2d1c: return move(0,take(5,2));
    case 0x2d22: return test(load(field(1),2));
    case 0x2d26: return branch(zero);
    case 0x2d2c: return branch(negative);
    case 0x2d32: return repeat(4);

    // Stun: if the chosen member's byte 1 is already set, attack instead. Otherwise, unless
    // resisted, store 1-3 there and queue message $1221.
    case 0x2d42: return test(load(field(1),1),8);
    case 0x2d46: return relative(!zero);
    case 0x2d4e: return branch(negative);
    case 0x2d52: return write_field(d[1],1,false,1);
    case 0x2d56: return publish(literal(),2);
    case 0x2d5c: return field_literal(2);

    // Draw the stun length: 1 below 76, 2 below 153, otherwise 3.
    case 0x2d68: return move(1,1,32);
    case 0x2d6a: case 0x2d72: return compare(d[0],literal());
    case 0x2d6e: case 0x2d76: return branch(carry);
    case 0x2d70: case 0x2d78: return change(1,1,false,16);

    // Set status bit 7 (poison, message $121D) unless resisted. If already set, attack.
    case 0x2d80: return object_flag(Bit::Test,1);
    case 0x2d86: return relative(!zero);
    case 0x2d8e: return branch(negative);
    case 0x2d90: return object_flag(Bit::Set,1);
    case 0x2d96: return publish(literal(),2);
    case 0x2d9c: return field_literal(2);

    // Set status bit 6 (sleep, message $1201) unless resisted. If already set, attack.
    case 0x2da8: return object_flag(Bit::Test,1);
    case 0x2dae: return relative(!zero);
    case 0x2db6: return branch(negative);
    case 0x2db8: return object_flag(Bit::Set,1);
    case 0x2dbe: return publish(literal(),2);
    case 0x2dc4: return field_literal(2);

    // Drain: power 2, 4 or 6 for group kinds 4, 5 and others. The caster regains the damage up
    // to its maximum, shown as a recovery in the group total.
    case 0x2dd4: return branch(negative);
    case 0x2dd6: case 0x2de0: return move(1,load(address(),2));
    case 0x2dda: return test(load(field(0),2));
    case 0x2dde: case 0x2dea: case 0x2df2: case 0x2dfc: return branch(zero);
    case 0x2de4: return move(6,2,32);
    case 0x2de6: case 0x2dee: return compare(d[1],literal(),16);
    case 0x2dec: return move(6,4,32);
    case 0x2df4: return move(6,6,32);
    case 0x2dfa: return test(d[0]);
    case 0x2dfe: return add_to_word(field(3),d[0]);
    case 0x2e02: return move(1,load(field(),2));
    case 0x2e06: return compare(d[1],load(field(3),2),16);
    case 0x2e0a: return branch(!carry);
    case 0x2e0c: return write_field(d[1],3,false,2);
    case 0x2e10: return move(5,load(field(0),2));
    case 0x2e14: return register_bit(0,Bit::Set);
    case 0x2e1c: return field_literal(2);

    // Count uses in $CC92 and attack before the ninth. At nine mark everyone, queue $1219, set
    // $CC00 and $DE58 to 2, and send the party to area 65 at Y $2B0, X $50 with event $0A00.
    case 0x2e24: return increment(1);
    case 0x2e28: return compare_local();
    case 0x2e2e: return relative(carry);
    case 0x2e32: case 0x2e38: case 0x2e62: return field_literal(2);
    case 0x2e3e: return local_point(5);
    case 0x2e42: return move(4,load(address(),2));
    case 0x2e46: return move(0,take(5,2));
    case 0x2e4c: return repeat(4);
    case 0x2e50: case 0x2e5c: case 0x2e68: case 0x2e6e: case 0x2e74: case 0x2e7a:
        return publish(literal(),2);
    case 0x2e56: return publish(literal(),1);

    // Turn a member: power 90. One draw in four, no eligible member or a count of 0 or 7 hits
    // everyone. Else the slowest living, unturned member gets byte 1 = $10 + count.
    case 0x2e82: return move(6,90,32);
    case 0x2e88: return move(5,d[0]);
    case 0x2e8a: return filter(0);
    case 0x2e8e: case 0x2ece: case 0x2ed6: return relative(zero);
    case 0x2e92: return local_point(5);
    case 0x2e96: return move(4,load(address(),2));
    case 0x2e9a: return move(3,4294967295,32);
    case 0x2e9c: return move(0,take(5,2));
    case 0x2ea2: return object_flag(Bit::Clear,2);
    case 0x2ea8: return branch(zero);
    case 0x2eaa: return object_flag(Bit::Test,1);
    case 0x2eb0: return branch(!zero);
    case 0x2eb2: return compare(d[3],load(field(1),2),16);
    case 0x2eb6: return branch(carry);
    case 0x2eb8: return move(3,load(field(1),2));
    case 0x2ebc: return move(2,d[1]);
    case 0x2ebe: return repeat(4);
    case 0x2ec2: return test(d[3]);
    case 0x2ec4: return relative(negative);
    case 0x2ec8: return shift(5,8,true);
    case 0x2eca: return filter(5);
    case 0x2ed2: return compare(d[5],literal(),16);
    case 0x2eda: return move(0,d[2]);
    case 0x2ee0: return combine(5,d[5]|literal(),8);
    case 0x2ee4: return write_field(d[5],1,false,1);
    case 0x2ee8: return object_flag(Bit::Set,2);
    case 0x2eee: return write_field(d[2],0,false,2);
    case 0x2ef2: return publish(d[2],2);
    case 0x2ef6: return write_field(load(field(0),2),2,true,2);
    case 0x2efc: case 0x2f08: return field_literal(2);
    case 0x2f02: return publish(literal(),2);

    // Heal an ally of the caster's group by 20 life, up to its maximum, unless it resists.
    // The amount shows as a recovery.
    case 0x2f18: return branch(negative);
    case 0x2f1a: return move(0,20,32);
    case 0x2f1c: case 0x2f28: return move(1,load(field(1),2));
    case 0x2f20: return add(1,d[0]);
    case 0x2f22: return compare(d[1],load(field(1),2),16);
    case 0x2f26: return branch(carry);
    case 0x2f2c: return write_field(d[1],1,false,2);
    case 0x2f30: return move(5,load(field(0),2));
    case 0x2f34: return register_bit(0,Bit::Set);
    case 0x2f3c: return field_literal(2);

    // Restore an ally of the caster's group to its maximum life unless it resists.
    case 0x2f4c: return branch(negative);
    case 0x2f4e: return write_field(load(field(1),2),1,true,2);
    case 0x2f54: return field_literal(2);

    // Code 11: an ordinary blow on a chosen member.
    case 0x2f64: return field_literal(2);

    // Split: try the object slot before, then the one after; with neither free, attack. The
    // copy then rolls resistance, and a failed copy is marked to vanish.
    case 0x2f6c: case 0x2f7e: return cursor(2,r.a[0]);
    case 0x2f6e: return offset(2,U(-std::int16_t(literal())));
    case 0x2f72: return object_flag(Bit::Set);
    case 0x2f7c: return branch(zero);
    case 0x2f80: return offset(2,literal());
    case 0x2f84: return object_flag(Bit::Clear);
    case 0x2f8e: return relative(!zero);
    case 0x2f96: case 0x2f9c: return field_literal(2);

    // A slot is free when its type is zero, it is in phase 4 and lies in the enemy pool. Copy
    // the caster's object, keeping the slot's position, and its record. D0 = 0, else 1.
    case 0x2fa4: return test(load(r.a[2],2));
    case 0x2fa6: case 0x2fae: return branch(!zero);
    case 0x2fa8: return compare_field(2,2);
    case 0x2fb0: return move(0,r.a[2]);
    case 0x2fb2: return change(0,literal(),true,16);
    case 0x2fb6: return branch(carry);
    case 0x2fb8: return local_point(1);
    case 0x2fbc: return logical_shift(0,1,true);
    case 0x2fbe: return offset(1,d[0]);
    case 0x2fc0: return logical_shift(0,6,true);
    case 0x2fc2: return add(0,8);
    case 0x2fc4: return write_field(d[0],0,false,2);
    case 0x2fc8: return move(2,load(field(2),4),32);
    case 0x2fcc: case 0x2fec: case 0x2ffc: return move(0,0,32);
    case 0x2fce: case 0x2fee: return move(1,15,32);
    case 0x2fd0: return copy_long_indexed(load(indexed(0,0),4),2,0);
    case 0x2fd6: case 0x2ff6: return change(0,4,false,16);
    case 0x2fd8: case 0x2ff8: return repeat(1);
    case 0x2fdc: return long_field(d[2],2);
    case 0x2fe0: return write_field(literal(),2);
    case 0x2fe6: return write_field(literal(),2,false,2);
    case 0x2ff0: return copy_long_indexed(load(indexed(3,0),4),1,0);
    case 0x3000: return move(0,1,32);

    // Code 13: an ordinary blow on a chosen member.
    case 0x300c: return field_literal(2);

    // Empty the member's technique points (offset 6) unless resisted.
    case 0x301c: return branch(negative);
    case 0x301e: return write_field(literal(),1,false,2);
    case 0x3024: return field_literal(2);

    // Lower both attack words, offsets 26 and 28, by 20 each, not below zero. Message $1220.
    case 0x3034: return branch(negative);
    case 0x3036: return publish(literal(),2);
    case 0x303c: case 0x304a: return adjust_field(1,true);
    case 0x3042: case 0x3050: return branch(!carry);
    case 0x3044: case 0x3052: return write_field(literal(),1,false,2);
    case 0x3058: return field_literal(2);

    // Set the member's defense, offset 30, to zero. Message $121E.
    case 0x3068: return branch(negative);
    case 0x306a: return write_field(literal(),1,false,2);
    case 0x3070: return publish(literal(),2);
    case 0x3076: return field_literal(2);

    // Lower defense, offset 30, by 20, not below zero. Message $121E.
    case 0x3086: return branch(negative);
    case 0x3088: return publish(literal(),2);
    case 0x308e: return adjust_field(1,true);
    case 0x3094: return branch(!carry);
    case 0x3096: return write_field(literal(),1,false,2);
    case 0x309c: return field_literal(2);

    // Message $121F, but this lowers offset 30, the defense, by 20 exactly like $307E.
    case 0x30ac: return branch(negative);
    case 0x30ae: return publish(literal(),2);
    case 0x30b4: return adjust_field(1,true);
    case 0x30ba: return branch(!carry);
    case 0x30bc: return write_field(literal(),1,false,2);
    case 0x30c2: return field_literal(2);

    // Unless resisted, set the member's life to zero and mark the knockout, bit 5.
    case 0x30d2: return branch(negative);
    case 0x30d4: return write_field(literal(),1,false,2);
    case 0x30da: return object_flag(Bit::Set,2);
    case 0x30e0: return field_literal(2);

    // Act phase: step the table at $26118 until the turn flag clears, then wait again.
    case 0x30e8: return point(1);
    case 0x30f2: return object_flag();
    case 0x30f8: return branch(!zero);
    case 0x30fa: return field_literal(2);

    // Cast phase: step the table at $26216 until the turn flag clears, then wait again.
    case 0x3102: return point(1);
    case 0x310c: return object_flag();
    case 0x3112: return branch(!zero);
    case 0x3114: return field_literal(2);

    // Phase 4 hides a split copy until a hit lands (bit 6). A failed copy (bit 4) is removed;
    // otherwise it rejoins its group count and starts waiting.
    case 0x311c: case 0x313c: case 0x3148: return field_literal(1);
    case 0x3122: case 0x312a: return object_flag();
    case 0x3128: case 0x3130: case 0x3156: return branch(zero);
    case 0x3132: return write_word(0,literal());
    case 0x3136: case 0x315e: return field_literal(2);
    case 0x3142: return increment(-1);
    case 0x314e: case 0x3158: return local_point(1);
    case 0x3152: return test(load(field(0),2));
    case 0x315c: return adjust_word(r.a[1],false);

    // Object type 16, an enemy blow effect, with two phases.
    case 0x3166: return move(0,load(field(0),2));
    case 0x316a: return behavior_index();

    // Start: copy position, art and animation from the fighter 64 bytes before. Restart the
    // frames at one update each and move to phase 1.
    case 0x317a: return field_literal(1);
    case 0x3180: case 0x3186: case 0x318c: return copy_object();
    case 0x3192: return copy_long(load(field(0),4),0);
    case 0x3198: case 0x319e: case 0x31a4: case 0x31aa: return field_literal(2);

    // Each update steps the enemy blow table at $26314.
    case 0x31b0: return point(1);

    // Object type 17, an enemy technique effect, with two phases.
    case 0x31bc: return move(0,load(field(0),2));
    case 0x31c0: return behavior_index();

    // Start: copy from the fighter 64 bytes before. Its byte 3 bit 1, left by a split, selects
    // the next animation and is cleared. Restart at one update per frame.
    case 0x31d0: return field_literal(1);
    case 0x31d6: case 0x31dc: case 0x31e2: return copy_object();
    case 0x31e8: return object_flag(Bit::Clear);
    case 0x31ee: return branch(zero);
    case 0x31f0: return adjust_word(field(0),false);
    case 0x31f4: return copy_long(load(field(0),4),0);
    case 0x31fa: case 0x3200: case 0x3206: case 0x320c: return field_literal(2);

    // Each update steps the technique table at $26414.
    case 0x3212: return point(1);

    // Object type 18, a technique spark, with two phases.
    case 0x321e: return move(0,load(field(0),2));
    case 0x3222: return behavior_index();

    // Start: display byte 16, restart the frames, phase 1.
    case 0x3232: return field_literal(1);
    case 0x3238: case 0x323e: return field_literal(2);

    // Each update steps the technique table at $26414.
    case 0x3244: return point(1);

    // Object type 19, a blow spark, with two phases.
    case 0x3250: return move(0,load(field(0),2));
    case 0x3254: return behavior_index();

    // Start: display byte 16, restart the frames, phase 1.
    case 0x3264: return field_literal(1);
    case 0x326a: case 0x3270: return field_literal(2);

    // Each update steps the blow table at $26314.
    case 0x3276: return point(1);

    // Shared animation step. When the countdown at 38 runs out, reload it from 40 and read the
    // list's next byte. A byte n shows frame n - 1; zero hides the object.
    case 0x3282: return adjust_word(field(0));
    case 0x3286: return branch(!negative);
    case 0x3288: return copy_object();
    case 0x328e: return move(1,load(field(0),2));
    case 0x3292: return cursor(2,r.a[1]);
    case 0x3294: return add(1,d[1]);
    case 0x3296: return offset(2,d[1]);
    case 0x3298: return offset(1,load(r.a[2],2));
    case 0x329a: return move(1,0,32);
    case 0x329c: return move(1,load(r.a[1],1),8);
    case 0x329e: return offset(1,load(field(0),2));
    case 0x32a2: return adjust_word(field(0),false);
    case 0x32a6: return move(0,0,32);
    case 0x32a8: return move(0,load(r.a[1],1),8);
    case 0x32aa: return branch(negative);
    case 0x32ac: return object_flag(Bit::Set);
    case 0x32b2: return change(0,1,true,16);
    case 0x32b4: return branch(carry);
    case 0x32b6: return object_flag(Bit::Clear);
    case 0x32bc: return write_field(d[0],0,false,2);

    // $FF closes a turn (bit 0 of byte 3, $CC06 down) or loops from the list's first byte if
    // that is not negative. $FE removes the object and lowers $CC06.
    case 0x32c2: case 0x32ee: case 0x3300: return compare(d[0],literal());
    case 0x32c6: case 0x32f2: return branch(!zero);
    case 0x32c8: return field_literal(2);
    case 0x32ce: return object_flag();
    case 0x32d4: return branch(zero);
    case 0x32d6: case 0x32fa: return increment(-1);
    case 0x32da: return object_flag(Bit::Clear);
    case 0x32e2: return test(d[1],8);
    case 0x32e4: return branch(negative);
    case 0x32e6: return adjust_word(field(0),false);
    case 0x32ea: return move(0,d[1]);
    case 0x32f4: return field_literal(1);
    case 0x3304: return relative(!zero);

    // $FD lands the hit on the target at offset 44: mark it, play $B3, start a 48-update timer
    // and, once per command, queue the status windows and any message in $CC0C.
    case 0x3308: return local_point(2);
    case 0x330c: return move(0,load(field(0),2));
    case 0x3310: return logical_shift(0,7);
    case 0x3312: return offset(2,d[0]);
    case 0x3314: return test(load(r.a[2],2));
    case 0x3316: case 0x331e: case 0x3342: case 0x3348: case 0x337c: return branch(zero);
    case 0x3318: return object_flag(Bit::Test,2);
    case 0x3320: return object_flag(Bit::Set,2);
    case 0x3326: case 0x3350: return branch(!zero);
    case 0x3328: return publish(literal(),1);
    case 0x332e: return write_field(literal(),2,false,2);
    case 0x3334: return increment(1);
    case 0x3338: return local_point(1);
    case 0x333c: case 0x3378: return move(0,load(address(),2));
    case 0x3340: return branch(negative);
    case 0x3344: return compare(d[0],literal(),16);
    case 0x334a: case 0x3352: return move(1,literal());
    case 0x334e: return change(0,1,true,16);
    case 0x3356: return append(1,d[1],2);
    case 0x3358: case 0x335e: case 0x336c: return append(1,immediate(),4);
    case 0x3364: return compare_local();
    case 0x336a: return branch(!carry);
    case 0x3372: case 0x3386: return publish(literal(),2);
    case 0x337e: return append(1,literal(),2);
    case 0x3382: return publish(d[0],2);

    // $FC: a target in the user's group gets a hit effect. Then target the next slot.
    case 0x338e: return compare(d[0],literal());
    case 0x3392: case 0x33ac: return branch(!zero);
    case 0x3394: return local_point(2);
    case 0x3398: return move(0,load(field(0),2));
    case 0x339c: return logical_shift(0,7);
    case 0x339e: return offset(2,d[0]);
    case 0x33a0: return test(load(r.a[2],2));
    case 0x33a2: return branch(zero);
    case 0x33a4: return move(0,load(field(2),2));
    case 0x33a8: return compare(d[0],load(field(0),2),16);
    case 0x33b2: return field_literal(2,3);
    case 0x33b8: return adjust_word(field(0),false);

    // $FB: a hit effect on each marked fighter from the target on, 8 or 16 for technique 52.
    // Animations 43 and 44 instead send one effect to X $120 aimed at slot 8.
    case 0x33be: return compare(d[0],literal());
    case 0x33c2: case 0x33e4: case 0x340a: return branch(!zero);
    case 0x33c4: case 0x33f8: return move(0,load(field(0),2));
    case 0x33c8: case 0x3400: case 0x3406: return compare(d[0],literal(),16);
    case 0x33cc: return branch(!carry);
    case 0x33ce: return move(0,0,32);
    case 0x33d0: return write_field(d[0],0,false,2);
    case 0x33d4: return local_point(2);
    case 0x33d8: return logical_shift(0,7);
    case 0x33da: return offset(2,d[0]);
    case 0x33dc: return move(2,7,32);
    case 0x33de: return compare_panel_key();
    case 0x33e6: return move(2,15,32);
    case 0x33e8: return test(load(r.a[2],2));
    case 0x33ea: case 0x33f2: case 0x3404: return branch(zero);
    case 0x33ec: return object_flag(Bit::Test,2);
    case 0x33fc: return filter(0);
    case 0x340c: case 0x3412: return field_literal(2,3);
    case 0x341a: return adjust_word(field(0),false);
    case 0x341e: return offset(2,literal());
    case 0x3422: return repeat(2);

    // $FA: from the target, the first of five fighters with a nonzero count at offset 50 uses
    // one and gets an effect. With none left, target slot 8.
    case 0x3428: return compare(d[0],literal());
    case 0x342c: return branch(!zero);
    case 0x342e: return local_point(2);
    case 0x3432: return move(0,load(field(0),2));
    case 0x3436: return logical_shift(0,7);
    case 0x3438: return offset(2,d[0]);
    case 0x343a: return move(2,4,32);
    case 0x343c: return test(load(r.a[2],2));
    case 0x343e: case 0x3444: return branch(zero);
    case 0x3440: return test(load(field(2),2));
    case 0x3446: return adjust_at(field(2),1,true);
    case 0x344e: return adjust_word(field(0),false);
    case 0x3452: return offset(2,literal());
    case 0x3456: return repeat(2);
    case 0x345a: return field_literal(2);

    // $F9: an effect on each marked fighter. Its X column and the user's animation choose the
    // effect's animation from the 7-column table at $34EE.
    case 0x3462: return compare(d[0],literal());
    case 0x3466: return relative(!zero);
    case 0x346a: case 0x34ca: return move(0,load(field(0),2));
    case 0x346e: case 0x349a: case 0x34a2: case 0x34aa: case 0x34b2: case 0x34ba: case 0x34c2:
        return compare(d[0],literal(),16);
    case 0x3472: return branch(!carry);
    case 0x3474: return move(0,0,32);
    case 0x3476: return write_field(d[0],0,false,2);
    case 0x347a: return local_point(2);
    case 0x347e: return logical_shift(0,7);
    case 0x3480: return offset(2,d[0]);
    case 0x3482: return move(2,7,32);
    case 0x3484: return test(load(r.a[2],2));
    case 0x3486: case 0x348e: case 0x34a6: case 0x34ae: case 0x34b6: case 0x34be: case 0x34c6:
        return branch(zero);
    case 0x3488: return object_flag(Bit::Test,2);
    case 0x3494: return move(1,0,32);
    case 0x3496: return move(0,load(field(2),2));
    case 0x349e: return branch(carry);
    case 0x34a0: case 0x34a8: case 0x34b0: case 0x34b8: case 0x34c0: case 0x34c8:
        return change(1,1,false,16);
    case 0x34ce: return filter(0);
    case 0x34d2: return product(0,literal());
    case 0x34d6: return add(0,d[1]);
    case 0x34d8: return move(0,lookup(0),8);
    case 0x34dc: return write_field(d[0],3,false,2);
    case 0x34e0: return adjust_word(field(0),false);
    case 0x34e4: return offset(2,literal());
    case 0x34e8: return repeat(2);

    // $F8 lands the hit on eight targets in turn, starting at offset 44.
    case 0x350a: return compare(d[0],literal());
    case 0x350e: return branch(!zero);
    case 0x3510: return move(2,7,32);
    case 0x3516: return adjust_word(field(0),false);
    case 0x351a: return repeat(2);

    // $F7: a type 18 spark in a free effect record at $EC00, animated by the list's next byte
    // and placed from the fighter 64 bytes before.
    case 0x3520: return compare(d[0],literal());
    case 0x3524: return branch(!zero);
    case 0x3526: return local_point(3);
    case 0x352a: return move(1,15,32);
    case 0x352c: return test(load(r.a[3],2));
    case 0x352e: return branch(zero);
    case 0x3530: return offset(3,literal());
    case 0x3534: return repeat(1);
    case 0x353a: return adjust_word(field(0),false);
    case 0x353e: return move(0,0,32);
    case 0x3540: return move(0,load(field(1),1),8);
    case 0x3544: case 0x3560: return write_field(d[0],3,false,2);
    case 0x3548: return write_word(3,literal());
    case 0x354c: case 0x3564: return write_field(load(field(0),2),3,true,2);
    case 0x3552: return copy_long(load(field(0),4),3);
    case 0x3558: return move(0,load(field(0),2));
    case 0x355c: return add(0,load(field(0),2));
    case 0x356a: case 0x3570: return field_literal(2,3);
    case 0x3576: return increment(1);

    // $F6: a type 19 spark at X $A0 + 0-248, Y $B0 + 0-56, both in steps of 8, animation 127.
    case 0x357c: return compare(d[0],literal());
    case 0x3580: return branch(!zero);
    case 0x3582: return local_point(3);
    case 0x3586: return move(1,15,32);
    case 0x3588: return test(load(r.a[3],2));
    case 0x358a: return branch(zero);
    case 0x358c: return offset(3,literal());
    case 0x3590: return repeat(1);
    case 0x3596: return write_word(3,literal());
    case 0x359a: return write_field(load(field(0),2),3,true,2);
    case 0x35a0: return copy_long(load(field(0),4),3);
    case 0x35a6: case 0x35cc: case 0x35d2: return field_literal(2,3);
    case 0x35b0: case 0x35c0: return filter(0);
    case 0x35b4: case 0x35c4: return change(0,literal(),false,16);
    case 0x35b8: case 0x35c8: return write_field(d[0],3,false,2);
    case 0x35d8: return increment(1);

    // Other negative bytes start the second half (offset 64) with the negated byte, X plus
    // offset 28, Y $C8 and the same target. Play the sound saved in $F642.
    case 0x35de: return negate(0,8);
    case 0x35e0: case 0x35ec: return write_field(d[0],0,false,2);
    case 0x35e4: return move(0,load(field(0),2));
    case 0x35e8: return add(0,load(field(0),2));
    case 0x35f0: case 0x35f6: case 0x3604: case 0x3610: return field_literal(2);
    case 0x35fc: return object_flag();
    case 0x3602: return branch(zero);
    case 0x360a: return copy_object();
    case 0x3616: return increment(1);
    case 0x361a: return copy_local(1);

    // Spawn a hit effect in a free record of the 16 at $EC00, 24 left of fighter A2 at Y $C8.
    // Members (type below 15) get type 11 with their weapon art, enemies type 18.
    case 0x3622: return local_point(3);
    case 0x3626: return move(1,15,32);
    case 0x3628: return test(load(r.a[3],2));
    case 0x362a: case 0x3666: case 0x369e: case 0x36a4: return branch(zero);
    case 0x362c: return offset(3,literal());
    case 0x3630: return repeat(1);
    case 0x3636: case 0x368c: return write_word(3,literal());
    case 0x363a: return move(0,load(field(2),2));
    case 0x363e: return change(0,literal(),true,16);
    case 0x3642: case 0x3676: case 0x36b0: return write_field(d[0],3,false,2);
    case 0x3646: case 0x365a: case 0x3668: case 0x3680: case 0x36ba: case 0x36c0:
        return field_literal(2,3);
    case 0x364c: case 0x3690: return write_field(load(field(0),2),3,true,2);
    case 0x3652: return compare_field();
    case 0x3658: return branch(!carry);
    case 0x3660: return object_flag();
    case 0x366e: case 0x3696: return move(0,load(field(0),2));
    case 0x3672: return filter(0);
    case 0x367a: case 0x36b4: return copy_long(load(field(0),4),3);
    case 0x3686: case 0x36c6: return increment(1);
    case 0x369a: case 0x36a0: case 0x36a6: return compare(d[0],literal(),16);
    case 0x36aa: return branch(!zero);
    case 0x36ac: return move(0,literal());
    default: throw std::logic_error("Unknown enemies continuation");
    }
}
} // namespace psii::timing
