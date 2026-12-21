// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
// Only the odd lane carries cartridge RAM. Preserve each byte cycle,
// the order of the two copies and the gap between writes. The host
// decides when it can publish a full image separately.
Step Display::disk() {
    auto& d=r.d;
    switch(r.pc) {
    // Save the selected slot, then its partner four slots away.
    // Copy the party, flags and general data in that order. Only the
    // first 926 bytes enter the sum. Append the sum and signature.
    case 0xd610: case 0xd614: case 0xd704: case 0xd70a: return move(0,d[5]);
    case 0xd612: case 0xd706: case 0xd70e: return local_call();
    case 0xd616: case 0xd70c: return change(0,4,false,16);
    case 0xd618: case 0xd676: case 0xd6aa: case 0xd6d4: case 0xd71e: return point(0);
    case 0xd61e: case 0xd67c: case 0xd6b0: case 0xd6de: case 0xd724: return logical_shift(0,8);
    case 0xd620: case 0xd67e: case 0xd6b2: case 0xd6e0: case 0xd726: return logical_shift(0,3);
    case 0xd622: case 0xd680: case 0xd6b4: case 0xd6e2: case 0xd728: return offset(0,d[0]);
    case 0xd624: case 0xd682: case 0xd72a: return move(3,0,32);
    case 0xd626: case 0xd684: case 0xd6b6: return move(2,0,32);
    case 0xd628: case 0xd63c: case 0xd650: case 0xd664:
    case 0xd72c: case 0xd73c: case 0xd74c: return local_point(1);
    case 0xd62c: case 0xd640: case 0xd654: case 0xd686:
    case 0xd6f0: case 0xd730: case 0xd740: case 0xd750: return move(1,literal());
    case 0xd630: case 0xd644: case 0xd658: return move(2,take(1),8);
    case 0xd632: case 0xd646: case 0xd65a: return store_byte(r.a[0],d[2]);
    case 0xd634: case 0xd648: case 0xd65c: case 0xd66e: case 0xd68c: case 0xd698:
    case 0xd69c: case 0xd6c2: case 0xd6f8: case 0xd736: case 0xd746:
    case 0xd756: return quick_advance(0,2);
    case 0xd636: case 0xd64a: case 0xd65e: case 0xd68e: return add(3,d[2]);
    case 0xd638: case 0xd64c: case 0xd660: case 0xd670: case 0xd690: case 0xd6c8:
    case 0xd6fa: case 0xd738: case 0xd748: case 0xd758: return repeat(1);
    case 0xd668: return write_word(1,d[3]);
    case 0xd66a: return move(1,97,32);
    case 0xd66c: return store_byte(r.a[0],take(1));

    // Checksum and signature are independent tests. The signature
    // scan stops on the very first mismatch.
    case 0xd68a: case 0xd6c0: return move(2,load(r.a[0],1),8);
    case 0xd694: case 0xd69a: return move(1,load(r.a[0],1),8);
    case 0xd696: case 0xd6ea: return logical_shift(1,8);
    case 0xd69e: return compare(d[3],d[1],16);
    case 0xd6a0: case 0xd6c6: return branch(!(r.sr&Zero));
    case 0xd6a2: case 0xd6cc: return move(0,0,32);
    case 0xd6a6: case 0xd6d0: return move(0,~U{},32);
    case 0xd6b8: return point(1);
    case 0xd6be: return move(1,95,32);
    case 0xd6c4: return compare(d[2],take(1));

    // Repair reads the partner and writes the specified copy only.
    case 0xd6da: return move(1,d[0]);
    case 0xd6dc: return cursor(1,r.a[0]);
    case 0xd6e4: return change(1,4,false,16);
    case 0xd6e6: return filter(1);
    case 0xd6ec: return logical_shift(1,3);
    case 0xd6ee: return offset(1,d[1]);
    case 0xd6f4: return store_byte(r.a[0],load(r.a[1],1));
    case 0xd6f6: return quick_advance(1,2);

    // Initialize only slots for which neither signature was found.
    case 0xd700: return move(5,0,32);
    case 0xd702: return move(6,3,32);
    case 0xd708: case 0xd710: return branch(r.sr&Zero);
    case 0xd712: return call();
    case 0xd716: return change(5,1,false,16);
    case 0xd718: return repeat(6);
    case 0xd734: case 0xd744: case 0xd754: return append(1,load(r.a[0],1),1);
    case 0xd674: case 0xd6a4: case 0xd6a8: case 0xd6ce: case 0xd6d2: case 0xd6fe:
    case 0xd71c: case 0xd75c: return finish();
    default: throw std::logic_error("Unknown cartridge save continuation");
    }
}
} // namespace psii::timing
