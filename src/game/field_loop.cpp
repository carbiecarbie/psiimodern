// SPDX-License-Identifier: GPL-3.0-or-later
// Entering and updating a map.
#include "game/exploration.h"

namespace psii::timing {
Step Exploration::field_loop() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Fade and blank the screen before changing tables. Clear the
    // window queue and objects in the original sizes and order.
    case 0x7c14: case 0x7d58: case 0x7db2: return compare_local();
    case 0x7c1a: case 0x7c92: case 0x7ce4: case 0x7d5e: return branch(zero);
    case 0x7c1c: case 0x7c22: case 0x7c38: case 0x7c84: return call();
    case 0x7c20: case 0x7d64: return branch(true);
    case 0x7c26: case 0x7c3c: case 0x7d4a: return interrupt_mask();
    case 0x7c2a: case 0x7cee: case 0x7d3c: return move(0,load(address(),2));
    case 0x7c2e: return keep(0);
    case 0x7c32: case 0x7d44: return send(d[0],2);
    case 0x7c40: case 0x7ca0: return local_point(6);
    case 0x7c44: case 0x7ca4: return move(7,0,32);
    case 0x7c46: case 0x7ca6: return move(6,literal());
    case 0x7c4a: case 0x7caa: return append(6,d[7],4);
    case 0x7c4c: case 0x7cac: return repeat(6);
    case 0x7c50: case 0x7c56: case 0x7c6c: case 0x7c72: return publish(literal(),2);
    case 0x7c5c: return cursor(0,immediate());
    case 0x7c62: return publish(r.a[0],4);
    case 0x7c66: return call_absolute();
    case 0x7c78: return point(0);
    case 0x7c7e: return point(4);
    case 0x7c88: case 0x7c8e: case 0x7cb0: case 0x7ce0: return test(load(address(),2));
    case 0x7c8c: case 0x7cb4: case 0x7d0e: return branch(!zero);

    // Restore vehicle and leader coordinates, load terrain, place
    // objects, then let an arrival event change the cast before drawing.
    case 0x7c94: case 0x7c9a: case 0x7cc2: case 0x7cc8: return copy_local();
    case 0x7cb6: case 0x7cbc: case 0x7cce: return publish(literal(),2);
    case 0x7cd4: case 0x7cd8: case 0x7cdc: return call();
    case 0x7ce6: return local_point(0);
    case 0x7cea: return move(1,literal());
    case 0x7cf2: return change(0,1,true,16);
    case 0x7cf4: return branch(r.sr&Negative);
    case 0x7cf6: return write_word(0,literal());
    case 0x7cfa: return write_field(d[1],0,false,2);
    case 0x7cfe: return change(1,8,false,16);
    case 0x7d00: return offset(0,literal());
    case 0x7d04: return repeat(0);
    case 0x7d08: return local_flag(Bit::Clear);
    case 0x7d10: case 0x7d14: case 0x7d1e: return call();
    case 0x7d18: return call_absolute();
    case 0x7d22: return move(0,0,32);
    case 0x7d24: case 0x7d28: case 0x7d2c: case 0x7d30: case 0x7d34: case 0x7d38:
        return publish(d[0],2);
    case 0x7d40: return combine(0,d[0]|literal());
    case 0x7d4e: case 0x7d6e: return publish(literal(),1);
    case 0x7d54: case 0x7d60: case 0x7d66: return call();

    // Pause, wait for the display, then run the map, menu and
    // interaction in order. Test danger only after scripted effects.
    case 0x7d6a: case 0x7d74: case 0x7d7e: case 0x7d82: case 0x7d86:
    case 0x7d8a: case 0x7d8e: case 0x7d92: case 0x7d9c: case 0x7da6: return call();
    case 0x7d96: case 0x7da0: return call_absolute();
    case 0x7d78: case 0x7dce: case 0x7dd6: return test(load(address(),2));
    case 0x7d7c: return branch(!zero);
    case 0x7daa: return local_flag();
    case 0x7db0: case 0x7dbe: case 0x7dda: case 0x7de4: return branch(zero);
    case 0x7db8: return branch(!(r.sr&Carry));
    case 0x7dba: return test(load(address(),1),8);
    case 0x7dc0: case 0x7dc4: return increment(1);
    case 0x7dc8: return branch(true);
    case 0x7dca: return increment(-1);
    // A requested reload returns immediately. Mode zero continues
    // into the shared defeat screen. A fight returns to mode selection.
    case 0x7dd2: return relative(!zero);
    case 0x7ddc: return move(0,load(address(),1),8);
    case 0x7de0: return keep(0);
    case 0x7de6: return publish(literal(),1);
    case 0x7dec: case 0x7df6: return compare_panel_key();
    case 0x7df2: case 0x7dfc: return relative(zero);
    case 0x7e00: return finish();
    default: throw std::logic_error("Unknown field loop step");
    }
}
}
