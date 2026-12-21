// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/battle.h"
#include "game/strike_rules.h"

namespace psii::timing {
namespace {
// Address registers keep the same roles throughout a blow. Data registers
// change roles as each calculation hands its result to the next.
constexpr unsigned attacker=3, target=1, target_sprite=2;
constexpr unsigned hit_limit=2, damage=0;
constexpr unsigned slot=1, displacement=0, enemy_group=5;

// The rule computes the value. These shifts expose the old register
// during the refill and the internal clocks, then update flags and data
// together. A word result must leave the upper half untouched.
Step finish_shift(Battle& b,unsigned reg,U result,unsigned width,unsigned count,bool carry) {
    b.next(true);
    b.clocks((width==32?4:2)+2*count);
    b.flags(result,width,carry,false,true);
    b.assign(reg,result,width);
    return {};
}

// A word mask refills the queue between publishing flags and writing
// the result. This order differs from the long mask used for damage.
Step finish_mask(Battle& b,unsigned reg,W value) {
    b.flags(value,16);
    b.next();
    b.assign(reg,value);
    return {};
}
}

// Member records occupy 64 bytes and their fighter objects 128. Keep
// the member number while the offset doubles. Even a fallen member
// returns both pointers, but only a living member gets the target mark.
Step Battle::member_target() {
    switch(r.pc) {
    case 0x26ec: return local_point(target);
    case 0x26f0: return move(slot,r.d[displacement]);
    case 0x26f2: return logical_shift(displacement,6);
    case 0x26f4: return offset(target,r.d[displacement]);
    case 0x26f6: return local_point(target_sprite);
    case 0x26fa: return add(displacement,r.d[displacement]);
    case 0x26fc: return offset(target_sprite,r.d[displacement]);
    case 0x26fe: return test(load(field(target),2));
    case 0x2702: return branch(r.sr&Zero);
    case 0x2704: return object_flag(Bit::Set,target_sprite);
    case 0x270a: return finish();
    default: throw std::logic_error("Unknown member target step");
    }
}

Step Battle::enemy_target() {
    switch(r.pc) {
    // Choose the group once. Only the draw repeats when the slot is
    // empty or the fighter belongs to the other group.
    case 0x270c: return local_call();
    case 0x270e: return call();
    case 0x2712: return filter(displacement); // One of eight slots.
    case 0x2716: return local_point(target);
    case 0x271a: return move(slot,r.d[displacement]);
    case 0x271c: return logical_shift(displacement,6);
    case 0x271e: return offset(target,r.d[displacement]);
    case 0x2720: return test(load(field(target),2));
    case 0x2724: return branch(r.sr&Zero);

    // Only a living candidate needs the second pointer and group test.
    case 0x2726: return local_point(target_sprite);
    case 0x272a: return add(displacement,r.d[displacement]);
    case 0x272c: return offset(target_sprite,r.d[displacement]);
    case 0x272e: return compare(r.d[enemy_group],load(field(target_sprite),2),16);
    case 0x2732: return branch(!(r.sr&Zero));
    case 0x2734: return finish();
    default: throw std::logic_error("Unknown enemy target step");
    }
}

Step Battle::choose_group() {
    constexpr unsigned command=5, count=0;
    switch(r.pc) {
    // The command selects one of two counts stored as size minus one.
    // Zero means one enemy. Only a negative count changes the choice.
    case 0x2736: case 0x273e: return move(count,load(address(),2));
    case 0x273a: return move(enemy_group,load(r.a[command],2));
    case 0x273c: return branch(r.sr&Zero);
    case 0x2742: return test(r.d[count]);
    case 0x2744: return branch(!(r.sr&Negative));

    // Read the command again on fallback. Group one has marker zero.
    // Switching away from group one needs the marker from $CB02.
    case 0x2746: return move(enemy_group,0,32);
    case 0x2748: return test(load(r.a[command],2));
    case 0x274a: return branch(!(r.sr&Zero));
    case 0x274c: return move(enemy_group,load(address(),2));

    // The message always receives the first kind before a possible
    // second write. An interrupt can see that intermediate value.
    case 0x2750: case 0x275a: return copy_local();
    case 0x2756: return test(r.d[enemy_group]);
    case 0x2758: return branch(r.sr&Zero);
    case 0x2760: return finish();
    default: throw std::logic_error("Unknown group choice step");
    }
}

// Choose an inclusive limit out of 255. Each return yields at an interrupt
// boundary. Resume from the saved comparison flags, even if the records
// have changed in the meantime.
Step Battle::physical_accuracy() {
    constexpr unsigned ratio=0;
    switch(r.pc) {
    // (Dexterity * 256) / agility. Only the low word survives the shift.
    // The normal division timing also handles the zero-agility restart.
    case 0x2762: return move(ratio,0,32);
    case 0x2764: return move(ratio,load(field(attacker),2));
    case 0x2768: {
        const W dexterity=r.d[ratio];
        return finish_shift(*this,ratio,strike::dexterity_score(dexterity),16,8,dexterity&0x100);
    }
    case 0x276a: return divide(ratio,load(field(target),2));

    // The cartridge reads still take place at their original times.
    // A provisional limit is visible before each promotion test.
    case 0x276e: literal();return move(hit_limit,strike::low.last_hit);
    case 0x2772: literal();return compare(r.d[ratio],strike::normal.minimum_ratio,16);
    case 0x2778: literal();return move(hit_limit,strike::normal.last_hit);
    case 0x277c: literal();return compare(r.d[ratio],strike::high.minimum_ratio,16);
    case 0x2782: literal();return move(hit_limit,strike::high.last_hit);
    case 0x2776: case 0x2780: {
        const bool below_cutoff=r.sr&Carry;
        return branch(below_cutoff);
    }

    // Attacker status bit 4 halves the chosen limit, rounding down.
    case 0x2786: return object_flag(Bit::Test,attacker);
    case 0x278c: return branch(r.sr&Zero);
    case 0x278e: {
        const W limit=r.d[hit_limit];
        return finish_shift(*this,hit_limit,strike::penalized(limit),16,1,limit&1);
    }
    default: throw std::logic_error("Unknown physical accuracy step");
    }
}

Step Battle::roll_to_hit() {
    constexpr unsigned roll=0;
    switch(r.pc) {
    // A refused technique arrives here with limit zero. It skips the
    // draw entirely. Every other attempt consumes exactly one draw.
    case 0x2790: return test(r.d[hit_limit]);
    case 0x2792: return branch(r.sr&Zero);
    case 0x2794: return call();
    case 0x2798: literal();return finish_mask(*this,roll,strike::hit_roll(r.d[roll]));
    case 0x279c: {
        const W limit=r.d[hit_limit], drawn=r.d[roll];
        const W difference=limit-drawn;
        const bool missed=!strike::within_limit(drawn,limit);
        // The comparison latches a miss in carry. Preserve signed overflow
        // and the sign of the difference even on an interior resume.
        flags(difference,16,missed,(limit^drawn)&(limit^difference)&0x8000);
        return next();
    }
    case 0x279e: return branch(!(r.sr&Carry));
    // A miss sets the sprite marker and returns a negative result.
    case 0x27a0: return object_flag(Bit::Set,target_sprite);
    case 0x27a6: return move(roll,U(-1),32);
    case 0x27a8: return finish();
    default: throw std::logic_error("Unknown hit roll step");
    }
}

Step Battle::technique_target() {
    constexpr unsigned power=6, types=1;
    switch(r.pc) {
    // A fight with no escape chance forbids power 500 even if the
    // target's type would match. Skip the type reads on this refusal.
    case 0x27aa: return test(load(address(),2));
    case 0x27ae: {
        const bool escape_possible=!(r.sr&Zero);
        return branch(escape_possible);
    }
    case 0x27b0: return compare(r.d[power],literal(),16);
    case 0x27b4: return branch(r.sr&Zero);

    // At least one bit in the technique's type mask must match the
    // target's byte. Resume with the saved mask, then the saved flags.
    case 0x27b6: return move(types,load(address(),1),8);
    case 0x27ba: {
        const B target_types=load(field(target),1);
        return combine(types,r.d[types]&target_types,8);
    }
    case 0x27be: return branch(!(r.sr&Zero));

    // Queue the refusal message before clearing the entire limit.
    // A zero limit will suppress the draw at $2790.
    case 0x27c0: return publish(literal(),2);
    case 0x27c6: return move(hit_limit,0,32);
    default: throw std::logic_error("Unknown technique target step");
    }
}

Step Battle::technique_accuracy() {
    // Some effects enter here directly, bypassing the target check.
    // Caster status bit 3 halves the low word, rounding down. Even an
    // eligible effect can reach the shared roll with a zero limit.
    switch(r.pc) {
    case 0x27c8: return object_flag(Bit::Test,attacker);
    case 0x27ce: return branch(r.sr&Zero);
    case 0x27d0: {
        const W limit=r.d[hit_limit];
        return finish_shift(*this,hit_limit,strike::penalized(limit),16,1,limit&1);
    }
    case 0x27d2: return branch(true);
    default: throw std::logic_error("Unknown technique accuracy step");
    }
}

Step Battle::physical_damage() {
    constexpr unsigned defense=1;
    switch(r.pc) {
    // A fresh draw is required even if the hit roll was certain.
    case 0x27d4: return call();
    case 0x27d8: immediate();return combine(damage,strike::variation(r.d[damage]),32);
    case 0x27de: literal();return change(damage,strike::attack_bonus,false,16);
    case 0x27e2: return add(damage,load(field(attacker),2));
    case 0x27e6: {
        const U total=r.d[damage];
        return finish_shift(*this,damage,strike::scaled_attack(total),32,8,total&0x01000000);
    }

    // Divide by the low word of (5 * defense + 100). A wrapped zero
    // takes the same exception as zero agility. Preserve the remainder.
    case 0x27e8: return move(defense,load(field(target),2));
    case 0x27ec: literal();return product(defense,strike::defense_weight);
    case 0x27f0: literal();return add(defense,strike::defense_base);
    case 0x27f4: return divide(damage,W(r.d[defense]));
    default: throw std::logic_error("Unknown physical damage step");
    }
}

Step Battle::weapon_damage() {
    constexpr unsigned weapon_id=3, item_offset=1, item_record=4, power=1;
    switch(r.pc) {
    // Ignore the equipped bit and locate the 16-byte item record.
    case 0x27f6: return move(item_offset,r.d[weapon_id]);
    case 0x27f8: literal();return finish_mask(*this,item_offset,strike::weapon_number(r.d[item_offset]));
    case 0x27fc: return logical_shift(item_offset,4);
    case 0x27fe: return point(item_record);
    case 0x2804: return offset(item_record,r.d[item_offset]);

    // Multiply the quotient by (weapon power + 2). The final shift
    // divides only the low word by 256, leaving the high word intact.
    case 0x2806: return move(power,0,32);
    case 0x2808: return move(power,load(r.a[item_record],1),8);
    case 0x280a: return change(power,strike::power_bonus,false,16);
    case 0x280c: return product(damage,r.d[power]);
    case 0x280e: {
        const W product=r.d[damage];
        return finish_shift(*this,damage,strike::life_loss(product),16,8,product&0x80);
    }
    default: throw std::logic_error("Unknown weapon damage step");
    }
}

Step Battle::apply_damage() {
    constexpr unsigned reward=1;
    switch(r.pc) {
    // Physical blows and both technique formulas subtract life here.
    // Preserve the first write even on overkill. Only a survivor skips
    // the second write and the defeat rewards.
    case 0x2810: return stat_change(field(target),true);
    case 0x2814: {
        const bool survived=!(r.sr&(Carry|Zero));
        return branch(survived);
    }
    case 0x2816: return write_field(literal(),target,false,2);
    case 0x281c: return object_flag(Bit::Set,target_sprite);

    // Add experience, then mesetas, to the two battle pools. Zero-extend
    // the enemy's 16-bit awards before the 32-bit additions.
    case 0x2822: return move(reward,0,32);
    case 0x2824: case 0x282c: return move(reward,load(field(target),2));
    case 0x2828: case 0x2830: return add_long(address(),r.d[reward]);
    case 0x2834: return finish();
    default: throw std::logic_error("Unknown damage application step");
    }
}

Step Battle::technique_damage() {
    constexpr unsigned power=6;
    const auto scale=r.pc<0x284c ? strike::wide : strike::steady;
    // The saved PC identifies the range even after an interruption.
    // Fetch the operands on schedule. Only the first step draws a number.
    switch(r.pc) {
    case 0x2836: case 0x284c: return call();
    case 0x283a: case 0x2850:
        immediate();
        return combine(damage,scale.bonus(r.d[damage]),32);
    case 0x2840: case 0x2856:
        literal();
        return change(damage,scale.minimum,false,16);
    case 0x2844: case 0x285a: return product(damage,r.d[power]);
    case 0x2846: case 0x285c:
        literal();
        return divide(damage,scale.hundred_percent);
    case 0x284a: case 0x2860: return branch(true); // Apply the loss at $2810.
    default: throw std::logic_error("Unknown technique damage step");
    }
}

Step Battle::living_in_group() {
    constexpr unsigned remaining=1;
    switch(r.pc) {
    // Between strikes, keep the current target on the stack. This
    // search starts at the first life word and uses no random numbers.
    case 0x2862: return prepend_long(r.a[target],r.ssp);
    case 0x2864: return prepend_long(r.a[target_sprite],r.ssp);
    case 0x2866: return local_point(target);
    case 0x286a: return local_point(target_sprite);
    case 0x286e: return move(remaining,4,32);

    // Only the five fighting positions count. A match leaves the
    // countdown at 4 through 0. A dead enemy skips the group read.
    case 0x2870: return test(load(r.a[target],2));
    case 0x2872: return branch(r.sr&Zero);
    case 0x2874: return compare(r.d[enemy_group],load(field(target_sprite),2),16);
    case 0x2878: return branch(r.sr&Zero);
    case 0x287a: return offset(target,literal());
    case 0x287e: return offset(target_sprite,literal());
    case 0x2882: return repeat(remaining);
    case 0x2886: return move(remaining,U(-1),32);

    // The caller decides whether to strike again from the saved zero
    // flag. Restoring the two pointers must leave that flag alone.
    case 0x2888: return cursor(target_sprite,pop(4));
    case 0x288a: return cursor(target,pop(4));
    case 0x288c: return finish();
    default: throw std::logic_error("Unknown group search step");
    }
}

Step Battle::group_total() {
    constexpr unsigned amount=0;
    switch(r.pc) {
    // Add the whole low word, including the recovery marker in bit 14.
    // The caller supplies the marker. Do not reinterpret it as a sign.
    case 0x288e: return test(r.d[enemy_group]);
    case 0x2890: return branch(!(r.sr&Zero));
    case 0x2892: return add_to_word(address(),r.d[amount]); // First group.
    case 0x2898: return add_to_word(address(),r.d[amount]); // Second group.
    case 0x2896: case 0x289c: return finish();
    default: throw std::logic_error("Unknown group total step");
    }
}

Step Battle::strikes() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,negative=r.sr&Negative,carry=r.sr&Carry;
    switch(r.pc) {
    // Object type 11, a weapon effect: the phase word at offset 34 selects start or animate.
    case 0x289e: return move(0,load(field(0),2));
    case 0x28a2: return behavior_index();

    // Start: display byte 16, or 48 when $CC0E is set and the animation is below 47, not 36.
    // Restart the frames and move to phase 1.
    case 0x28b2: case 0x28d4: return field_literal(1);
    case 0x28b8: return test(load(address(),2));
    case 0x28bc: case 0x28c6: return branch(zero);
    case 0x28be: return move(1,load(field(0),2));
    case 0x28c2: case 0x28c8: case 0x28ce: return compare(d[1],literal(),16);
    case 0x28cc: return branch(carry);
    case 0x28d2: return branch(!carry);
    case 0x28da: case 0x28e0: return field_literal(2);

    // Each update steps the weapon animation table at $27364.
    case 0x28e6: return point(1);

    // Object type 12, a close weapon effect, with the same two phases.
    case 0x28f2: return move(0,load(field(0),2));
    case 0x28f6: return behavior_index();

    // Start: display byte 48, one update per frame, restart the frames and move to phase 1.
    case 0x2906: return field_literal(1);
    case 0x290c: case 0x2912: case 0x2918: return field_literal(2);

    // Each update steps the weapon animation table at $27364.
    case 0x291e: return point(1);

    // Object type 13, a technique effect, with two phases.
    case 0x292a: return move(0,load(field(0),2));
    case 0x292e: return behavior_index();

    // Start: display byte 16, one update per frame, restart the frames and move to phase 1.
    case 0x293e: return field_literal(1);
    case 0x2944: case 0x294a: case 0x2950: return field_literal(2);

    // Each update steps the technique animation table at $27226.
    case 0x2956: return point(1);

    // Object type 15, an enemy fighter. Its phase word selects start, wait, act, cast or the
    // held phase through the five jumps at $2970.
    case 0x2964: return move(0,load(field(0),2));
    case 0x2968: return behavior_index();

    // Start: keep the position from offsets 10 and 14 in 12 and 16, display byte 16, phase 1.
    case 0x2984: return field_literal(1);
    case 0x298a: case 0x2990: return copy_object();
    case 0x2996: case 0x299c: return field_literal(2);

    // Wait phase. While a hit's timer at offset 48 runs the enemy blinks. At the end a defeated
    // one leaves its group count, plays $D4 and moves to phase 4; either way $CC06 drops.
    case 0x29a4: return local_point(3);
    case 0x29a8: return move(0,r.a[0]);
    case 0x29aa: return change(0,literal(),true,16);
    case 0x29ae: return logical_shift(0,1,true);
    case 0x29b0: return offset(3,d[0]);
    case 0x29b2: return move(0,load(r.a[3],2));
    case 0x29b4: case 0x29ca: case 0x2a1c: return object_flag();
    case 0x29ba: return relative(zero);
    case 0x29be: case 0x29fa: case 0x2a32: return field_literal(1);
    case 0x29c4: return adjust_word(field(0));
    case 0x29c8: return branch(!negative);
    case 0x29d0: case 0x29da: return branch(zero);
    case 0x29d2: case 0x29dc: return local_point(1);
    case 0x29d6: return test(load(field(0),2));
    case 0x29e0: return adjust_at(r.a[1],1,true);
    case 0x29e2: return write_word(0,literal());
    case 0x29e6: return field_literal(2);
    case 0x29ec: case 0x29f6: return mask_at(3,false,2,false);
    case 0x29f0: return publish(literal(),1);
    case 0x2a00: return increment(-1);
    case 0x2a06: return register_bit(0,Bit::Test);
    case 0x2a0a: case 0x2a10: case 0x2a22: return branch(!zero);
    case 0x2a0c: case 0x2a28: return filter(0);
    case 0x2a12: return point(1);
    case 0x2a24: return move(0,load(field(0),2));
    case 0x2a2c: return compare(d[0],literal(),16);
    case 0x2a30: return branch(!carry);

    // No hit pending: idle until the turn flag (byte 3 bit 0), frozen while stunned. On the
    // turn a stun count (status low three bits) drops by one and the turn is lost.
    case 0x2a3a: return object_flag();
    case 0x2a40: case 0x2a46: case 0x2a4c: return branch(!zero);
    case 0x2a42: return register_bit(0,Bit::Test);
    case 0x2a48: case 0x2a64: return filter(0);
    case 0x2a4e: return point(1);
    case 0x2a58: return publish(literal(),1);
    case 0x2a5e: case 0x2a6e: return publish(literal(),2);
    case 0x2a68: return branch(zero);
    case 0x2a6a: return adjust(field(),1,true,true);
    case 0x2a74: return object_flag(Bit::Clear);

    // Choose: a technique code at record offset 37 is used when the rate at 38 is 255 or beats
    // a draw. Otherwise pick a member, take the attack pose and play the attack sound.
    case 0x2a7c: return move(6,load(field(),1),8);
    case 0x2a80: return branch(zero);
    case 0x2a82: return move(2,load(field(),1),8);
    case 0x2a86: return compare(d[2],literal());
    case 0x2a8a: return relative(zero);
    case 0x2a92: return compare(d[2],d[0]);
    case 0x2a94: return relative(!carry && !zero);
    case 0x2a9c: return field_literal(2);
    case 0x2aa2: return publish(load(field(0),1),1);

    // Blow: (draw 0-63 + 68 + attack) x 256 / (5 x defense + 100) x attack / 256 (16 bits).
    // Target bits 0-1 halve it; user bit 4 misses half the time; zero always misses.
    case 0x2aac: return keep(0,32);
    case 0x2ab2: return change(0,literal(),false,16);
    case 0x2ab6: return add(0,load(field(3),2));
    case 0x2aba: return logical_shift(0,8,false,32);
    case 0x2abc: return move(1,load(field(1),2));
    case 0x2ac0: return product(1,literal());
    case 0x2ac4: return add(1,literal());
    case 0x2ac8: return divide(0,W(d[1]));
    case 0x2aca: return move(1,load(field(),2));
    case 0x2ace: return product(0,d[1]);
    case 0x2ad0: return logical_shift(0,8,true);
    case 0x2ad2: case 0x2ae2: case 0x2af8: return branch(zero);
    case 0x2ad4: case 0x2adc: return object_flag(Bit::Test,1);
    case 0x2ada: case 0x2ae6: return branch(!zero);
    case 0x2ae4: return logical_shift(0,1,true);
    case 0x2ae8: return move(0,0,32);
    case 0x2aea: case 0x2b18: return object_flag(Bit::Set,2);
    case 0x2af2: return object_flag(Bit::Test,3);
    case 0x2afa: return move(2,d[0]);
    case 0x2b00: return filter(0);
    case 0x2b04: return compare(d[0],literal(),16);
    case 0x2b08: return branch(!carry);
    case 0x2b0a: return move(0,d[2]);
    case 0x2b0c: return stat_change(field(1),true);
    case 0x2b10: return branch(!carry && !zero);
    case 0x2b12: return write_field(literal(),1,false,2);

    // Pick a member: draw a place from the eight bytes at $2B7E (3, 3, 1 and 1 chances in 8),
    // again past the last place or for no life. Mark it and move it to the enemy's X.
    case 0x2b24: return filter(0);
    case 0x2b28: return point(1);
    case 0x2b2e: case 0x2b3e: case 0x2b4e: return offset(1,d[0]);
    case 0x2b30: return move(0,load(r.a[1],1),8);
    case 0x2b32: return compare(d[0],load(address(),2),16);
    case 0x2b36: return branch(!carry && !zero);
    case 0x2b38: case 0x2b46: return local_point(1);
    case 0x2b3c: return add(0,d[0]);
    case 0x2b40: return move(0,load(r.a[1],2));
    case 0x2b42: return write_field(d[0],0,false,2);
    case 0x2b4a: return move(1,d[0]);
    case 0x2b4c: return logical_shift(0,6);
    case 0x2b50: return test(load(field(1),2));
    case 0x2b54: return branch(zero);
    case 0x2b56: return move(0,d[1]);
    case 0x2b58: return local_point(2);
    case 0x2b5c: return logical_shift(0,7);
    case 0x2b5e: return offset(2,d[0]);
    case 0x2b60: return write_field(load(field(0),2),2,true,2);
    case 0x2b66: return object_flag(Bit::Set,2);
    case 0x2b6c: return object_flag(Bit::Clear,2);
    case 0x2b72: return field_literal(2);
    case 0x2b78: return publish(d[1],2);

    // Pick a living enemy from the caster's own group by redrawing slots 0-7. Store 8 plus its
    // slot as the target and mark it.
    case 0x2b86: case 0x2b90: return move(0,load(address(),2));
    case 0x2b8a: return move(5,load(field(0),2));
    case 0x2b8e: case 0x2bc8: return branch(!zero);
    case 0x2b94: return test(d[0]);
    case 0x2b96: return branch(!negative);
    case 0x2b98: return move(5,0,32);
    case 0x2b9a: return test(load(field(0),2));
    case 0x2b9e: case 0x2bba: return branch(zero);
    case 0x2ba0: return move(5,load(address(),2));
    case 0x2ba8: return filter(0);
    case 0x2bac: return local_point(1);
    case 0x2bb0: return move(1,d[0]);
    case 0x2bb2: return logical_shift(0,6);
    case 0x2bb4: return offset(1,d[0]);
    case 0x2bb6: return test(load(field(1),2));
    case 0x2bbc: return local_point(2);
    case 0x2bc0: return add(0,d[0]);
    case 0x2bc2: return offset(2,d[0]);
    case 0x2bc4: return compare(d[5],load(field(2),2),16);
    case 0x2bca: return change(1,8,false,16);
    case 0x2bcc: return write_field(d[1],0,false,2);
    case 0x2bd0: return object_flag(Bit::Set,2);
    case 0x2bd6: return object_flag(Bit::Clear,2);
    case 0x2bdc: return field_literal(2);

    // Enemy technique damage: (draw 0-31 + 84) x power D6 / 100. Target bits 0-1 halve it, and
    // halved to zero it misses. Life stops at zero with bit 5.
    case 0x2be8: return keep(0,32);
    case 0x2bee: return change(0,literal(),false,16);
    case 0x2bf2: return product(0,d[6]);
    case 0x2bf4: return divide(0,literal());
    case 0x2bf8: case 0x2c00: return object_flag(Bit::Test,1);
    case 0x2bfe: case 0x2c0a: return branch(!zero);
    case 0x2c06: return branch(zero);
    case 0x2c08: return logical_shift(0,1,true);
    case 0x2c0c: case 0x2c20: return object_flag(Bit::Set,2);
    case 0x2c14: return stat_change(field(1),true);
    case 0x2c18: return branch(!carry && !zero);
    case 0x2c1a: return write_field(literal(),1,false,2);

    // Resistance: luck / 50, at most 3, plus the user's byte 39 indexes the rates at $2C6E.
    // User bit 3 halves the rate. A draw at or above it fails: bit 4, D0 = -1.
    case 0x2c28: return point(4);
    case 0x2c2e: return move(0,load(field(1),2));
    case 0x2c32: case 0x2c54: return branch(zero);
    case 0x2c34: return divide(0,literal());
    case 0x2c38: return compare(d[0],literal(),16);
    case 0x2c3c: return branch(carry);
    case 0x2c3e: return move(0,3,32);
    case 0x2c40: return move(1,0,32);
    case 0x2c42: return move(1,load(field(),1),8);
    case 0x2c46: return add(0,d[1]);
    case 0x2c48: return offset(4,d[0]);
    case 0x2c4a: return move(2,0,32);
    case 0x2c4c: return move(2,load(r.a[4],1),8);
    case 0x2c4e: return object_flag(Bit::Test,3);
    case 0x2c56: return logical_shift(2,1,true);
    case 0x2c5c: return filter(0);
    case 0x2c60: return compare(d[2],d[0],16);
    case 0x2c62: return branch(!carry && !zero);
    case 0x2c64: return object_flag(Bit::Set,2);
    case 0x2c6a: return move(0,~U{},32);
    default: throw std::logic_error("Unknown strikes continuation");
    }
}
} // namespace psii::timing
