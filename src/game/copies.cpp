// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
Step Display::copies() {
    // These unrolled runs have several shorter entry points. Each long
    // can be interrupted independently. Forward overlap is intentional.
    auto& d=r.d;
    if(r.pc>=0x6d18 && r.pc<0x6d58) return append(1,d[1],4);
    if(r.pc>=0x6d5a && r.pc<0x6d9a) return copy_pair(0,1);
    switch(r.pc) {
    case 0x6d58: case 0x6d9a: return finish();

    // Reveal a picture one mask at a time, or erase it with the
    // shorter sequence. Each pass waits for real screen updates.
    case 0x6bbe: case 0x6c54: return point(2);
    case 0x6bc4: case 0x6c5a: return point(3);
    case 0x6bca: case 0x6c60: return point(1);
    case 0x6bd0: return move(5,63,32);
    case 0x6c66: return move(5,31,32);
    case 0x6bd2: return move(4,3,32);
    case 0x6bd4: case 0x6c68: return publish(literal(),1);
    case 0x6bda: case 0x6c6e: return call();
    case 0x6bde: return repeat(4);
    case 0x6be2: return local_call();
    case 0x6be4: case 0x6c9c: return quick_advance(1,1);
    case 0x6be6: case 0x6c9e: return repeat(5);

    // Protect one row, not the whole effect. A pending interrupt can
    // take effect as soon as the status changes back.
    case 0x6bec: return point(0);
    case 0x6bf2: case 0x6c72: return move(4,d[0],32);
    case 0x6bf4: case 0x6c74: case 0x6c92: case 0x6c96: return swap(4);
    case 0x6bf6: case 0x6c76: return move(6,d[7]);
    case 0x6bf8: case 0x6bfe: case 0x6c78: case 0x6c7e: return interrupt_mask();
    case 0x6bfc: case 0x6c7c: return local_call();
    case 0x6c02: case 0x6c86: return change(4,literal(),false,16);
    case 0x6c06: return offset(0,literal());
    case 0x6c0a: case 0x6c98: return repeat(6);
    case 0x6c82: return filter(4);
    case 0x6c8a: return move(3,d[4]);
    case 0x6c8c: return filter(3);
    case 0x6c90: return rotate_address(3);
    case 0x6c94: return add(4,d[3]);

    // Choose which part of the old word to keep. For a reveal, combine
    // the selected source pixels with the display data. For an erase,
    // only the masked part of the display data survives.
    case 0x6c10: case 0x6ca4: return move(1,0,32);
    case 0x6c12: case 0x6c1e: case 0x6ca6: return move(2,immediate(),32);
    case 0x6c18: case 0x6cac: return move(1,load(r.a[1],1),8);
    case 0x6c1a: case 0x6cae: return shift(1,1,true);
    case 0x6c1c: return branch(!(r.sr&Carry));
    case 0x6c24: case 0x6cb0: return register_flag(1,true);
    case 0x6c28: case 0x6cb4: return branch(r.sr&Zero);
    case 0x6c2a: case 0x6cb6: return swap(2);
    case 0x6c2c: return cursor(4,r.a[0]);
    case 0x6c2e: return offset(4,d[1]);
    case 0x6c30: case 0x6cb8: return move(3,d[4],32);
    case 0x6c32: case 0x6cba: return add(3,d[1]);
    case 0x6c34: return move(1,load(r.a[4],2));
    case 0x6c36: case 0x6cd2: return combine(1,d[1]&d[2],16);
    case 0x6c38: case 0x6cbc: return filter(3);
    case 0x6c3c: case 0x6c40: case 0x6c48: case 0x6c4c:
    case 0x6cc0: case 0x6cc4: case 0x6ccc: case 0x6cd0: return swap(3);
    case 0x6c3e: case 0x6c4a: case 0x6cc2: case 0x6cce: return port_address(d[3],2);
    case 0x6c42: return move(2,load(r.a[3],2));
    case 0x6cc6: return move(1,load(r.a[3],2));
    case 0x6c44: case 0x6cc8: return combine(3,d[3]|literal(),16);
    case 0x6c4e: return combine(2,d[2]|d[1],16);
    case 0x6c50: case 0x6cd4: {
        W word=d[r.pc==0x6c50?2:1];
        r.output=word;
        flags(word,16);
        store(r.a[3],word,2);
        return next();
    }
    case 0x6bea: case 0x6c0e: case 0x6c52: case 0x6ca2: case 0x6cd6: return finish();
    default: throw std::logic_error("Unknown picture effect continuation");
    }
}
} // namespace psii::timing
