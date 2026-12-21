// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
// A direction is stored in units of three. Preserve the full dividend,
// including the overflow case when entered with a stale upper word.
Step Display::contact_direction(unsigned index) {
    const U divisor=literal(),value=r.d[index];
    if(divisor!=3) throw std::logic_error("Invalid contact divisor");
    if(value>>16>=divisor) {
        clocks(6);
        flags(0x8000,16,false,true);
    } else {
        U direction=value/divisor;
        clocks(132-2*std::popcount(direction>>1));
        r.d[index]=((value%divisor)<<16)|direction;
        flags(direction,16);
    }
    return next();
}

Step Display::field_menu() {
    if(r.pc<=0xaac2) {
        // Normal menu rows and list entries fit their tables. The original
        // shift and mask alone can wrap a forged key into a different slot.
        if(!field_operand(r.pc,W(r.d[0]),W(r.d[1]),r.prefetch))
            throw std::logic_error("Invalid field index");
        if(auto site=region(r.pc);site && site->slots) {
            for(const auto& table:field_tables)
                if(table.pc==r.pc)
                    return dispatch_offset(W(table.phase()?r.d[1]:r.d[0]),false);
            throw std::logic_error("Unknown field table");
        }
    }
    if(r.pc<0xa42e) return inventory();
    if(r.pc<0xaa6e) return techniques();
    return equipment();
}

// Writing a bounded value back over a word just read or copied.
// Refill the instruction queue before the destination strobe.
Step Display::replace_stat(W value) {
    flags(value,16);
    prepare_write();
    r.output=value;
    r.a[2]-=2;
    r.fc=5;clocks(2);
    r.opcode=r.prefetch;
    r.prefetch=r.data;
    strobe(r.a[2],true,value);
    clocks(2);
    return {};
}

Step Display::stat_change(U dest,bool decrease) {
    const auto value=sum(load(dest,2),r.d[0],16,decrease);
    // The direct arithmetic write leaves the previous output latch intact.
    prepare_write();
    r.fc=5;clocks(2);
    r.opcode=r.prefetch;
    r.prefetch=r.data;
    strobe(dest,true,W(value));
    clocks(2);
    return {};
}

Step Display::item_flag() {
    const auto value=B(r.d[0]);
    const B result=std::rotl(value,1);
    next(true);
    clocks(4);
    flags(result,8,result&1);
    assign(0,result,8);
    return {};
}

// Giving an item takes three visits. Select the recipient, explain the
// result, then act on the saved decision after the message closes.
Step Display::give_item() {
    constexpr unsigned phase=1, member=1, record=2, result=0, giver=0;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    case 0xa2a4: return move(phase,load(address(),2));
    case 0xa2a8: return branch(!zero);
    case 0xa2aa: return publish(literal(),2); // Ask who should receive it.
    case 0xa2b0: return increment(1);
    case 0xa2b4: return finish();
    case 0xa2b6: return change(phase,1,true,16);
    case 0xa2b8: return relative(!zero); // Later visit, resume at $A342.

    // A recipient with no health cannot take the item.
    case 0xa2bc: return local_point(record);
    case 0xa2c0: return move(member,load(address(),2));
    case 0xa2c4: return logical_shift(member,6);
    case 0xa2c6: return offset(record,r.d[member]);
    case 0xa2c8: return test(load(field(record),2));
    case 0xa2cc: return branch(!zero);
    case 0xa2ce: return publish(literal(),2);
    case 0xa2d4: return publish(literal(),2);
    case 0xa2da: return branch(true);

    // The count uses bit four for a full bag. Item 12 overrides the
    // capacity message and forces refusal even if there is room.
    case 0xa2dc: return move(result,0,32);
    case 0xa2de: return move(result,load(field(record),1),8);
    case 0xa2e2: return logical_shift(result,4,true,8);
    case 0xa2e4: return keep(result);
    case 0xa2e8: return publish(r.d[result],2);
    case 0xa2ec: return publish(literal(),2);
    case 0xa2f2: return compare_panel_key();
    case 0xa2f8: return branch(!zero);
    case 0xa2fa: return publish(literal(),2);
    case 0xa300: return move(result,1,32);
    case 0xa302: return publish(r.d[result],2);
    case 0xa306: return test(r.d[result],8);
    case 0xa308: return branch(!zero);

    // These choices change the message only. Keep the decision already
    // stored at $DE8C even when the giver and recipient are the same.
    case 0xa30a: return publish(literal(),2);
    case 0xa310: return move(giver,load(address(),2));
    case 0xa314: return compare(r.d[giver],load(address(),2),16);
    case 0xa318: return branch(zero);
    case 0xa31a: return publish(literal(),2);
    case 0xa320: return local_point(record);
    case 0xa324: return move(member,load(address(),2));
    case 0xa328: return logical_shift(member,6);
    case 0xa32a: return offset(record,r.d[member]);
    case 0xa32c: return test(load(r.a[record],2));
    case 0xa32e: return branch(!zero);
    case 0xa330: return publish(literal(),2);
    case 0xa336: return increment(1);
    case 0xa33a: return publish(literal(),2);
    case 0xa340: return finish();

    // field_menu handles the indexed jump at $A34C for both results.
    case 0xa342: return move(result,load(address(),2));
    case 0xa346: return logical_shift(result,2);
    case 0xa348: return filter(result);
    case 0xa350: return relative(); // Accepted.
    case 0xa354: return relative(); // Refused.
    case 0xa358: return call(); // Unequip if necessary.
    case 0xa35c: return call(); // Close the gap in the owner's bag.
    case 0xa360: return call(); // Append to the recipient's bag.
    case 0xa364: return relative(true,Exit::Tail); // Return to the field.
    case 0xa368: return relative(true,Exit::Tail); // Back up one question.
    default: throw std::logic_error("Unknown item transfer step");
    }
}

// Pick a panel, then resume the corresponding phase. Item effects
// can wait for a target, a message or a sound completion before exit.
Step Display::inventory() {
    if(r.pc>=0xa2a4 && r.pc<0xa36c) return give_item();
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Local decisions, calls and shared exits
    case 0x99d6: case 0x99dc: case 0x99e2: case 0x99e8: case 0x99ee: case 0x99f4:
    case 0x99fa: case 0x9a7e: case 0x9ac8: case 0x9ae2: case 0x9aea: case 0x9b98:
    case 0x9bb6: case 0x9bc4: case 0x9c1c: case 0x9c4a: case 0x9c50: case 0x9c86:
    case 0x9c8c: case 0x9cb4: case 0x9cc0: case 0x9d40: case 0x9d4a: case 0x9d50:
    case 0x9d74: case 0x9d7a: case 0x9dfa: case 0x9e22: case 0x9e3a: case 0x9e52:
    case 0x9e84: case 0x9ebc: case 0x9f0e: case 0x9f46: case 0x9f58: case 0x9f64:
    case 0x9f80: case 0x9f9a: case 0x9fc6: case 0x9fdc: case 0x9ffa: case 0xa006:
    case 0xa02c: case 0xa03a: case 0xa046: case 0xa062: case 0xa07c: case 0xa0a8:
    case 0xa0be: case 0xa0ea: case 0xa0f8: case 0xa106: case 0xa120: case 0xa166:
    case 0xa172: case 0xa18a: case 0xa1b4: case 0xa1ca: case 0xa1f4: case 0xa202:
    case 0xa24c: case 0xa370: case 0xa380: case 0xa3b4: case 0xa3ec: case 0xa3fc: return branch(!zero);
    case 0x9a04: case 0x9b16: case 0x9bbc: case 0x9bd6: case 0x9c06: case 0x9c16:
    case 0x9c38: case 0x9c3e: case 0x9c44: case 0x9c80: case 0x9cba: case 0x9d46:
    case 0x9e6c: case 0x9f1a: case 0x9f20: case 0xa140: case 0xa1a4: case 0xa408: return branch(zero);
    case 0x9a1e: case 0x9a66: case 0x9a90: case 0x9a9c: case 0x9aa8: case 0x9af6:
    case 0x9ba0: case 0x9bb2: case 0x9bde: case 0x9bea: case 0x9bfc: case 0x9c10:
    case 0x9c2a: case 0x9c2e: case 0x9c74: case 0x9cb0: case 0x9cc8: case 0x9cd4:
    case 0x9d16: case 0x9d6e: case 0x9dae: case 0x9dbc: case 0x9dcc: case 0x9dda:
    case 0x9de8: case 0x9df6: case 0x9e16: case 0x9ed6: case 0x9f2c: case 0x9f60:
    case 0x9f90: case 0x9fd8: case 0xa028: case 0xa036: case 0xa042: case 0xa072:
    case 0xa0ba: case 0xa0e6: case 0xa0f4: case 0xa102: case 0xa11c: case 0xa158:
    case 0xa162: case 0xa16e: case 0xa186: case 0xa1b0: case 0xa1c6: case 0xa1f0:
    case 0xa1fe: case 0xa21c: case 0xa24e: case 0xa25c: case 0xa26a: case 0xa2a2:
    case 0xa3cc: case 0xa3f8: case 0xa414: return finish();
    case 0x9a2e: case 0x9a32: case 0x9a36: case 0x9a3a: case 0x9a3e: case 0x9a4c:
    case 0x9a50: case 0x9a54: case 0x9a58: case 0x9ab8: case 0x9abc: case 0x9ac0:
    case 0x9b3a: case 0x9b3e: case 0x9b42: case 0x9b46: case 0x9b4a: case 0x9b4e:
    case 0x9b52: case 0x9b56: case 0x9b5a: case 0x9b5e: case 0x9b62: case 0x9b66:
    case 0x9b6a: case 0x9b6e: case 0x9b72: case 0x9b76: case 0x9b7a: case 0x9b7e:
    case 0x9b82: case 0x9b86: case 0x9b8a: case 0x9b8e: case 0x9b92: case 0x9c6a:
    case 0x9ca6: case 0x9d8e: case 0x9eb6: case 0x9f08: case 0x9f52: case 0x9fc0:
    case 0xa0a2: case 0xa3dc: case 0xa3e0: return relative();
    case 0x9a6c: case 0x9ba4: case 0x9bee: case 0x9c32: case 0x9c78: case 0x9cd8:
    case 0x9d9a: case 0x9db2: case 0x9dc0: case 0x9dd0: case 0x9dde: case 0x9dec:
    case 0x9e1a: case 0x9eb2: case 0x9eda: case 0x9f04: case 0x9f30: case 0xa032:
    case 0xa0f0: case 0xa15e: case 0xa1fa: case 0xa220: case 0xa252: case 0xa260:
    case 0xa41e: return relative(!zero);
    case 0x9b1c: case 0x9b24: case 0x9b2c: case 0x9f94: case 0xa076: return relative(zero);
    case 0x9afc: case 0xa3e4: case 0xa42a: return relative(true,Exit::Tail);
    case 0x9bb8: case 0x9c0c: case 0x9c12: case 0x9c7c: case 0x9cb6: case 0x9d42:
    case 0xa02e: case 0xa0ec: case 0xa108: case 0xa15a: case 0xa18c: case 0xa1f6:
    case 0xa422: case 0xa426: return call();
    case 0x9c36: return local_call();
    case 0x9d20: case 0x9d2a: case 0x9d34: case 0x9e54: case 0xa000: case 0xa00c:
    case 0xa38e: return branch(true);
    case 0x9e0a: return branch(r.sr&(Carry|Zero));
    case 0x9eca: case 0xa210: return branch(!(r.sr&Carry));
    case 0x9fb0: case 0x9fe2: case 0xa0c4: case 0xa126: case 0xa1d0: return branch(!(r.sr&Negative));
    case 0xa012: return branch(r.sr&Carry);
    case 0xa092: case 0xa13c: return branch(r.sr&Negative);
    case 0xa144: return repeat(0);
    // Shared state, panel requests and message selection
    case 0x99d2: case 0x99d8: case 0x99de: case 0x99e4: case 0x99f0: case 0x9e1e:
    case 0x9e36: case 0x9e4e: case 0x9e68: case 0x9e80: case 0x9eae: case 0x9f00:
        return test(load(address(),2));
    case 0x99ea: case 0x9a68: case 0x9a74: case 0x9ac4: case 0x9f70: case 0x9fa0:
    case 0x9fe8: case 0xa052: case 0xa082: case 0xa0ca: case 0xa194: case 0xa1e6:
    case 0xa36c: case 0xa3e8: return move(1,load(address(),2));
    case 0x99f6: return test(load(address(),1),8);
    case 0x99fc: case 0x9b02: case 0x9d7e: case 0x9ff2: case 0xa392:
        return move(0,load(address(),1),8);
    case 0x9a00: return register_flag(0);
    case 0x9a06: case 0x9da4: case 0x9ea8: case 0x9efa: case 0x9f34: case 0x9f3a:
    case 0xa022: case 0xa0e0: case 0xa152: case 0xa1dc: case 0xa240: case 0xa284:
        return publish(literal(),1);
    case 0x9a0c: case 0x9a12: case 0x9a18: case 0x9a5c: case 0x9a80: case 0x9a86:
    case 0x9a92: case 0x9a9e: case 0x9aca: case 0x9aec: case 0x9b9a: case 0x9ba8:
    case 0x9bd8: case 0x9be0: case 0x9bf2: case 0x9c52: case 0x9c58: case 0x9c5e:
    case 0x9c64: case 0x9c6e: case 0x9c8e: case 0x9c94: case 0x9c9a: case 0x9ca0:
    case 0x9caa: case 0x9cc2: case 0x9cca: case 0x9cdc: case 0x9ce2: case 0x9ce8:
    case 0x9cee: case 0x9d0c: case 0x9d1a: case 0x9d24: case 0x9d2e: case 0x9d38:
    case 0x9d52: case 0x9d58: case 0x9d5e: case 0x9d64: case 0x9d82: case 0x9d88:
    case 0x9d92: case 0x9d9e: case 0x9db6: case 0x9dd4: case 0x9de2: case 0x9df0:
    case 0x9dfc: case 0x9e0c: case 0x9e24: case 0x9e2a: case 0x9e30: case 0x9e3c:
    case 0x9e42: case 0x9e48: case 0x9e56: case 0x9e5c: case 0x9e62: case 0x9e6e:
    case 0x9e74: case 0x9e7a: case 0x9e98: case 0x9e9e: case 0x9ebe: case 0x9ecc:
    case 0x9ef0: case 0x9f10: case 0x9f22: case 0x9f48: case 0x9f5a: case 0x9f66:
    case 0x9f78: case 0x9f82: case 0x9fa8: case 0x9fb2: case 0x9fc8: case 0x9fce:
    case 0xa018: case 0xa03c: case 0xa048: case 0xa05a: case 0xa064: case 0xa08a:
    case 0xa094: case 0xa0aa: case 0xa0b0: case 0xa0d6: case 0xa10c: case 0xa112:
    case 0xa148: case 0xa168: case 0xa174: case 0xa19c: case 0xa1a6: case 0xa1b6:
    case 0xa1bc: case 0xa1d2: case 0xa204: case 0xa212: case 0xa224: case 0xa22a:
    case 0xa230: case 0xa236: case 0xa256: case 0xa264: case 0xa26c: case 0xa272:
    case 0xa278: case 0xa27e: case 0xa382: case 0xa388: case 0xa3ac: case 0xa3b6:
    case 0xa3c0: case 0xa3c6: case 0xa3ee: case 0xa3fe: case 0xa40a: return publish(literal(),2);
    case 0x9a20: case 0x9aaa: case 0x9ad8: case 0x9cf4: case 0x9d00: case 0x9e02:
    case 0x9f16: case 0xa12c: case 0xa28a: case 0xa296: case 0xa376: case 0xa3ce:
    case 0xa404: case 0xa41a: return move(0,load(address(),2));
    case 0x9a62: case 0x9a8c: case 0x9a98: case 0x9aa4: case 0x9ad0: case 0x9af2:
    case 0x9bae: case 0x9be6: case 0x9bf8: case 0x9cd0: case 0x9d12: case 0x9d6a:
    case 0x9daa: case 0x9e12: case 0x9ea4: case 0x9ed2: case 0x9ef6: case 0x9f28:
    case 0x9f4e: case 0x9fbc: case 0x9fd4: case 0xa01e: case 0xa09e: case 0xa0b6:
    case 0xa0dc: case 0xa118: case 0xa14e: case 0xa182: case 0xa1ac: case 0xa1c2:
    case 0xa1d8: case 0xa218: case 0xa23c: case 0xa3bc: case 0xa3f4: case 0xa410: return increment(1);
    case 0x9ae4: case 0x9ec4: case 0xa20a: return compare_local();
    case 0x9af8: case 0x9f88: case 0x9fde: case 0xa06a: case 0xa0c0: case 0xa122:
    case 0xa1cc: return increment(-1);
    case 0x9cfc: case 0x9d08: case 0xa292: case 0xa29e: case 0xa3a8: return publish(d[0],2);
    case 0x9dc4: case 0xa0fa: case 0xa17a: return publish(immediate(),4);
    case 0x9e86: case 0x9e8c: case 0x9e92: case 0x9ede: case 0x9ee4: case 0x9eea:
        return publish(load(address(),2),2);
    case 0x9f40: case 0xa246: return compare_panel_key();
    case 0x9f8c: case 0xa06e: return increment(2);
    case 0x9fb8: case 0xa09a: return increment(3);
    // Table offsets, quantities and result flags
    case 0x9a24: case 0x9aae: case 0x9b30: case 0xa3d2: return logical_shift(0,2);
    case 0x9a26: case 0x9ab0: case 0x9b32: case 0x9cf8: case 0x9d04: case 0xa28e:
    case 0xa29a: case 0xa3a4: case 0xa3d4: return filter(0);
    case 0x9a42: return logical_shift(1,2);
    case 0x9a44: return filter(1);
    case 0x9a78: case 0x9f74: case 0x9fa4: case 0x9fec: case 0xa056: case 0xa086:
    case 0xa0ce: case 0xa136: case 0xa198: case 0xa1ea: return logical_shift(1,6);
    case 0x9adc: case 0xa37a: return logical_shift(0,6);
    case 0x9b00: case 0x9d7c: case 0xa390: return move(0,0,32);
    case 0x9b06: return move(2,d[0]);
    case 0x9b08: return logical_shift(2,4);
    case 0x9b18: case 0x9b20: case 0x9b28: case 0x9e06: case 0x9f1c: return compare(d[0],literal(),16);
    case 0x9b96: case 0x9bb4: case 0x9c30: case 0x9c76: case 0x9cb2: case 0x9d3e:
    case 0x9db0: case 0x9dbe: case 0x9dce: case 0x9ddc: case 0x9dea: case 0x9df8:
    case 0x9eba: case 0x9f0c: case 0x9f56: case 0xa038: case 0xa0f6: case 0xa164:
    case 0xa200: case 0xa250: case 0xa25e: return test(d[1],16);
    case 0x9ba2: case 0x9bec: case 0x9cd6: case 0x9d98: case 0x9e18: case 0x9ed8:
    case 0x9f2e: case 0x9f62: case 0x9f92: case 0x9f98: case 0x9fc4: case 0x9fda:
    case 0xa02a: case 0xa044: case 0xa074: case 0xa07a: case 0xa0a6: case 0xa0bc:
    case 0xa0e8: case 0xa104: case 0xa11e: case 0xa170: case 0xa188: case 0xa1b2:
    case 0xa1c8: case 0xa1f2: case 0xa21e: case 0xa3fa: return change(1,1,true,16);
    case 0x9bc6: case 0x9c1e: case 0x9c2c: return move(1,0,32);
    case 0x9c08: return contact_direction();
    case 0x9c3a: case 0x9c40: case 0x9c46: case 0x9c82: case 0x9cbc: return compare(d[1],literal());
    case 0x9d18: return move(0,28,32);
    case 0x9d22: return move(0,30,32);
    case 0x9d2c: return move(0,32,32);
    case 0x9d36: return move(0,34,32);
    case 0x9d48: case 0x9d72: return compare(d[1],d[0]);
    case 0x9d70: return change(0,1,false,16);
    case 0x9ff6: case 0xa002: return compare(d[0],literal());
    case 0x9ffc: case 0xa008: return add(1,literal());
    case 0xa3b2: return test(d[0],8);
    case 0xa396: return logical_shift(0,4);
    case 0xa3a2: return item_flag();
    case 0xa416: return move(1,literal());
    // Party records, inventory and object pointers
    case 0x9a70: case 0x9ad4: case 0x9f6c: case 0x9f9c: case 0x9fe4: case 0xa04e:
    case 0xa07e: case 0xa0c6: case 0xa130: case 0xa190: case 0xa1e2: case 0xa372: return local_point(2);
    case 0x9a7a: case 0x9f76: case 0x9fa6: case 0x9fee: case 0xa058: case 0xa088:
    case 0xa0d0: case 0xa138: case 0xa19a: case 0xa1ec: return offset(2,d[1]);
    case 0x9ade: case 0xa37c: return offset(2,d[0]);
    case 0x9b0a: case 0xa398: return point(0);
    case 0x9b10: return offset(0,d[2]);
    case 0x9bcc: case 0x9c24: case 0xa128: return local_point(1);
    case 0x9bd0: case 0x9c28: return offset(1,d[1]);
    case 0x9bfe: return local_point(0);
    case 0xa39e: return offset(0,d[0]);
    // Check recipients, edit lists, pay costs and recalculate member values
    case 0x9a7c: return test(load(r.a[2],1),8);
    case 0x9ae0: case 0x9f7e: case 0x9fae: case 0xa060: case 0xa090: case 0xa1a2:
    case 0xa37e: return test(load(r.a[2],2));
    case 0x9b12: return flag(r.a[0],literal());
    case 0x9bbe: return compare_field(1,1);
    case 0x9bc8: case 0x9c20: return move(1,load(field(1),1),8);
    case 0x9bd2: return flag(r.a[1],literal(),Bit::Clear);
    case 0x9c02: return move(6,load(field(0),2));
    case 0x9c18: return test(load(field(1),1),8);
    case 0x9c4c: case 0x9c88: case 0x9d4c: case 0x9d76: return flag(r.a[1],literal(),Bit::Set);
    case 0x9ff0: return move(1,take(2,2));
    case 0xa00e: case 0xa014: return move(1,load(r.a[2],2));
    case 0xa010: return compare(d[1],load(r.a[2],2),16);
    case 0xa016: return replace_stat(d[1]);
    case 0xa0d2: return write_word(2,literal());
    case 0xa134: return move(1,take(1,2));
    case 0xa13a: case 0xa13e: return test(take(2,2));
    case 0xa142: case 0xa1ee: return replace_stat(load(r.a[2],2));
    case 0xa3a0: return move(0,load(r.a[0],1),8);
    default: throw std::logic_error("Unknown inventory continuation");
    }
}

// The cursor counts only members still available. Build a separate
// list so the displayed order remains valid while making a choice.
Step Display::order_party() {
    constexpr unsigned list=0, member=0, phase=1, row=1, position=1, last=2;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    case 0xa4a8: return publish(literal(),2); // Last filled position starts at -1.
    case 0xa4ae: case 0xa4b6: return publish(immediate(),4);
    case 0xa4be: case 0xa4c4: return publish(load(address(),4),4); // Copy the old order.
    case 0xa4ca: return publish(immediate(),4);
    case 0xa4d2: return increment(1);
    case 0xa4d6: return finish();

    // Skip marked entries without counting them against the row.
    case 0xa4d8: return change(phase,1,true,16);
    case 0xa4da: return branch(!zero); // Already finished, wait for input.
    case 0xa4dc: return move(row,load(address(),2));
    case 0xa4e0: return local_point(list);
    case 0xa4e4: return move(member,take(list,2));
    case 0xa4e6: return branch(r.sr&Negative);
    case 0xa4e8: return repeat(row);
    case 0xa4ec: return quick_advance(list,U(-2));
    case 0xa4ee: return flag(r.a[list],literal(),Bit::Set);

    // Append the actual member number. The party size field stores
    // the last index, so one member remains when we reach that index - 1.
    case 0xa4f2: return local_point(list);
    case 0xa4f6: return move(position,load(address(),2));
    case 0xa4fa: return change(position,1,false,16);
    case 0xa4fc: return add(position,r.d[position]);
    case 0xa4fe: return offset(list,r.d[position]);
    case 0xa500: return write_word(list,r.d[member]);
    case 0xa502: return increment(1);
    case 0xa506: return move(0,load(address(),2));
    case 0xa50a: return change(0,1,true,16);
    case 0xa50c: return compare(r.d[0],load(address(),2),16);
    case 0xa510: return branch(zero);
    case 0xa512: return publish(immediate(),4); // Request another choice.
    case 0xa51a: return finish();

    // Fill the last place automatically, then publish both halves.
    case 0xa51c: return local_point(list);
    case 0xa520: return move(member,take(list,2));
    case 0xa522: return branch(r.sr&Negative);
    case 0xa524: return quick_advance(list,U(-2));
    case 0xa526: return flag(r.a[list],literal(),Bit::Set);
    case 0xa52a: return local_point(list);
    case 0xa52e: return move(last,load(address(),2));
    case 0xa532: return add(last,r.d[last]);
    case 0xa534: return offset(list,r.d[last]);
    case 0xa536: return write_word(list,r.d[member]);
    case 0xa538: return increment(1);
    case 0xa53c: case 0xa542: return publish(load(address(),4),4);
    case 0xa548: return publish(immediate(),4);
    case 0xa550: return increment(1);
    case 0xa554: return finish();
    case 0xa556: return call();
    case 0xa55a: return relative(!zero);
    case 0xa55e: return finish();
    default: throw std::logic_error("Unknown party order step");
    }
}

// A price check is temporary. Only the later charge writes to the
// caster's record. Fetch the price again, even for the same technique.
Step Display::technique_points() {
    constexpr unsigned phase=1, points=2, balance=2, prices=3, caster=0, key=0, cost=0;
    switch(r.pc) {
    // The first visit requests a target and tests the available points.
    case 0xa5d4: return move(phase,load(address(),2));
    case 0xa5d8: return branch(!(r.sr&Zero));
    case 0xa5da: return publish(literal(),2);
    case 0xa5e0: return increment(1);
    case 0xa5e4: return local_point(points);
    case 0xa5e8: return move(caster,load(address(),2));
    case 0xa5ec: return logical_shift(caster,6);
    case 0xa5ee: return offset(points,r.d[caster]);
    case 0xa5f0: return move(balance,load(r.a[points],2));

    // Both visits use the low six bits and an eight-byte price record.
    case 0xa5f2: case 0xaa48: return point(prices);
    case 0xa5f8: case 0xaa4e: return move(key,load(address(),1),8);
    case 0xa5fc: case 0xaa52: return filter(key);
    case 0xa600: case 0xaa56: return logical_shift(key,3);
    case 0xa602: case 0xaa58: return offset(prices,r.d[key]);

    // Exact cost succeeds. A borrow clears the choice before dispatch.
    case 0xa604: return move(cost,0,32);
    case 0xa606: return move(cost,load(r.a[prices],1),8);
    case 0xa608: return change(balance,r.d[cost],true,16);
    case 0xa60a: return branch(!(r.sr&Carry));
    case 0xa60c: return publish(literal(),2);

    // Charge the user at $DE60. The recipient at $DE62 can be different.
    case 0xaa5a: return local_point(points);
    case 0xaa5e: return move(caster,load(address(),2));
    case 0xaa62: return logical_shift(caster,6);
    case 0xaa64: return offset(points,r.d[caster]);
    case 0xaa66: return move(cost,0,32);
    case 0xaa68: return move(cost,load(r.a[prices],1),8);
    case 0xaa6a: return stat_change(r.a[points],true);
    case 0xaa6c: return finish();
    default: throw std::logic_error("Unknown technique payment step");
    }
}

// Status, field techniques and the shared cost calculation.
// A failed precondition selects a message without paying the cost.
Step Display::techniques() {
    if((r.pc>=0xa5d4 && r.pc<0xa612) || (r.pc>=0xaa48 && r.pc<0xaa6e)) return technique_points();
    if(r.pc>=0xa4a8 && r.pc<0xa560) return order_party();
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Local decisions, calls and shared exits
    case 0xa466: case 0xa48e: case 0xa494: case 0xa59a: case 0xa5b4: case 0xa672:
    case 0xa678: case 0xa694: case 0xa6c0: case 0xa6d6: case 0xa6f4: case 0xa700:
    case 0xa70c: case 0xa740: case 0xa74e: case 0xa764: case 0xa77a: case 0xa7a4:
    case 0xa7b0: case 0xa7de: case 0xa7e4: case 0xa81a: case 0xa832: case 0xa86e:
    case 0xa87c: case 0xa892: case 0xa8a8: case 0xa8f8: case 0xa8fe: case 0xa91a:
    case 0xa948: case 0xa95e: case 0xa984: case 0xa992: case 0xaa02: case 0xaa22:
    case 0xaa28: return branch(!zero);
    case 0xa734: case 0xa746: case 0xa79a: case 0xa800: case 0xa85c: case 0xa874:
    case 0xa8d8: case 0xa98a: case 0xa9ba: case 0xa9fc: return branch(zero);
    case 0xa44a: case 0xa484: case 0xa4a6: case 0xa582: case 0xa5ac: case 0xa5c6:
    case 0xa5d2: case 0xa66e: case 0xa674: case 0xa6a0: case 0xa6d2: case 0xa73c:
    case 0xa760: case 0xa776: case 0xa7d0: case 0xa7da: case 0xa7e0: case 0xa810:
    case 0xa86a: case 0xa88e: case 0xa8a4: case 0xa8ea: case 0xa8f4: case 0xa8fa:
    case 0xa926: case 0xa95a: case 0xa980: case 0xa994: case 0xa9c6: case 0xaa3c:
    case 0xaa46: return finish();
    case 0xa438: case 0xa43c: case 0xa45a: case 0xa45e: case 0xa56a: case 0xa56e:
    case 0xa572: case 0xa628: case 0xa62c: case 0xa630: case 0xa634: case 0xa638:
    case 0xa63c: case 0xa640: case 0xa644: case 0xa648: case 0xa64c: case 0xa650:
    case 0xa654: case 0xa658: case 0xa6b4: case 0xa82c: case 0xa93c: case 0xa9d4:
    case 0xa9e4: return relative();
    case 0xa588: case 0xa65e: case 0xa7d6: case 0xa8f0: case 0xa998: case 0xa9ca:
    case 0xa9da: case 0xa9ea: return relative(!zero);
    case 0xa6ba: case 0xa814: case 0xa942: return relative(zero);
    case 0xa486: case 0xa748: case 0xa876: case 0xa98c: return relative(true,Exit::Tail);
    case 0xa742: case 0xa750: case 0xa7d2: case 0xa870: case 0xa87e: case 0xa8ec:
    case 0xa986: case 0xa99c: case 0xa9ee: case 0xa9f8: return call();
    case 0xa6fa: case 0xa706: case 0xa712: case 0xa7aa: case 0xa7b6: return branch(true);
    case 0xa6a4: case 0xa6dc: case 0xa780: case 0xa838: case 0xa8ae: case 0xa964:
        return branch(!(r.sr&Negative));
    case 0xa61c: case 0xa718: case 0xa7bc: return branch(r.sr&Carry);
    case 0xa796: case 0xa858: case 0xa8d4: case 0xa92a: return branch(r.sr&Negative);
    case 0xa478: case 0xa8dc: return repeat(0);
    case 0xa7c2: return repeat(2);
    // Shared state, panel requests and message selection
    case 0xa490: return test(load(address(),2));
    case 0xa462: case 0xa48a: case 0xa584: case 0xa590: case 0xa67e: case 0xa6e2:
    case 0xa7ea: case 0xa83e: case 0xa84e: case 0xa8b4: case 0xa904: case 0xa96a:
    case 0xa9a4: return move(1,load(address(),2));
    case 0xa614: case 0xa6ec: case 0xa79c: return move(0,load(address(),1),8);
    case 0xa728: case 0xa736: case 0xaa0a: case 0xaa10: case 0xaa16: return publish(literal(),1);
    case 0xa440: case 0xa496: case 0xa49c: case 0xa59c: case 0xa5a2: case 0xa5b6:
    case 0xa5bc: case 0xa5c8: case 0xa662: case 0xa668: case 0xa686: case 0xa68c:
    case 0xa696: case 0xa6a6: case 0xa6c2: case 0xa6c8: case 0xa71e: case 0xa754:
    case 0xa75a: case 0xa766: case 0xa76c: case 0xa7c6: case 0xa7f2: case 0xa7f8:
    case 0xa802: case 0xa81c: case 0xa822: case 0xa860: case 0xa882: case 0xa888:
    case 0xa894: case 0xa89a: case 0xa8e0: case 0xa90c: case 0xa912: case 0xa91c:
    case 0xa94a: case 0xa950: case 0xa976: case 0xa9ac: case 0xa9b2: case 0xa9bc:
    case 0xa9ce: case 0xa9de: case 0xa9f2: case 0xaa04: case 0xaa2a: case 0xaa30:
    case 0xaa36: return publish(literal(),2);
    case 0xa44c: case 0xa470: case 0xa8c4: return move(0,load(address(),2));
    case 0xa446: case 0xa480: case 0xa57e: case 0xa5a8: case 0xa5c2: case 0xa5ce:
    case 0xa69c: case 0xa6ce: case 0xa724: case 0xa772: case 0xa7cc: case 0xa808:
    case 0xa80c: case 0xa828: case 0xa866: case 0xa8a0: case 0xa8e6: case 0xa922:
    case 0xa956: case 0xa97c: case 0xa9c2: return increment(1);
    case 0xa6d8: case 0xa77c: case 0xa834: case 0xa8aa: case 0xa960: return increment(-1);
    case 0xa576: case 0xa92c: case 0xaa3e: return publish(immediate(),4);
    case 0xa72e: case 0xaa1c: return compare_panel_key();
    case 0xa4a2: case 0xa6b0: case 0xa938: return increment(2);
    case 0xa6ac: case 0xa934: return increment(3);
    case 0xa786: return move(2,load(address(),2));
    // Table offsets, quantities and result flags
    case 0xa450: case 0xa61e: return logical_shift(0,2);
    case 0xa452: case 0xa620: return filter(0);
    case 0xa42e: case 0xa560: return logical_shift(1,2);
    case 0xa430: case 0xa562: return filter(1);
    case 0xa594: case 0xa682: case 0xa6e6: case 0xa790: case 0xa7ee: case 0xa842:
    case 0xa852: case 0xa8b8: case 0xa8ce: case 0xa908: case 0xa96e: case 0xa9a8:
        return logical_shift(1,6);
    case 0xa612: return move(0,0,32);
    case 0xa65c: case 0xa670: case 0xa74c: case 0xa7dc: case 0xa87a: case 0xa8f6:
    case 0xa990: case 0xa9c8: case 0xa9d8: case 0xa9e8: return test(d[1],16);
    case 0xa676: case 0xa6b8: case 0xa6be: case 0xa6d4: case 0xa73e: case 0xa762:
    case 0xa778: case 0xa7e2: case 0xa812: case 0xa818: case 0xa830: case 0xa86c:
    case 0xa890: case 0xa8a6: case 0xa8fc: case 0xa940: case 0xa946: case 0xa95c:
    case 0xa982: case 0xa996: return change(1,1,true,16);
    case 0xa9fe: return compare(d[1],literal());
    case 0xa6f0: case 0xa6fc: case 0xa708: case 0xa7a0: case 0xa7ac: return compare(d[0],literal());
    case 0xa6f6: case 0xa702: case 0xa70e: case 0xa7a6: case 0xa7b2: return add(1,literal());
    case 0xa46c: return move(1,literal());
    case 0xa476: return change(1,1,false,16);
    case 0xa618: return change(0,literal(),true);
    // Party records, inventory and object pointers
    case 0xa58c: case 0xa67a: case 0xa6de: case 0xa78a: case 0xa7e6: case 0xa83a:
    case 0xa84a: case 0xa8b0: case 0xa8c8: case 0xa900: case 0xa966: case 0xa9a0: return local_point(2);
    case 0xa596: case 0xa684: case 0xa6e8: case 0xa792: case 0xa7f0: case 0xa844:
    case 0xa854: case 0xa8ba: case 0xa8d0: case 0xa90a: case 0xa970: case 0xa9aa:
        return offset(2,d[1]);
    case 0xa782: case 0xa8c0: return local_point(1);
    case 0xa468: return local_point(0);
    case 0xa5ae: return offset(2,literal());
    // Check recipients, edit lists, pay costs and recalculate member values
    case 0xa5b2: return test(load(r.a[2],1),8);
    case 0xa598: case 0xa692: case 0xa7fe: case 0xa918: case 0xa9b8: return test(load(r.a[2],2));
    case 0xaa24: return flag(r.a[1],literal(),Bit::Set);
    case 0xa6ea: case 0xa798: return move(1,take(2,2));
    case 0xa714: case 0xa71a: case 0xa7b8: case 0xa7be: return move(1,load(r.a[2],2));
    case 0xa716: case 0xa7ba: return compare(d[1],load(r.a[2],2),16);
    case 0xa71c: case 0xa7c0: return replace_stat(d[1]);
    case 0xa846: case 0xa8bc: return write_word(2,literal());
    case 0xa78e: case 0xa8cc: return move(1,take(1,2));
    case 0xa794: case 0xa856: case 0xa85a: case 0xa8d2: case 0xa8d6: return test(take(2,2));
    case 0xa85e: case 0xa8da: return replace_stat(load(r.a[2],2));
    case 0xa474: return append(0,d[1],2);
    case 0xa47c: return write_word(0,literal());
    case 0xa6a2: case 0xa928: return test(previous(2,2));
    case 0xa972: return flag(r.a[2],literal(),Bit::Clear);
    default: throw std::logic_error("Unknown techniques continuation");
    }
}

// Eligibility comes from the item record. The equipped mark belongs
// to one inventory row, even when the member has two identical items.
Step Display::choose_equipment() {
    constexpr unsigned item=0, key=0, member=0, bag=2, index=1, kind=1;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    case 0xab72: return move(key,0,32);
    case 0xab74: return move(key,load(address(),1),8);
    case 0xab78: return logical_shift(key,4);
    case 0xab7a: return point(item);
    case 0xab80: return offset(item,r.d[key]);
    case 0xab82: return move(member,load(address(),2));
    case 0xab86: return flag(r.a[item],r.d[member]);
    case 0xab88: return branch(!zero);

    // Refusal messages depend on the eligibility mask and the member.
    case 0xab8a: return publish(literal(),2);
    case 0xab90: return test(load(r.a[item],1),8);
    case 0xab92: return branch(zero);
    case 0xab94: return publish(literal(),2);
    case 0xab9a: return compare(r.d[member],literal());
    case 0xab9e: return branch(!zero);
    case 0xaba0: return publish(literal(),2);
    case 0xaba6: return publish(literal(),2);
    case 0xabac: return increment(1);
    case 0xabb0: return finish();

    // Identify the chosen row before deciding to remove or equip.
    case 0xabb2: return local_point(bag);
    case 0xabb6: return move(index,load(address(),2));
    case 0xabba: return logical_shift(index,6);
    case 0xabbc: return offset(bag,r.d[index]);
    case 0xabbe: return offset(bag,load(address(),2));
    case 0xabc2: return move(kind,previous(item,1),8);
    case 0xabc4: return filter(kind);
    case 0xabc8: return increment(1);
    case 0xabcc: return flag(r.a[bag],literal());
    case 0xabd0: return branch(!zero); // Already marked, remove it at $ABEE.
    case 0xabd2: return compare(r.d[kind],literal());
    case 0xabd6: return branch(zero);
    case 0xabd8: return compare(r.d[kind],literal());
    case 0xabdc: return branch(!zero);
    case 0xabde: return move(kind,6,32);
    case 0xabe0: return publish(r.d[kind],2);
    case 0xabe4: return finish();
    case 0xabe6: return publish(literal(),2);
    case 0xabec: return finish();
    default: throw std::logic_error("Unknown equipment choice step");
    }
}

// Equipment changes and the shared party and inventory operations.
// Keep the exchange cursor write at $ACFA even if its destination
// is in cartridge space. The bus still sees that write.
Step Display::equipment() {
    if(r.pc>=0xab72 && r.pc<0xabee) return choose_equipment();
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Local decisions, calls and shared exits
    case 0xaafe: case 0xab16: case 0xac04: case 0xac6c: case 0xacac: case 0xace0:
    case 0xae6c: return branch(!zero);
    case 0xabfe: case 0xac28: case 0xacc8: case 0xad94: case 0xae00: case 0xae42:
    case 0xae66: case 0xae96: return branch(zero);
    case 0xaa92: case 0xaaa8: case 0xaab6: case 0xaae4: case 0xab10: case 0xab28:
    case 0xab68: case 0xac40: case 0xac80: case 0xacfe: case 0xad3c: case 0xad4a:
    case 0xad8a: case 0xadae: case 0xadbc: case 0xadf6: case 0xae1a: case 0xae2c:
    case 0xae82: case 0xaec8: case 0xaee2: return finish();
    case 0xaa78: case 0xaa7c: case 0xaa80: case 0xaa84: case 0xaac6: case 0xaaca:
    case 0xaace: case 0xaad2: case 0xaad6: return relative();
    case 0xaaea: case 0xab6e: return relative(!zero);
    case 0xaab8: return relative(true,Exit::Tail);
    case 0xabf2: case 0xac46: case 0xad04: case 0xad1a: case 0xae48: case 0xae70:
    case 0xae76: case 0xae7e: return call();
    case 0xac08: case 0xac0c: case 0xac70: case 0xac74: case 0xad42: case 0xad66:
    case 0xad68: case 0xad6a: case 0xad6c: case 0xad6e: case 0xadb4: case 0xadd2:
    case 0xadd4: case 0xadd6: case 0xadd8: case 0xadda: return local_call();
    case 0xac14: case 0xac2c: case 0xae9a: return branch(true);
    case 0xacea: return branch(!(r.sr&Carry));
    case 0xad30: case 0xad74: case 0xade0: return branch(r.sr&Carry);
    case 0xad7a: case 0xade6: case 0xaeba: return branch(!(r.sr&(Carry|Zero)));
    case 0xaec0: return repeat(1);
    case 0xad46: case 0xadb8: return repeat(4);
    // Shared state, panel requests and message selection
    case 0xaae6: return test(load(address(),2));
    case 0xaaf2: case 0xab6a: case 0xac1c: case 0xac34: case 0xac4e: case 0xac64:
    case 0xac88: case 0xae32: case 0xae8a: case 0xae9c: case 0xaeac: case 0xaeca:
        return move(1,load(address(),2));
    case 0xae24: case 0xae4e: return move(0,load(address(),1),8);
    case 0xaa88: case 0xaada: case 0xab00: case 0xab06: case 0xab18: case 0xab1e:
    case 0xac0e: case 0xac5e: case 0xac76: case 0xad1e: case 0xad24: case 0xad32: return publish(literal(),2);
    case 0xacb2: case 0xacce: return move(0,load(address(),2));
    case 0xaa8e: case 0xaaa4: case 0xaab2: case 0xaae0: case 0xab0c: case 0xab24:
    case 0xab64: case 0xac7c: return increment(1);
    case 0xad2a: return compare_local();
    case 0xad38: return increment(-1);
    case 0xaa94: case 0xaa9c: case 0xaaaa: case 0xab54: case 0xab5c: return publish(immediate(),4);
    case 0xab34: case 0xab42: case 0xab50: return publish(d[0],4);
    case 0xabee: case 0xac42: case 0xad00: case 0xae44: case 0xae7a: return move(3,load(address(),2));
    case 0xad08: return publish(load(field(1),2),2);
    case 0xad0e: return publish(load(field(1),2),2);
    case 0xad14: return publish(load(field(1),2),2);
    // Table offsets, quantities and result flags
    case 0xac94: case 0xaca4: case 0xad8e: case 0xadfa: return filter(0);
    case 0xaa6e: case 0xaabc: return logical_shift(1,2);
    case 0xaa70: case 0xaabe: case 0xae5e: return filter(1);
    case 0xaaf6: case 0xac20: case 0xac38: case 0xac52: case 0xac8c: case 0xad52:
    case 0xad62: case 0xae36: case 0xae8e: case 0xaea4: case 0xaed2: return logical_shift(1,6);
    case 0xacb6: case 0xacd2: return logical_shift(0,6);
    case 0xada0: case 0xae0c: case 0xae4c: return move(0,0,32);
    case 0xad92: case 0xadfe: return move(2,d[0]);
    case 0xaca8: case 0xace6: return compare(d[0],literal(),16);
    case 0xaed8: return move(1,0,32);
    case 0xabfa: case 0xac00: case 0xae62: case 0xae68: return compare(d[1],literal());
    case 0xacdc: return change(0,1,false,16);
    case 0xae28: return keep(0);
    case 0xac98: case 0xad96: case 0xae02: case 0xae52: return logical_shift(0,4);
    case 0xab2e: case 0xab3c: case 0xab4a: return move(1,d[0]);
    case 0xab30: case 0xab3e: case 0xab4c: return swap(0);
    case 0xab32: case 0xab40: case 0xab4e: return move(0,d[1]);
    case 0xac06: case 0xac24: case 0xac6e: case 0xae6e: case 0xae92: return move(1,2,32);
    case 0xac0a: case 0xac2a: case 0xac72: case 0xae74: case 0xae98: return move(1,3,32);
    case 0xac68: return compare(d[1],literal(),16);
    case 0xac92: return move(0,d[1],8);
    case 0xacc6: return test(d[1],8);
    case 0xacd6: return move(0,~U{},32);
    case 0xacd8: return combine(1,d[1]|literal());
    case 0xacf0: return product(0,literal());
    case 0xacf4: return add(0,literal());
    case 0xad3e: case 0xadb0: return move(3,0,32);
    case 0xad40: case 0xadb2: return move(4,7,32);
    case 0xad44: case 0xadb6: return change(3,1,false,16);
    case 0xad4c: case 0xad5c: return move(1,d[3]);
    case 0xad70: case 0xaddc: return change(2,literal(),true,16);
    case 0xad76: case 0xade2: return compare(d[2],literal(),16);
    case 0xadbe: case 0xadc8: return move(2,d[3]);
    case 0xadc4: case 0xadce: return logical_shift(2,6);
    case 0xaeb6: return change(1,literal(),true,16);
    case 0xaebc: return negate(1);
    // Party records, inventory and object pointers
    case 0xaaee: case 0xac18: case 0xac2e: case 0xac4a: case 0xac82: case 0xacca:
    case 0xad5e: case 0xae2e: case 0xae86: case 0xaea0: case 0xaece: return local_point(2);
    case 0xaaf8: case 0xac22: case 0xac32: case 0xac3a: case 0xac54: case 0xac86:
    case 0xac8e: case 0xad64: case 0xae38: case 0xae90: case 0xaea6: case 0xaeb0:
    case 0xaed4: case 0xaedc: return offset(2,d[1]);
    case 0xacd4: return offset(2,d[0]);
    case 0xac9a: case 0xad7c: case 0xad98: case 0xade8: case 0xae04: case 0xae54: return point(0);
    case 0xad82: case 0xadee: return offset(0,d[2]);
    case 0xad4e: case 0xadc0: return local_point(1);
    case 0xad54: return offset(1,d[1]);
    case 0xacae: return local_point(0);
    case 0xaca0: case 0xacb8: case 0xacf8: case 0xad9e: case 0xae0a: case 0xae5a: return offset(0,d[0]);
    case 0xac56: case 0xae3a: return offset(2,load(address(),2));
    case 0xacec: return cursor(0,load(address(),4));
    case 0xadc6: return offset(1,d[2]);
    case 0xadca: return local_point(3);
    case 0xadd0: return offset(3,d[2]);
    case 0xaeaa: case 0xaeb4: return quick_advance(2,1);
    case 0xaeb2: return cursor(1,r.a[2]);
    // Check recipients, edit lists, pay costs and recalculate member values
    case 0xaafa: return test(load(field(2),2));
    case 0xaca2: case 0xad84: case 0xada8: case 0xadf0: case 0xae14: return move(0,load(r.a[0],1),8);
    case 0xabf6: case 0xae3e: return flag(r.a[2],literal(),Bit::Clear);
    case 0xab12: return test(load(field(2),1),8);
    case 0xab2a: case 0xab38: case 0xab46: return move(0,load(field(2),2));
    case 0xac16: case 0xae84: return move(0,load(r.a[2],1),8);
    case 0xac26: case 0xae94: return compare(d[0],load(r.a[2],1));
    case 0xac3c: return store_byte(r.a[2],literal());
    case 0xac5a: return flag(r.a[2],literal(),Bit::Set);
    case 0xac90: case 0xaeda: return move(1,load(r.a[2],1),8);
    case 0xacba: return append(0,literal(),1);
    case 0xacbe: case 0xacfa: return store_byte(r.a[0],literal());
    case 0xacc2: case 0xaede: return store_byte(r.a[2],load(address(),1));
    case 0xacde: return compare(d[1],take(2));
    case 0xace2: return clear_previous();
    case 0xad56: return write_field(load(field(1),2),1,true,2);
    case 0xad86: case 0xada4: case 0xadaa: return stat_change(field(1),false);
    case 0xad8c: return move(0,take(2),8);
    case 0xada2: case 0xae0e: return move(0,take(0),8);
    case 0xadf2: case 0xae10: case 0xae16: return stat_change(field(1),true);
    case 0xadf8: return move(0,take(3),8);
    case 0xae5c: return move(1,load(r.a[0],1),8);
    case 0xaea8: return adjust(r.a[2],1,true,true);
    case 0xaebe: return append(1,take(2),1);
    case 0xaec4: return store_byte(r.a[1],literal());
    case 0xaed6: return adjust(r.a[2],1,false,true);
    default: throw std::logic_error("Unknown equipment continuation");
    }
}
} // namespace psii::timing
