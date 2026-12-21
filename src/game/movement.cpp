// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/exploration.h"

namespace psii::timing {
Step Exploration::movement() {
    if(r.pc>=0x71d0) return contact();
    if(r.pc>=0x7108) return hazard();
    if(r.pc>=0x6f56) return landing();
    if(r.pc>=0x6e4e) return map_exit();
    auto& d=r.d;
    const bool zero=r.sr&Zero,borrow=r.sr&Carry;
    switch(r.pc) {
    // Test the destination before looking for an object in the way.
    // The upper four bits have a different meaning from the lower four.
    case 0x6d9c: case 0x6da8: case 0x6dd4: return local_call();
    case 0x6d9e: return relative(zero);
    case 0x6da2: case 0x6db0: case 0x6dce: case 0x6ddc: case 0x6de6: case 0x6e4c:
        return finish();
    case 0x6da4: case 0x6dd0: return cursor(1,std::int16_t(load(address(),2)));
    case 0x6daa: case 0x6dc6: case 0x6dd6: case 0x6de0: return flag(r.a[1],d[1]);
    case 0x6dac: case 0x6dbe: case 0x6dc2: case 0x6dd8: case 0x6de2: return branch(!zero);
    case 0x6dae: case 0x6dda: return move(2,0,32);
    case 0x6db2: return compare_record();
    case 0x6db6: return branch(!borrow);
    case 0x6db8: return compare_local();
    case 0x6dc0: return test(d[6]);
    case 0x6dc4: case 0x6dde: return change(1,4,false,16);
    case 0x6dc8: return relative(!zero);
    case 0x6dcc: case 0x6de4: return move(2,U(-1),32);

    // Wrap each proposed coordinate by the map extent. Find the
    // 32-pixel block, then its 16-pixel quadrant within that block.
    case 0x6de8: return add(4,load(field(0),2));
    case 0x6dec: case 0x6e02: return branch(!(r.sr&Negative));
    case 0x6dee: return add(4,load(address(),2));
    case 0x6df2: case 0x6e08: return branch(true);
    case 0x6df4: return compare(d[4],load(address(),2),16);
    case 0x6df8: case 0x6e0e: return branch(borrow);
    case 0x6dfa: return change(4,load(address(),2),true,16);
    case 0x6dfe: return add(5,load(field(0),2));
    case 0x6e04: return add(5,load(address(),2));
    case 0x6e0a: return compare(d[5],load(address(),2),16);
    case 0x6e10: return change(5,load(address(),2),true,16);
    case 0x6e14: return move(1,d[4]);
    case 0x6e16: return move(2,d[5]);
    case 0x6e18: return filter(4);
    case 0x6e1c: return filter(5);
    case 0x6e20: return logical_shift(4,5,true);
    case 0x6e22: return logical_shift(5,5,true);
    case 0x6e24: return move(3,load(address(),2));
    case 0x6e28: return logical_shift(3,5,true);
    case 0x6e2a: return product(4,d[3]);
    case 0x6e2c: return add(4,d[5],32);
    case 0x6e2e: return offset(1,d[4]);
    case 0x6e30: return move(3,0,32);
    case 0x6e32: return move(3,load(r.a[1],1),8);
    case 0x6e34: return cursor(1,load(address(),4));
    case 0x6e38: return offset(1,d[3]);
    case 0x6e3a: return move(4,d[1]);
    case 0x6e3c: return move(5,d[2]);
    case 0x6e3e: return logical_shift(1,3,true);
    case 0x6e40: return logical_shift(2,4,true);
    case 0x6e42: return filter(1);
    case 0x6e46: return filter(2);
    case 0x6e4a: return add(1,d[2]);
    default: throw std::logic_error("Unknown terrain collision step");
    }
}

Step Exploration::map_exit() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,borrow=r.sr&Carry;
    switch(r.pc) {
    // Look for a transition marker within the two inclusive limits.
    // After its two coordinates come four bytes of destination data.
    case 0x6e4e: return move(1,2,32);
    case 0x6e50: return logical_shift(4,4,true);
    case 0x6e52: return move(2,d[4]);
    case 0x6e54: return add(2,d[1]);
    case 0x6e56: return logical_shift(5,4,true);
    case 0x6e58: return move(3,d[5]);
    case 0x6e5a: return add(3,d[1]);
    case 0x6e5c: return cursor(1,load(address(),4));
    case 0x6e60: case 0x6eb4: case 0x6ed6: case 0x6f26: return compare_byte_at(1);
    case 0x6e64: return branch(zero);
    case 0x6e66: case 0x6ea8: case 0x6eea: case 0x6ef0: return move(0,take(1),8);
    case 0x6e68: return move(1,take(1),8);
    case 0x6e6a: return compare(d[4],d[0]);
    case 0x6e6c: case 0x6e74: return branch(!borrow && !zero);
    case 0x6e6e: return compare(d[2],d[0]);
    case 0x6e70: case 0x6e86: case 0x6f2a: return branch(borrow);
    case 0x6e72: return compare(d[5],d[1]);
    case 0x6e76: return compare(d[3],d[1]);
    case 0x6e78: case 0x6f24: return branch(!borrow);
    case 0x6e7a: return quick_advance(1,4);
    case 0x6e7c: case 0x6f54: return branch(true);
    case 0x6e7e: case 0x6f02: case 0x6f0e: case 0x6f1c: case 0x6f30: case 0x6f3c:
        return move(0,load(address(),2));
    case 0x6e82: case 0x6eae: case 0x6f20: return compare(d[0],literal(),16);
    // A missing marker can fall back to an area-specific destination.
    case 0x6e88: return change(0,4,true,16);
    case 0x6e8a: return move(1,d[0]);
    case 0x6e8c: return add(0,d[0]);
    case 0x6e8e: return add(0,d[1]);
    case 0x6e90: return point(1);
    case 0x6e96: return offset(1,d[0]);
    case 0x6e98: case 0x6efc: case 0x6f4e: return publish(literal(),1);
    case 0x6e9e: return relative();
    case 0x6ea2: case 0x6ed2: case 0x6ee2: return move(4,U(-1),32);
    case 0x6ea4: case 0x6ed4: case 0x6ee4: case 0x6f1a: return finish();

    // A service, a blocked passage and a map change have different
    // effects. Keep the return coordinates before entering a dungeon.
    case 0x6ea6: return move(0,0,32);
    case 0x6eaa: return relative(zero);
    case 0x6eb2: case 0x6eb8: case 0x6ebe: case 0x6eda: case 0x6ee0: return branch(!zero);
    case 0x6eba: return test(load(address(),2));
    case 0x6ec0: case 0x6ec6: case 0x6ecc: case 0x6f48: return publish(literal(),2);
    case 0x6edc: return test(load(address(),1),8);
    case 0x6ee6: case 0x6eec: case 0x6ef2: case 0x6ef8: case 0x6f0a: case 0x6f16:
    case 0x6f2c: case 0x6f38: case 0x6f44: return publish(d[0],2);
    case 0x6ef6: return move(0,load(r.a[1],1),8);
    case 0x6f06: case 0x6f12: case 0x6f34: case 0x6f40: return filter(0);
    default: throw std::logic_error("Unknown map exit step");
    }
}

Step Exploration::landing() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,borrow=r.sr&Carry;
    switch(r.pc) {
    // Some floor effects trigger on arrival, without a new direction.
    case 0x6f56: return move(4,0,32);
    case 0x6f58: return move(5,0,32);
    case 0x6f5a: return cursor(1,std::int16_t(load(address(),2)));
    case 0x6f5e: case 0x701e: case 0x70d6: return compare_local();
    case 0x6f64: case 0x6f72: case 0x6f82: case 0x6f8e: case 0x6fce:
    case 0x6fe8: case 0x700c: case 0x7044: case 0x70e2: return branch(!zero);
    case 0x6f66: return local_point(1);
    case 0x6f6a: return call();
    case 0x6f6e: return change(1,4,false,16);
    case 0x6f70: return flag(r.a[1],d[1]);
    case 0x6f74: case 0x6fc8: case 0x7006: case 0x703e: case 0x70d4: case 0x7102: return finish();
    case 0x6f76: case 0x70a6: case 0x70ba: case 0x70e4: return move(0,load(address(),2));
    case 0x6f7a: return move(1,load(address(),2));
    case 0x6f7e: case 0x6fca: case 0x7040: case 0x706c: return compare(d[1],literal(),16);
    case 0x6f84: case 0x6f8a: case 0x6fd0: case 0x6fd8: case 0x6fde: case 0x7046:
    case 0x704e: case 0x7056: case 0x705e: case 0x7066: case 0x7074: case 0x707a:
        return compare(d[3],literal(),16);
    case 0x6f88: case 0x706a: case 0x7078: return branch(zero);
    case 0x6f90: return change(0,4,true,16);
    case 0x6f92: case 0x7090: return move(1,d[0]);
    case 0x6f94: case 0x7092: return add(0,d[0]);
    case 0x6f96: case 0x7094: case 0x70ae: case 0x70c2: return add(0,d[1]);
    case 0x6f98: case 0x7082: return point(1);
    case 0x6f9e: case 0x7096: return offset(1,d[0]);
    case 0x6fa0: case 0x7000: case 0x7038: case 0x70ce: return publish(literal(),1);

    // Read the destination and convert its two tile positions to pixels.
    case 0x6fa6: case 0x6fae: case 0x6fb8: case 0x708e: return move(0,0,32);
    case 0x6fa8: case 0x6fb0: case 0x6fba: return move(0,take(1),8);
    case 0x6faa: case 0x6fb4: case 0x6fbe: case 0x70b0: case 0x70c4: case 0x70ec: return publish(d[0],2);
    case 0x6fb2: case 0x6fbc: return logical_shift(0,4);
    case 0x6fc2: case 0x6fee: case 0x6ff4: case 0x6ffa: case 0x7012: case 0x7018:
    case 0x7026: case 0x702c: case 0x7032: case 0x70c8: case 0x70f0: case 0x70f6:
    case 0x70fc: return publish(literal(),2);

    // Some passages select specific destinations. Others use signed
    // floor and coordinate changes, or signal damage on this step.
    case 0x6fd4: case 0x704a: case 0x7052: case 0x705a: case 0x7062: return relative(zero);
    case 0x6fdc: return branch(borrow);
    case 0x6fe2: case 0x70dc: return branch(!borrow && !zero);
    case 0x6fe4: case 0x7008: return compare(d[0],literal(),16);
    case 0x6fea: case 0x700e: return increment(-1);
    case 0x7024: case 0x708c: return branch(!borrow);
    case 0x7070: case 0x707e: return relative(!zero);
    case 0x7088: return change(0,literal(),true,16);
    case 0x7098: case 0x70a0: return move(1,take(1),8);
    case 0x709a: case 0x70a2: case 0x70b6: return move(1,std::int8_t(d[1]));
    case 0x709c: return add_to_word(address(),d[1]);
    case 0x70a4: case 0x70b8: return logical_shift(1,5);
    case 0x70aa: case 0x70be: case 0x70e8: return filter(0);
    case 0x70b4: return move(1,load(r.a[1],1),8);
    case 0x70de: return test(load(address(),1),8);
    case 0x7104: return relative();
    default: throw std::logic_error("Unknown landing step");
    }
}

// A dangerous tile spends one point from each living member. Keep
// the flash, restoration, seven waits and the last affected member.
Step Exploration::hazard() {
    const auto& d=r.d;
    switch(r.pc) {
    case 0x7108: return test(load(field(0),2));
    case 0x710c: return relative(r.sr&Zero);
    case 0x7110: return field_literal(2);
    case 0x7116: case 0x7136: case 0x7156: return local_point(1);
    case 0x711a: case 0x713e: return move(0,31,32);
    case 0x711c: return append(1,immediate(),4);
    case 0x7122: case 0x7142: case 0x7152: case 0x7184: return repeat(0);
    case 0x7126: case 0x712c: case 0x7148: return publish(literal(),1);
    case 0x7132: case 0x714e: return call();
    case 0x713a: case 0x715e: return local_point(2);
    case 0x7140: return copy_pair(2,1);
    case 0x7146: return move(0,6,32);
    case 0x715a: return move(0,load(address(),2));
    case 0x7162: return move(1,take(1,2));
    case 0x7164: return move(2,d[1]);
    case 0x7166: return logical_shift(1,6);
    case 0x7168: return test(load(indexed(2,1),2));
    case 0x716c: return branch(r.sr&Zero);
    case 0x716e: return adjust_word(indexed(2,1));
    case 0x7172: return branch(!(r.sr&Zero));
    case 0x7174: return publish(d[2],2);
    case 0x7178: case 0x717e: return publish(literal(),2);
    case 0x7188: return finish();
    default: throw std::logic_error("Unknown floor hazard step");
    }
}

Step Exploration::contact() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,borrow=r.sr&Carry;
    switch(r.pc) {
    // The direction selects a box with signed offsets and unsigned
    // extents. Use object coordinates rather than the camera position.
    case 0x71d0: return prepend_long(d[0],r.ssp);
    case 0x71d2: case 0x7232: return point(2);
    case 0x71d8: case 0x71da: return add(6,d[6]);
    case 0x71dc: return offset(2,d[6]);
    case 0x71de: return move(2,take(2),8);
    case 0x71e0: return move(2,std::int8_t(d[2]));
    case 0x71e2: return add(2,load(field(0),2));
    case 0x71e6: return move(3,0,32);
    case 0x71e8: return move(3,take(2),8);
    case 0x71ea: return add(3,d[2]);
    case 0x71ec: return move(4,take(2),8);
    case 0x71ee: return move(4,std::int8_t(d[4]));
    case 0x71f0: return add(4,load(field(0),2));
    case 0x71f4: return move(5,0,32);
    case 0x71f6: return move(5,take(2),8);
    case 0x71f8: return add(5,d[4]);

    // A party member checks the last 32 slots. A map character
    // starts 16 slots earlier so it can collide with the party.
    case 0x71fa: case 0x7208: return local_point(1);
    case 0x71fe: case 0x720c: return move(6,literal());
    case 0x7202: return compare_record();
    case 0x7206: return branch(!borrow);
    case 0x7210: return test(load(r.a[1],2));
    case 0x7212: return relative(!zero);
    case 0x7216: return offset(1,literal());
    case 0x721a: return repeat(6);
    case 0x721e: case 0x7272: return restore_row();
    case 0x7220: return move(4,0,32);
    case 0x7222: case 0x7276: return finish();

    // Only solid objects with a nonzero box participate. Meeting at
    // the edge counts as contact. Restore D0 on either exit.
    case 0x7224: return object_flag(Bit::Test,1);
    case 0x722a: case 0x7230: return branch(zero);
    case 0x722c: return move(0,load(field(1),2));
    case 0x7238: case 0x723a: return add(0,d[0]);
    case 0x723c: return offset(2,d[0]);
    case 0x723e: case 0x7258: return move(0,take(2),8);
    case 0x7240: case 0x725a: return move(0,std::int8_t(d[0]));
    case 0x7242: case 0x725c: return add(0,load(field(1),2));
    case 0x7246: return compare(d[0],d[3],16);
    case 0x7248: case 0x7262: return relative(!borrow && !zero);
    case 0x724c: case 0x7266: return move(1,0,32);
    case 0x724e: case 0x7268: return move(1,take(2),8);
    case 0x7250: case 0x726a: return add(1,d[0]);
    case 0x7252: return compare(d[1],d[2],16);
    case 0x7254: case 0x726e: return relative(borrow);
    case 0x7260: return compare(d[0],d[5],16);
    case 0x726c: return compare(d[1],d[4],16);
    case 0x7274: return move(4,U(-2),32);
    default: throw std::logic_error("Unknown contact step");
    }
}
} // namespace psii::timing
