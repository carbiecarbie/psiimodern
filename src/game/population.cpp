// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/exploration.h"

namespace psii::timing {
Step Exploration::populate() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // The area selects a list of six-byte records. A zero header or
    // exhaustion of the 32 available slots ends the list.
    case 0xa6e: return point(2);
    case 0xa74: case 0xabe: return move(0,load(address(),2));
    case 0xa78: return logical_shift(0,1);
    case 0xa7a: return offset(2,load(indexed(2),2));
    case 0xa7e: return local_point(3);
    case 0xa82: return move(0,literal());
    case 0xa86: return move(1,literal());
    case 0xa8a: return test(load(r.a[2],2));
    case 0xa8c: return branch(zero);
    // The type occupies six bits, the local identifier the other ten.
    case 0xa8e: return move(2,load(r.a[2],1),8);
    case 0xa90: return logical_shift(2,2,true,8);
    case 0xa92: case 0xaa0: return filter(2);
    case 0xa96: return change(2,literal(),false,16);
    case 0xa9a: case 0xaa4: return write_field(d[2],3,false,2);
    case 0xa9e: return move(2,take(2,2));
    case 0xaa8: case 0xaac: return write_field(take(2,2),3,true,2);
    case 0xab0: return offset(3,d[0]);
    case 0xab2: return repeat(1);

    // On the world map a parked vehicle may occupy the first slot.
    case 0xab6: return local_point(1);
    case 0xaba: return local_point(2);
    case 0xac2: case 0xace: return branch(!zero);
    case 0xac4: case 0xaca: return test(load(address(),1),8);
    case 0xac8: return branch(zero);
    case 0xad0: case 0xae2: case 0xae8: return publish(literal(),2);
    case 0xad6: case 0xadc: return copy_local();
    case 0xaee: return compare(d[0],literal(),16);
    case 0xaf2: return branch(!(r.sr&(Carry|Zero)));
    case 0xaf4: return indexed_byte(2,0,d[0]);

    // Each matching town supplies its own parking coordinates. The
    // progression counter advances only when the preceding value matches.
    case 0xaf8: return move(1,U(-1),32);
    case 0xafa: case 0xb08: case 0xb1e: case 0xb34: case 0xb4a: case 0xb60:
        return compare(d[0],literal(),16);
    case 0xafe: case 0xb0c: case 0xb1a: case 0xb22: case 0xb30: case 0xb38:
    case 0xb46: case 0xb4e: case 0xb5c: case 0xb64: case 0xb72: case 0xb7c: return branch(!zero);
    case 0xb00: case 0xb0e: case 0xb24: case 0xb3a: case 0xb50: case 0xb66: return move(1,literal());
    case 0xb04: case 0xb12: case 0xb28: case 0xb3e: case 0xb54: case 0xb6a: return move(2,literal());
    case 0xb16: case 0xb2c: case 0xb42: case 0xb58: case 0xb6e: return compare_at(r.a[1]);
    case 0xb1c: case 0xb32: case 0xb48: case 0xb5e: case 0xb74: return adjust_word(r.a[1],false);
    case 0xb76: return compare_panel_key();
    case 0xb7e: return test(d[1]);
    case 0xb80: return branch(r.sr&Negative);
    case 0xb82: return publish(d[1],2);
    case 0xb86: return publish(d[2],2);

    // A special arrival tests the party's inventory, prepares scripted
    // movement and ends by requesting sound on the caller's own return.
    case 0xb8a: case 0xbcc: case 0xc0e: return compare(d[0],literal(),16);
    case 0xb8e: case 0xb98: case 0xbd0: case 0xbd6: case 0xbf4: case 0xc12:
    case 0xc18: return branch(!zero);
    case 0xb90: return move(2,124,32);
    case 0xb92: case 0xb9a: return call_absolute();
    case 0xba0: case 0xba6: case 0xbac: case 0xbb2: case 0xbb8: case 0xbbe:
        return publish(literal(),2);
    case 0xbc4: return move(0,literal(),8);
    case 0xbc8: return relative(true,Exit::Tail);

    // These optional obstacles reuse the first free record. The second
    // write can replace the first before any object has been drawn.
    case 0xbd2: case 0xbf0: case 0xc14: return test(load(address(),1),8);
    case 0xbd8: case 0xbde: case 0xbe4: case 0xbea: case 0xbf6: case 0xbfc:
    case 0xc02: case 0xc08: case 0xc1a: case 0xc20: case 0xc26: case 0xc2c:
        return field_literal(2,3);
    case 0xc32: return finish();
    default: throw std::logic_error("Unknown map population step");
    }
}

Step Exploration::party_graphics() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // The ordinary path visits four positions and hides the party
    // on board. The second entry refreshes seven positions directly.
    case 0x11808: case 0x1183a: return local_point(4);
    case 0x1180c: case 0x1183e: return local_point(2);
    case 0x11810: case 0x11842: return local_point(0);
    case 0x11814: case 0x11846: return move(3,load(address(),2));
    case 0x11818: case 0x1184a: return change(3,1,false,16);
    case 0x1181a: case 0x11820: return test(load(address(),2));
    case 0x1181e: return branch(!zero);
    case 0x11824: return branch(zero);
    case 0x11826: return move(3,0,32);
    case 0x11828: case 0x1184c: return move(1,literal());
    case 0x1182c: case 0x11830: case 0x11834: case 0x11850: case 0x11854:
    case 0x11858: case 0x1185c: case 0x11860: case 0x11864: return local_call();
    case 0x1182e: case 0x11832: case 0x11836: case 0x11852: case 0x11856:
    case 0x1185a: case 0x1185e: case 0x11862: case 0x11866: return offset(0,d[1]);
    case 0x11838: return branch(true);

    // Skip fallen members without advancing the visible position.
    case 0x11868: return change(3,1,true,16);
    case 0x1186a: return branch(!(r.sr&Negative));
    case 0x1186c: case 0x11874: return field_literal(1);
    case 0x11872: case 0x118c6: return finish();
    case 0x1187a: return local_point(1);
    case 0x1187e: return move(0,take(2,2));
    case 0x11880: return move(2,d[0]);
    case 0x11882: return logical_shift(2,6);
    case 0x11884: return offset(1,d[2]);
    case 0x11886: return test(load(r.a[1],2));
    case 0x11888: case 0x1188c: return branch(zero);
    case 0x1188a: return test(load(r.a[0],2));

    // The current pose selects eight rows of eight long transfers.
    case 0x1188e: return point(1);
    case 0x11894: return logical_shift(0,2);
    case 0x11896: case 0x118ae: return offset(1,d[0]);
    case 0x11898: return write_field(load(r.a[1],1),0,true);
    case 0x1189c: return cursor(1,load(r.a[1],4));
    case 0x1189e: return point(3);
    case 0x118a4: return offset(3,load(field(0),2));
    case 0x118a8: return move(0,load(r.a[3],1),8);
    case 0x118aa: return move(0,std::int8_t(d[0]));
    case 0x118ac: return logical_shift(0,5);
    case 0x118b0: return move(0,7,32);
    case 0x118b2: case 0x118b4: case 0x118b6: case 0x118b8:
    case 0x118ba: case 0x118bc: case 0x118be: case 0x118c0: return copy_pair(1,4);
    case 0x118c2: return repeat(0);
    default: throw std::logic_error("Unknown party pattern step");
    }
}
} // namespace psii::timing
