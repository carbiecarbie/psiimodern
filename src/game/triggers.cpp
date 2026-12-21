// SPDX-License-Identifier: GPL-3.0-or-later
// Map arrivals and scripted movement.
#include "game/exploration.h"

namespace psii::timing {
Step Exploration::triggers() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // The high byte selects work on arrival. The low byte selects a
    // continuing effect during subsequent field updates. Zero is idle.
    case 0x7e02: case 0x809c: return move(1,load(address(),1),8);
    case 0x7e0a: case 0x7e6a: case 0x7ee4: case 0x7f14: case 0x7f44: case 0x7f80:
    case 0x7fb0: case 0x7fce: case 0x7fd4: case 0x7fda: case 0x7ff2: case 0x8010:
    case 0x8022: case 0x8028: case 0x8070: case 0x8082: case 0x80a4: case 0x80ac:
    case 0x80d4: case 0x810e: case 0x8130: case 0x815c: case 0x8192: case 0x81e6:
        return change(1,1,true);
    case 0x7e06: case 0x7e0c: case 0x7e6c: case 0x7ed4: case 0x7ee6: case 0x7f16:
    case 0x7f46: case 0x7f82: case 0x7fb2: case 0x7fd0: case 0x7fd6: case 0x7fdc:
    case 0x7ff4: case 0x8012: case 0x8024: case 0x802a: case 0x8072: case 0x8084:
    case 0x80a0: case 0x80a6: case 0x80ae: case 0x80d6: case 0x8110: case 0x8132:
    case 0x815e: case 0x8164: case 0x816a: case 0x8170: case 0x8194: case 0x819a:
    case 0x81e8: return branch(!zero);

    // The first scenes replace a rectangle and load patterns and
    // colors before asking the interaction code to continue the event.
    case 0x7e0e: case 0x7e30: case 0x7e6e: case 0x7ea4: return interrupt_mask();
    case 0x7e12: case 0x7e72: case 0x7e86: return point(1);
    case 0x7e18: case 0x7e78: case 0x7e8c: return move(0,immediate(),32);
    case 0x7e1e: case 0x7e7e: return move(1,27,32);
    case 0x7e20: case 0x7e80: return move(2,13,32);
    case 0x7e22: case 0x7e3a: case 0x7e40: case 0x7e82:
    case 0x7e96: case 0x7eae: case 0x7eb4: return call();
    case 0x7e26: case 0x7e9a: return send(immediate(),4);
    case 0x7e34: case 0x7ea8: return point(0);
    case 0x7e3e: return move(0,53,32);
    case 0x7e92: return move(1,5,32);
    case 0x7e94: return move(2,3,32);
    case 0x7eb2: return move(0,54,32);
    case 0x7ed0: return test(load(address(),2));
    case 0x7e44: case 0x7e4a: case 0x7e50: case 0x7e56:
    case 0x7eb8: case 0x7ebe: case 0x7ec4: case 0x7eca: return publish(literal(),2);
    case 0x7e5c: case 0x7e62: case 0x7ed6: case 0x7edc: case 0x7f0c:
    case 0x7f3c: case 0x7f72: case 0x7f78: case 0x7fa8: case 0x7fc6: return publish(literal(),1);

    // Other arrivals choose a destination, message or timer. Keep the
    // empty selections as real returns in the sequence of choices.
    case 0x7ee8: case 0x7eee: case 0x7ef4: case 0x7efa: case 0x7f00: case 0x7f06:
    case 0x7f18: case 0x7f1e: case 0x7f24: case 0x7f2a: case 0x7f30: case 0x7f36:
    case 0x7f48: case 0x7f4e: case 0x7f54: case 0x7f5a: case 0x7f60: case 0x7f66:
    case 0x7f6c: case 0x7f84: case 0x7f8a: case 0x7f90: case 0x7f96: case 0x7f9c:
    case 0x7fa2: case 0x7fb4: case 0x7fba: case 0x7fc0: case 0x7fde: case 0x7fe4:
    case 0x7fea: case 0x7ff6: case 0x7ffc: case 0x8002: case 0x8008: case 0x8014:
    case 0x801a: case 0x8074: case 0x807a: case 0x8086: case 0x808c: case 0x8094:
        return publish(literal(),2);

    // Place the two timed effects in the records after the scene actor.
    // The shared object pass will update each one independently.
    case 0x802c: case 0x8038: case 0x803e: case 0x8044: case 0x804a:
    case 0x8050: case 0x8056: case 0x805c: case 0x8062: case 0x8068: return publish(literal(),2);
    case 0x8032: return add_request();

    // Two forms of screen shake use separate draws on each axis.
    // One splits a draw between the two planes and then counts down.
    case 0x80a8: case 0x80d0: case 0x8156: return relative();
    case 0x80b0: case 0x80c0: case 0x80d8: case 0x80f2: return move(2,load(address(),2));
    case 0x80b4: case 0x80c4: return filter(2);
    case 0x80b8: case 0x80c8: case 0x80e2: case 0x80fc: case 0x8112: case 0x8226: return call();
    case 0x80bc: case 0x80cc: case 0x80ee: case 0x8108: return publish(d[0],4);
    case 0x80dc: case 0x80f6: return keep(2,32);
    case 0x80e6: case 0x8100: return keep(0,32);
    case 0x80ec: case 0x8106: return add(0,d[2],32);
    case 0x822a: return move(1,d[0]);
    case 0x822c: case 0x8238: return filter(0);
    case 0x8230: case 0x823c: return add(0,d[2]);
    case 0x8232: return swap(0);
    case 0x8234: return move(0,d[1]);
    case 0x8236: return logical_shift(0,8,true);

    // Delay a transition until its countdown or the last window ends.
    case 0x8116: case 0x8134: case 0x813c: case 0x8160: case 0x8166: case 0x816c:
    case 0x8172: case 0x8196: case 0x81ea: case 0x81f2: case 0x8240: return test(load(address(),2));
    case 0x811a: case 0x8176: case 0x81a4: case 0x81ba: case 0x8244: return branch(zero);
    case 0x811c: case 0x8122: case 0x8128: case 0x8144: case 0x814a: case 0x8150:
    case 0x81da: return copy_local();
    case 0x8138: case 0x8140: case 0x81ee: case 0x81f6: return relative(!zero);
    case 0x8178: case 0x8246: return increment(-1);
    case 0x817e: case 0x8184: case 0x818a: case 0x8252: return publish(literal(),2);
    case 0x824c: return publish(literal(),1);

    // Pan one pixel toward the target on each axis. A nonzero
    // displacement gives the current return to the scrolling routine.
    case 0x819c: return move(0,load(address(),2));
    case 0x81a0: return change(0,load(address(),2),true,16);
    case 0x81a6: case 0x81bc: return branch(!(r.sr&Carry));
    case 0x81a8: return move(0,U(-1),32);
    case 0x81aa: case 0x81c0: return branch(true);
    case 0x81ac: return move(0,1,32);
    case 0x81ae: return publish(d[0],2);
    case 0x81b2: return move(1,load(address(),2));
    case 0x81b6: return change(1,load(address(),2),true,16);
    case 0x81be: return move(1,U(-1),32);
    case 0x81c2: return move(1,1,32);
    case 0x81c4: return publish(d[1],2);
    case 0x81c8: return test(d[0]);
    case 0x81ca: case 0x81d0: return relative(!zero);
    case 0x81ce: return test(d[1]);
    case 0x81d4: return publish(literal(),2);
    case 0x81e0: return increment(1);

    // This fight tests four consecutive words. It never asks for an
    // encounter roll, even when the player has turned random fights off.
    case 0x81fa: return move(0,literal());
    case 0x81fe: return local_point(1);
    case 0x8202: case 0x8206: case 0x820a: case 0x820e: return compare(d[0],take(1,2),16);
    case 0x8204: case 0x8208: case 0x820c: case 0x8210: return branch(!zero);
    case 0x8212: case 0x821e: return publish(literal(),2);
    case 0x8218: return publish(literal(),1);
    case 0x7e08: case 0x7e68: case 0x7ee2: case 0x7f12: case 0x7f42: case 0x7f7e:
    case 0x7fae: case 0x7fcc: case 0x7fd2: case 0x7fd8: case 0x7ff0: case 0x800e:
    case 0x8020: case 0x8026: case 0x806e: case 0x8080: case 0x8092: case 0x809a:
    case 0x80a2: case 0x810c: case 0x812e: case 0x815a: case 0x817c: case 0x8190:
    case 0x81e4: case 0x8224: case 0x823e: case 0x824a: case 0x8258: return finish();
    default: throw std::logic_error("Unknown map trigger step");
    }
}
}
