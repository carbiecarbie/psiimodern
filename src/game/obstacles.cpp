// SPDX-License-Identifier: GPL-3.0-or-later
// Doors, obstacles, chests and water.
#include "game/exploration.h"

namespace psii::timing {
Step Exploration::obstacles() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    if(r.pc>=0x585c && r.pc<0x587c) return walk_frame(0x585c);
    if(r.pc>=0x588a && r.pc<0x58aa) return walk_frame(0x588a);
    switch(r.pc) {
    // Stationary barriers can have different contact boxes even
    // where the visible pattern is shared.
    case 0x55a2: case 0x55de: case 0x565a: case 0x56c2: case 0x575e:
        return test(load(field(0),1),8);
    case 0x55a6: case 0x55e2: case 0x56b6: case 0x56c6: case 0x5746: case 0x5762:
        return branch(!zero);
    case 0x55a8: case 0x55e4: case 0x561c: case 0x567c:
    case 0x56c8: case 0x5764: case 0x580a: return move(0,load(field(0),2));
    case 0x55ac: case 0x55e8: case 0x5620: case 0x5680:
    case 0x56cc: case 0x5768: case 0x580e: return behavior_index();
    case 0x55ae: case 0x55ea: case 0x5622: case 0x5682:
    case 0x56ce: case 0x576a: case 0x5810: return dispatch_offset(d[0],true);
    case 0x55b4: case 0x55b8: case 0x55f0: case 0x55f4: case 0x5628: case 0x562c:
    case 0x5688: case 0x568c: case 0x56d4: case 0x56d8: case 0x56dc: case 0x56e0:
    case 0x5770: case 0x5774: case 0x5778: case 0x577c: case 0x5816: case 0x581a:
    case 0x581e: return relative();
    case 0x55bc: case 0x55f8: case 0x5630: case 0x5690: case 0x56e4:
    case 0x5780: case 0x5822: case 0x584e: return field_literal(1);
    case 0x55c2: case 0x55fe: case 0x5636: case 0x5696: case 0x56b8:
    case 0x56ea: case 0x5786: case 0x582e: return field_literal(4);
    case 0x55ca: case 0x55d0: case 0x55d6: case 0x5606: case 0x560c: case 0x5612:
    case 0x563e: case 0x5644: case 0x564a: case 0x5650: case 0x5674: case 0x569e:
    case 0x56a4: case 0x56aa: return field_literal(2);

    // The flag bank comes from the record. For these two chest
    // appearances a high bit alone leaves the closed picture unchanged.
    case 0x5656: case 0x5660: case 0x570a: case 0x57a0: return local_point(2);
    case 0x565e: case 0x5672: case 0x5718: case 0x57ae: case 0x57d4:
    case 0x584c: case 0x5880: return branch(zero);
    case 0x5664: case 0x570e: case 0x57a4: return move(0,0,32);
    case 0x5666: case 0x5710: case 0x57a6: return move(0,load(field(0),1),8);
    case 0x566a: return move(0,load(indexed(2),1),8);
    case 0x566e: return keep(0);
    case 0x56b0: return compare_local();
    case 0x56c0: return branch(true);

    // Doors can open in two timed stages or release another object.
    // A full set of sixteen slots keeps the request alive for a retry.
    case 0x56f2: case 0x56f8: case 0x56fe: case 0x5704: case 0x571a: case 0x5720:
    case 0x5728: case 0x5736: case 0x5748: case 0x5750: case 0x5756: case 0x578e:
    case 0x5794: case 0x579a: case 0x57b0: case 0x57b6: case 0x57be: case 0x57ee:
    case 0x57f4: case 0x57fc: case 0x5802: return field_literal(2);
    case 0x5714: case 0x57aa: return test(load(indexed(2),1),8);
    case 0x5730: return adjust_word(field(0));
    case 0x5734: return branch(!(r.sr&Negative));
    case 0x573c: return adjust_word(field(0),false);
    case 0x5740: return compare_field();
    case 0x57c6: return local_point(1);
    case 0x57ca: return move(0,literal());
    case 0x57ce: return move(1,literal());
    case 0x57d2: return test(load(r.a[1],2));
    case 0x57d6: return offset(1,d[0]);
    case 0x57d8: return repeat(1);
    case 0x57de: return write_word(1,literal());
    case 0x57e2: case 0x57e8: return write_field(load(field(0),2),1,true,2);

    // The two water animation cycles are selected by world flags.
    case 0x5828: case 0x5836: case 0x583c: case 0x5842: case 0x5854:
    case 0x5882: return field_literal(2);
    case 0x5848: case 0x587c: return test(load(address(),1),8);
    case 0x55b2: case 0x55dc: case 0x55ee: case 0x5618: case 0x561a: case 0x5626:
    case 0x567a: case 0x5686: case 0x56d2: case 0x5726: case 0x572e: case 0x574e:
    case 0x575c: case 0x576e: case 0x57bc: case 0x57c4: case 0x57dc: case 0x57fa:
    case 0x5808: case 0x5814: case 0x585a: case 0x5888: case 0x58aa: return finish();
    default: throw std::logic_error("Unknown map obstacle step");
    }
}
}
