// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
Step Display::video() {
    if(r.pc<0x60ac) return blocks();
    if(r.pc<0x61ec) return tiles();
    if(r.pc<0x63c2) return fade();
    return cycle();
}

Step Display::blocks() {
    // Output a rectangle, preserving the horizontal and vertical
    // inclusive counters and advancing the display command per row.
    if(r.pc<0x5e8e) switch(r.pc) {
    case 0x5e6a: return point(2);
    case 0x5e70: return point(3);
    case 0x5e76: return move(7,immediate(),32);
    case 0x5e7c: return port_address(r.d[0],2);
    case 0x5e7e: return move(4,r.d[1]);
    case 0x5e80: return write_word(3,take(1,2));
    case 0x5e82: return repeat(4);
    case 0x5e86: return add(0,r.d[7],32);
    case 0x5e88: return repeat(2);
    case 0x5e8c: return finish();
    default: throw std::logic_error("Unknown row transfer");
    }
    // The first reader always writes to the same display port. The
    // second appends in RAM. The third feeds a bounded staging area.
    if(r.pc<0x5eea) return expand(0x5e8e);
    if(r.pc==0x5eea) return point(5);
    if(r.pc<0x5f00) return copy_to_port(6,5);
    if(r.pc==0x5f00 || r.pc==0x5f70) return branch(true);
    if(r.pc==0x5f02 || r.pc==0x5f72) return finish();
    if(r.pc<0x5f60) return expand(0x5f04);
    if(r.pc<0x5f70) return copy_pair(6,4);
    if(r.pc>=0x5f96 && r.pc<0x5ff2) return expand(0x5f96);
    if(r.pc>=0x5ff2 && r.pc<0x6002) return copy_pair(6,1);
    return queue();
}

Step Display::expand(unsigned base) {
    auto& d=r.d;
    // One control byte per group. Zero supplies 32 literal bytes. A
    // negative value terminates the stream. Positive values give a
    // count of (color, mask) records. Each mask covers 32 positions.
    switch(r.pc-base) {
    case 0: return local_point(3);
    case 4: return move(0,0,32);
    case 6: return move(2,0,32);
    case 8: return move(2,take(0),8);
    case 0x0a: return relative(r.sr&Zero);
    case 0x0e: return relative(r.sr&Negative);
    case 0x12: return change(2,1,true,16);
    case 0x14: return local_point(2);
    case 0x18: return cursor(3,r.a[2]);
    case 0x1a: return move(3,take(0),8);
    case 0x1c: case 0x20: case 0x24: case 0x28: return move(4,take(0),8);
    case 0x1e: return logical_shift(4,8);
    case 0x22: case 0x26: return logical_shift(4,8,false,32);
    case 0x2a: return combine(0,d[0]|d[4],32);
    case 0x2c: case 0x48: return move(7,31,32);
    case 0x2e: return logical_shift(4,1,false,32);
    case 0x30: return relative(!(r.sr&Carry));
    case 0x34: return store_byte(r.a[2],B(d[3]));
    case 0x36: return quick_advance(2,1);
    case 0x38: return repeat(7);
    case 0x3c: return repeat(2);
    // Only read additional bytes at positions not covered by any mask.
    case 0x40: return move(1,~U{},32);
    case 0x42: return combine(1,d[1]^d[0],32);
    case 0x44: return relative(r.sr&Zero);
    case 0x4a: return logical_shift(0,1,false,32);
    case 0x4c: return relative(r.sr&Carry);
    case 0x50: return store_byte(r.a[3],B(take(0)));
    case 0x52: return quick_advance(3,1);
    case 0x54: return repeat(7);
    case 0x58: return local_point(6);
    default: throw std::logic_error("Unknown mask expansion");
    }
}

Step Display::queue() {
    auto& d=r.d;
    if(r.pc>=0x6052 && r.pc<0x6062) return copy_to_port(0,1);
    switch(r.pc) {
    // Stage up to sixteen groups. A finished stream can still have
    // data to send before the next request takes its place.
    case 0x5f74: return test(load(address(),4),32);
    case 0x5f78: case 0x601c: case 0x604e: case 0x6072: return relative(r.sr&Zero);
    case 0x5f7c: case 0x6018: case 0x604a: case 0x606e: return move(0,load(address(),1),8);
    case 0x5f80: return relative(!(r.sr&Zero));
    case 0x5f84: return local_point(1);
    case 0x5f88: case 0x6010: case 0x6076: return publish(literal(),1);
    case 0x5f8e: return cursor(0,load(address(),4));
    case 0x5f92: return move(6,literal());
    case 0x6002: return adjust(address(),1,false,true);
    case 0x6006: return repeat(6);
    case 0x600a: return publish(r.a[0],4);

    // Split the VRAM address across two control writes. After each
    // 32-byte group advance the destination and consume one count.
    case 0x6020: return move(5,load(address(),2));
    case 0x6024: return move(6,d[5]);
    case 0x6026: return filter(5);
    case 0x602a: return combine(5,d[5]|literal(),16);
    case 0x602e: return send(d[5],2);
    case 0x6034: return rotate_address(6);
    case 0x6036: return filter(6);
    case 0x603a: return send(d[6],2);
    case 0x6040: case 0x607c: return local_point(0);
    case 0x6044: case 0x608a: return point(1);
    case 0x6062: {
        W stride=literal();
        U dest=address();
        // Unlike the short counter change below, the immediate add
        // samples the interrupt during the write, after prefetch.
        return write_back(dest,sum(load(dest,2),stride,16),false,true);
    }
    case 0x6068: return adjust(address(),1,true,true);
    case 0x606c: return branch(true);
    case 0x6080: case 0x6098: return local_point(1);
    case 0x6084: return call();

    // Append each source pointer and zero-extended destination pair.
    case 0x6090: case 0x6092: return add(0,d[0]);
    case 0x6094: return cursor(2,load(indexed(1),4));
    case 0x609c: return move(1,take(2,2));
    case 0x609e: return copy_pair(2,1);
    case 0x60a0: return move(0,0,32);
    case 0x60a2: return move(0,take(2,2));
    case 0x60a4: return append(1,d[0],4);
    case 0x60a6: return repeat(1);
    case 0x600e: case 0x6016: case 0x6088: case 0x60aa: return finish();
    default: throw std::logic_error("Unknown video queue continuation");
    }
}
} // namespace psii::timing
