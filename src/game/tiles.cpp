// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
Step Display::tiles() {
    auto& d=r.d;
    const bool carry=r.sr&Carry;
    if(r.pc>=0x619a) return codes();
    switch(r.pc) {
    // The header gives a tile count and chooses plain rows or deltas
    // from the preceding row. Expand each tile into eight rows.
    case 0x60ac: return preserve(true,false);
    case 0x60b0: return point(3);
    case 0x60b6: return point(4);
    case 0x60bc: return branch(true);
    case 0x60c8: return local_point(1);
    case 0x60cc: return move(2,take(0,2));
    case 0x60ce: return logical_shift(2,1);
    case 0x60d0: return branch(!carry);
    case 0x60d2: return offset(3,literal());
    case 0x60d6: return logical_shift(2,2);
    case 0x60d8: return cursor(5,U(std::int16_t(d[2])));
    case 0x60da: case 0x613a: return move(3,8,32);
    case 0x60dc: return move(2,0,32);
    case 0x60de: case 0x6138: return move(4,0,32);
    case 0x60e0: return call();
    case 0x60e4: case 0x60e8: case 0x611c: case 0x614e: case 0x616a:
        return move(5,take(0),8);
    case 0x60e6: case 0x611a: case 0x614c: case 0x6168:
        return logical_shift(5,8,false,16,true);
    case 0x60ea: return move(6,literal());
    case 0x60ee: return local_call();
    case 0x60f0: return preserve(true,true);

    // Peek at eight bits of the input window. A reserved high prefix
    // takes a literal run instead of indexing the prefix table.
    case 0x60f6: return move(7,d[6]);
    case 0x60f8: return change(7,8,true,16);
    case 0x60fa: case 0x6152: return move(1,d[5]);
    case 0x60fc: return logical_shift(1,d[7]&63,true);
    case 0x60fe: return compare(d[1],literal());
    case 0x6102: case 0x6116: case 0x6148: case 0x6164: return branch(!carry);
    case 0x6104: case 0x6124: case 0x6158: return filter(1);
    case 0x6108: return add(1,d[1]);
    case 0x610a: return move(0,load(indexed(1,1),1),8);
    case 0x610e: return move(0,U(std::int8_t(d[0])));
    case 0x6110: return change(6,d[0],true,16);
    case 0x6112: case 0x6144: case 0x6160: return compare(d[6],literal(),16);
    case 0x6118: case 0x614a: case 0x6166: return change(6,8,false,16);
    case 0x611e: return move(1,load(indexed(1,1),1),8);
    case 0x6122: case 0x6156: return move(0,d[1]);
    case 0x6128: case 0x615c: return filter(0);
    case 0x612c: return logical_shift(0,4,true);
    // Append a pixel, then send one packed row at a time.
    case 0x612e: return logical_shift(4,4,false,32);
    case 0x6130: return combine(4,d[4]|d[1]);
    case 0x6132: return change(3,1,true,16);
    case 0x6134: return branch(!(r.sr&Zero));
    case 0x6136:
        if(!region(r.pc)->allows(r.pc,r.a[3])) throw std::logic_error("Invalid tile output");
        clocks(0);
        jump(r.a[3]);
        return {};
    case 0x613c: return repeat(0);
    case 0x6140: case 0x616c: return branch(true);
    case 0x6142: return change(6,6,true,16);
    case 0x6150: return change(6,7,true,16);
    case 0x6154: return logical_shift(1,d[6]&63,true);

    // Direct port or advancing buffer, with or without cumulative XOR.
    case 0x616e: return port_address(d[4],4);
    case 0x6178: case 0x618e: return combine(2,d[2]^d[4],32);
    case 0x617a: return port_address(d[2],4);
    case 0x6184: return append(4,d[4],4);
    case 0x6190: return append(4,d[2],4);
    case 0x6170: case 0x617c: case 0x6186: case 0x6192: return quick_advance(5,~U{});
    case 0x6172: case 0x617e: case 0x6188: case 0x6194: return move(4,r.a[5]);
    case 0x6174: case 0x6180: case 0x618a: case 0x6196: return branch(!(r.sr&Zero));
    case 0x60f4: case 0x6176: case 0x6182: case 0x618c: case 0x6198: return finish();
    default: throw std::logic_error("Unknown tile row continuation");
    }
}

Step Display::codes() {
    // Each table word holds a bit length, repeat count and pixel.
    // Short codes fill all entries sharing the same prefix.
    auto& d=r.d;
    switch(r.pc) {
    case 0x619a: case 0x61a6: case 0x61ca: case 0x61d4: return move(0,take(0),8);
    case 0x619c: case 0x61a8: return compare(d[0],literal());
    case 0x61a0: case 0x61c8: return branch(!(r.sr&Zero));
    case 0x61a2: return finish();
    case 0x61a4: return move(7,d[0]);
    case 0x61ac: return branch(!(r.sr&Carry));
    case 0x61ae: case 0x61be: return move(1,d[0],8);
    case 0x61b0: return filter(7);
    case 0x61b4: return filter(1);
    case 0x61b8: case 0x61c2: return combine(7,d[7]|d[1],16);
    case 0x61ba: return filter(0);
    case 0x61c0: return logical_shift(1,8);
    case 0x61c4: return move(1,8,32);
    case 0x61c6: return change(1,d[0],true,16);
    case 0x61cc: case 0x61d8: return add(0,d[0]);
    case 0x61ce: case 0x61e0: return indexed_word(d[7],1,0);
    case 0x61d2: case 0x61ea: return branch(true);
    case 0x61d6: return logical_shift(0,d[1]&63);
    case 0x61da: return move(5,1,32);
    case 0x61dc: return logical_shift(5,d[1]&63);
    case 0x61de: return change(5,1,true,16);
    case 0x61e4: return change(0,2,false,16);
    case 0x61e6: return repeat(5);
    default: throw std::logic_error("Unknown tile prefix continuation");
    }
}
} // namespace psii::timing
