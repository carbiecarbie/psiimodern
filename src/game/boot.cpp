// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
Step Display::boot() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Exception vectors land three idle instructions before reset.
    case 0x200: case 0x202: case 0x204: return next();
    case 0x206: case 0x264: return move(0,load(absolute(),1),8);
    case 0x20c: case 0x26a: return keep(0);
    case 0x210: case 0x224: return branch(zero);
    case 0x212: return send(immediate(),4); // Later hardware only.
    case 0x21c: return system_flag();
    case 0x226: {
        U signature=immediate();
        return compare(load(address(),4),signature,32);
    }
    case 0x22e: return relative(zero);
    // Sum every word from the end of the header through the last
    // address specified by the cartridge. Keep the 16-bit wrap.
    case 0x232: return cursor(0,immediate());
    case 0x238: case 0x248: return cursor(1,immediate());
    case 0x23e: return move(0,load(r.a[1],4),32);
    case 0x240: return move(1,0,32);
    case 0x242: return add(1,take(0,2));
    case 0x244:
        sum(d[0],r.a[0],32,true,true);
        next(true);
        clocks(2);
        return {};
    case 0x246: return branch(!(r.sr&Carry));
    case 0x24e: return compare(d[1],load(r.a[1],2),16);
    case 0x250: return relative(!zero);

    // A warm start preserves the top 512 bytes. Both starts still
    // clear lower RAM and initialize video, sound and the controllers.
    case 0x254: return local_point(6);
    case 0x258: case 0x280: return move(7,0,32);
    case 0x25a: case 0x282: return move(6,literal());
    case 0x25e: case 0x286: return append(6,d[7],4);
    case 0x260: case 0x288: return repeat(6);
    case 0x26e: return publish(d[0],1);
    case 0x272: return publish(immediate(),4);
    case 0x27a: return point(6);
    case 0x28c: case 0x290: case 0x294: case 0x2e6: return call();
    case 0x298: return publish(literal(),1);

    // Every mode returns to this loop. Its jump slot inherits the
    // original call so the next mode can reuse the stack.
    case 0x29e: return move(0,load(address(),1),8);
    case 0x2a2: return filter(0);
    case 0x2a6: return logical_shift(0,1);
    case 0x2a8: return dispatch_offset(d[0],true);
    case 0x2ac: case 0x302: return branch(true);
    case 0x2ae: case 0x2b6: case 0x2be: case 0x2c6: case 0x2ce: case 0x2d6: case 0x2de: {
        U target=U(operand())<<16;
        target|=r.prefetch;
        r.input=r.prefetch;
        r.pc+=2;
        clocks(0);
        jump(target);
        // The map loop can still hand this slot to the shared defeat
        // sequence. Its entry stays in the mode owner until that choice.
        return target==0x7c14 ? Step{} : Step{Exit::Tail};
    }
    // The failed checksum fills the palette once and spins forever.
    case 0x2ea: return send(immediate(),4);
    case 0x2f4: return move(7,63,32);
    case 0x2f6: return send(literal(),2);
    case 0x2fe: return repeat(7);
    default: throw std::logic_error("Unknown startup continuation");
    }
}
} // namespace psii::timing
