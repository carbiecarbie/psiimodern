// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/battle.h"

namespace psii::timing {
Step Battle::lineup() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,negative=r.sr&Negative,carry=r.sr&Carry;
    switch(r.pc) {
    // Start a fight from an empty picture: clear the object pool at $E000 (4 KB) and the
    // 1 KB of enemy records at $C200.
    case 0x796: case 0x7a6: return local_point(6);
    case 0x79a: case 0x7aa: return move(7,0,32);
    case 0x79c: case 0x7ac: return move(6,literal());
    case 0x7a0: case 0x7b0: return append(6,d[7],4);
    case 0x7a2: case 0x7b2: return repeat(6);

    // Give each active member from $C608 a record at $E400 + 128 per member, at its slot's
    // position ($09BA), with looks from its row at $09CA and tiles unpacked through $5E8E.
    case 0x7b6: return local_point(1);
    case 0x7ba: return move(5,literal());
    case 0x7be: return move(6,load(address(),2));
    case 0x7c2: return local_point(4);
    case 0x7c6: return move(1,load(r.a[1],2));
    case 0x7c8: return logical_shift(1,7);
    case 0x7ca: return offset(4,d[1]);
    case 0x7cc: case 0x7ec: return point(2);
    case 0x7d2: case 0x808: return move(1,d[5]);
    case 0x7d4: case 0x80c: return filter(1);
    case 0x7d8: return shift(1,5,true);
    case 0x7da: case 0x7fa: return offset(2,d[1]);
    case 0x7dc: return write_word(4,literal());
    case 0x7e0: return write_field(take(2,2),4,true,2);
    case 0x7e4: return write_field(load(r.a[2],2),4,true,2);
    case 0x7e8: return write_field(d[5],4,false,2);
    case 0x7f2: return move(1,take(1,2));
    case 0x7f4: return write_field(d[1],4,false,2);
    case 0x7f8: return logical_shift(1,3);
    case 0x7fc: return move(1,load(r.a[2],1),8);
    case 0x7fe: return adjust(field(4),d[1]);
    case 0x802: return copy_long(take(2,4),4);
    case 0x806: return cursor(0,load(r.a[2],4));
    case 0x80a: return logical_shift(1,5);
    case 0x810: return add(1,literal());
    case 0x814: return send(d[1],2);
    case 0x81a: return send(literal(),2);
    case 0x826: return change(5,literal(),false,16);
    case 0x82a: return repeat(6);

    // Read formation $CB00 at $2372A: two kinds, counts minus one ($CB10, $CB14) and a set of
    // X positions at $0A0A. Group zero stages colors at $FBC2 and uses tiles from $4000.
    case 0x82e: return point(1);
    case 0x834: case 0x896: return move(0,load(address(),2));
    case 0x838: case 0x84a: case 0x85a: return change(0,1,true,16);
    case 0x83a: case 0x864: return product(0,literal());
    case 0x83e: return offset(1,d[0]);
    case 0x840: case 0x850: case 0x860: return move(0,0,32);
    case 0x842: case 0x848: case 0x852: case 0x858: case 0x862: return move(0,take(1),8);
    case 0x844: case 0x84c: case 0x854: case 0x85c: return publish(d[0],2);
    case 0x868: return point(3);
    case 0x86e: return offset(3,d[0]);
    case 0x870: return publish(literal(),2);
    case 0x876: return local_point(6);
    case 0x87a: return local_point(5);
    case 0x87e: return local_point(0);
    case 0x882: return move(5,literal());
    case 0x886: return move(6,load(address(),2));
    case 0x88a: return move(7,0,32);
    case 0x88c: return publish(d[7],2);
    case 0x890: return point(4);

    // A second group (count not negative) uses colors at $FBE2 and tiles from $6100. Its number
    // is the first group's size, and any nonzero remembered target at $CC14 is set to it.
    case 0x89c: return local_point(0);
    case 0x8a0: return move(5,literal());
    case 0x8a4: return move(6,load(address(),2));
    case 0x8a8: return relative(negative);
    case 0x8ac: return move(7,load(address(),2));
    case 0x8b0: return change(7,1,false,16);
    case 0x8b2: return publish(d[7],2);
    case 0x8b6: return local_point(1);
    case 0x8ba: return move(0,7,32);
    case 0x8bc: return test(load(r.a[1],2));
    case 0x8be: return branch(zero);
    case 0x8c0: return write_word(1,d[7]);
    case 0x8c2: return offset(1,literal());
    case 0x8c6: return repeat(0);
    case 0x8ca: return point(4);
    case 0x8d0: return move(0,load(address(),2));

    // Load one kind from its 64-byte record at $2409A: fifteen colors, then the packed tiles
    // through $5F04 with D7 and A0-A6 saved around the call.
    case 0x8d4: return point(1);
    case 0x8da: return change(0,1,true,16);
    case 0x8dc: return logical_shift(0,6);
    case 0x8de: return offset(1,d[0]);
    case 0x8e0: return move(0,14,32);
    case 0x8e2: return append(0,take(1,2),2);
    case 0x8e4: return repeat(0);
    case 0x8e8: return cursor(0,take(1,4));
    case 0x8ea: return lineup_registers(false);
    case 0x8f2: return lineup_registers(true);

    // Give every enemy of the group the same experience, money, attack, defense, class,
    // agility, life (current and maximum) and the three technique bytes.
    case 0x8f6: return cursor(2,r.a[1]);
    case 0x8f8: return move(0,d[6]);
    case 0x8fa: return cursor(1,r.a[2]);
    case 0x8fc: case 0x900: case 0x904: case 0x908: return write_field(take(1,2),6,true,2);
    case 0x90c: case 0x922: case 0x926: case 0x92a: return write_field(take(1,1),6,true,1);
    case 0x910: return move(1,0,32);
    case 0x912: return move(1,take(1),8);
    case 0x914: case 0x91a: case 0x91e: return write_field(d[1],6,false,2);
    case 0x918: return move(1,take(1,2));
    case 0x92e: return offset(6,literal());
    case 0x932: return repeat(0);

    // Keep the lower escape chance of $CB18 and the kind's next byte. Each
    // enemy object gets type, offsets, picture, the next X, Y 248 and the group's tiles.
    case 0x936: return move(0,0,32);
    case 0x938: return move(0,take(1),8);
    case 0x93a: return compare(d[0],load(address(),2),16);
    case 0x93e: return branch(!carry);
    case 0x940: return publish(d[0],2);
    case 0x944: return cursor(2,r.a[1]);
    case 0x946: return move(0,d[6]);
    case 0x948: return cursor(1,r.a[2]);
    case 0x94a: return write_field(d[7],5,false,2);
    case 0x94e: case 0x954: case 0x95c: case 0x966: case 0x972: case 0x97c: case 0x988: case 0x99a:
        return move(1,0,32);
    case 0x950: case 0x956: case 0x95e: case 0x968: case 0x974: case 0x97e: case 0x98a: case 0x990:
    case 0x99c: return move(1,take(1),8);
    case 0x952: return write_word(5,d[1]);
    case 0x958: case 0x962: case 0x96e: case 0x978: case 0x984: case 0x98c: case 0x992: case 0x99e:
        return write_field(d[1],5,false,2);
    case 0x960: case 0x96a: case 0x976: case 0x980: return logical_shift(1,1);
    case 0x96c: case 0x982: return negate(1);
    case 0x996: return copy_long(take(1,4),5);
    case 0x9a2: return write_field(take(3,2),5,true,2);
    case 0x9a6: return field_literal(2,5);
    case 0x9ac: return write_field(d[5],5,false,2);
    case 0x9b0: return offset(5,literal());
    case 0x9b4: return repeat(0);
    default: throw std::logic_error("Unknown lineup continuation");
    }
}

Step Battle::cursors() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,negative=r.sr&Negative,carry=r.sr&Carry;
    switch(r.pc) {
    // Object type 4, the blinking cursor of a vertical list. Its phase selects setup or update.
    case 0x180a: return move(0,load(field(0),2));
    case 0x180e: return behavior_index();

    // Setup: keep the list's top Y, put the cursor on the chosen row, 16 pixels per row, and
    // give it the cursor picture.
    case 0x181e: return copy_object();
    case 0x1824: return move(1,0,32);
    case 0x1826: return move(1,load(field(0),1),8);
    case 0x182a: return logical_shift(1,4,false,8);
    case 0x182c: return add(1,load(field(0),2));
    case 0x1830: return write_field(d[1],0,false,2);
    case 0x1834: return field_literal(1);
    case 0x183a: case 0x1848: return field_literal(2);
    case 0x1840: return field_literal(4);

    // While a window opens ($DE10), no panel is active ($DE54) or phase $DE58 is 4 or more,
    // keep it steadily shown. Otherwise blink every 8 updates and move it through $1576.
    case 0x184e: return test(load(address(),2));
    case 0x1852: return branch(!zero);
    case 0x1854: return move(0,load(address(),2));
    case 0x1858: return branch(zero);
    case 0x185a: return compare_local();
    case 0x1860: return branch(carry);
    case 0x1862: return field_literal(1);
    case 0x186a: return adjust_word(field(0));
    case 0x186e: return branch(!negative);
    case 0x1870: return field_literal(2);
    case 0x1876: return object_flag(Bit::Toggle);
    case 0x187c: return move(2,16,32);

    // Object type 5, a cursor that moves sideways along a row of choices.
    case 0x1882: return move(0,load(field(0),2));
    case 0x1886: return behavior_index();

    // Setup: place it at the current column, give it the cursor picture, then fall into the
    // update.
    case 0x1898: return field_literal(1);
    case 0x189e: case 0x18ac: case 0x18b2: return field_literal(2);
    case 0x18a4: return field_literal(4);

    // Hide it unless its record is the one for window $DE04 plus one. Then blink every 8
    // updates, read left and right, and move it.
    case 0x18b8: return move(0,load(address(),2));
    case 0x18bc: return change(0,1,false,16);
    case 0x18be: return logical_shift(0,6);
    case 0x18c0: return change(0,literal(),false,16);
    case 0x18c4: return compare_address(0,d[0]);
    case 0x18c6: return branch(zero);
    case 0x18c8: return field_literal(1);
    case 0x18d0: return adjust_word(field(0));
    case 0x18d4: return branch(!negative);
    case 0x18d6: return field_literal(2);
    case 0x18dc: return object_flag(Bit::Toggle);

    // The X position comes from the words at $195C, one per column. A party of one or two
    // ($C600 below 2) starts one entry later.
    case 0x18e4: return move(1,0,32);
    case 0x18e6: return move(1,load(field(0),1),8);
    case 0x18ea: return point(1);
    case 0x18f0: return compare_local();
    case 0x18f6: return branch(!carry);
    case 0x18f8: return quick_advance(1,2);
    case 0x18fa: return add(1,d[1]);
    case 0x18fc: return offset(1,d[1]);
    case 0x18fe: return move(0,load(r.a[1],2));
    case 0x1900: return write_field(d[0],0,false,2);

    // A new left or right press moves one column and wraps at either end. Holding repeats the
    // move every 32 updates. Publish the column and its limit in $DE50.
    case 0x1906: case 0x192a: return move(1,0,32);
    case 0x1908: case 0x1918: return move(1,load(field(0),1),8);
    case 0x190c: case 0x1940: return move(0,load(address(),1),8);
    case 0x1910: case 0x1944: return logical_shift(0,3,true,8);
    case 0x1912: case 0x1920: case 0x1946: case 0x1952: return branch(!carry);
    case 0x1914: return change(1,1,true);
    case 0x1916: return branch(!negative);
    case 0x191e: case 0x1950: return logical_shift(0,1,true,8);
    case 0x1922: return change(1,1);
    case 0x1924: return compare(d[1],load(field(0),1));
    case 0x1928: return branch(carry || zero);
    case 0x192c: return write_field(d[1],0);
    case 0x1930: return field_literal(2);
    case 0x1936: return move(0,load(field(0),2));
    case 0x193a: return publish(d[0],2);
    case 0x1948: case 0x1954: return adjust_word(field(0));
    case 0x194c: case 0x1958: return branch(negative);

    // Object type 6, a sideways cursor for the newest panel.
    case 0x1964: return move(0,load(field(0),2));
    case 0x1968: return behavior_index();

    // Setup: keep the panel's left X, put the cursor 16 pixels per column from it and give it
    // the cursor picture.
    case 0x1978: return copy_object();
    case 0x197e: return move(1,0,32);
    case 0x1980: return move(1,load(field(0),1),8);
    case 0x1984: return logical_shift(1,4,false,8);
    case 0x1986: return add(1,load(field(0),2));
    case 0x198a: return write_field(d[1],0,false,2);
    case 0x198e: return field_literal(1);
    case 0x1994: case 0x19a2: case 0x19a8: return field_literal(2);
    case 0x199a: return field_literal(4);

    // Hide it while a window opens, with no active panel, or unless its record is the one for
    // window $DE04 minus one. Otherwise blink, move it and place it 24 pixels per column.
    case 0x19ae: return test(load(address(),2));
    case 0x19b2: return branch(!zero);
    case 0x19b4: case 0x19ba: return move(0,load(address(),2));
    case 0x19b8: case 0x19c8: return branch(zero);
    case 0x19be: return change(0,1,true,16);
    case 0x19c0: return logical_shift(0,6);
    case 0x19c2: return change(0,literal(),false,16);
    case 0x19c6: return compare_address(0,d[0]);
    case 0x19ca: return field_literal(1);
    case 0x19d2: return adjust_word(field(0));
    case 0x19d6: return branch(!negative);
    case 0x19d8: return field_literal(2);
    case 0x19de: return object_flag(Bit::Toggle);
    case 0x19e8: return move(1,0,32);
    case 0x19ea: return move(1,load(field(0),1),8);
    case 0x19ee: return product(1,literal());
    case 0x19f2: return add(1,load(field(0),2));
    case 0x19f6: return write_field(d[1],0,false,2);
    default: throw std::logic_error("Unknown cursors continuation");
    }
}

Step Battle::scenery() {
    const bool zero=r.sr&Zero,negative=r.sr&Negative;
    switch(r.pc) {
    // Object type 7, a short animation that the picture cue at $CE44 stores at $E800.
    case 0x19fc: return move(0,load(field(0),2));
    case 0x1a00: return behavior_index();

    // Setup: fixed position, tiles at $6000 with picture data at $1863A, shown at once.
    case 0x1a10: case 0x1a16: case 0x1a22: case 0x1a30: case 0x1a36: return field_literal(2);
    case 0x1a1c: return field_literal(1);
    case 0x1a28: return field_literal(4);

    // Advance one frame every four updates. Remove the object when the frame reaches six.
    case 0x1a3c: return adjust_word(field(0));
    case 0x1a40: return branch(!negative);
    case 0x1a42: return field_literal(2);
    case 0x1a48: return adjust_word(field(0),false);
    case 0x1a4c: return compare_field();
    case 0x1a52: return branch(!zero);
    case 0x1a54: return field_literal(1);

    // Object type 8, a short animation that the ending's color effect stores at $E000 ($6AF4).
    case 0x1a5c: return move(0,load(field(0),2));
    case 0x1a60: return behavior_index();

    // Setup: fixed position, tiles at $4480 with picture data at $B7E32, hidden for 29 updates.
    case 0x1a70: case 0x1a76: case 0x1a82: case 0x1a90: case 0x1a96: case 0x1a9c:
        return field_literal(2);
    case 0x1a7c: return field_literal(1);
    case 0x1a88: return field_literal(4);

    // Then show it and advance one frame every two updates. Remove it when the frame reaches
    // five.
    case 0x1aa2: return adjust_word(field(0));
    case 0x1aa6: return branch(!negative);
    case 0x1aa8: return field_literal(2);
    case 0x1aae: case 0x1ac0: return field_literal(1);
    case 0x1ab4: return adjust_word(field(0),false);
    case 0x1ab8: return compare_field();
    case 0x1abe: return branch(!zero);
    default: throw std::logic_error("Unknown scenery continuation");
    }
}

Step Battle::living() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Find the first member in the active order with life left and leave the number in
    // $DE60. When everyone has fallen, the last member examined stays there.
    case 0xddb0: return local_point(2);
    case 0xddb4: return local_point(0);
    case 0xddb8: return move(0,load(address(),2));
    case 0xddbc: return move(1,take(0,2));
    case 0xddbe: return publish(d[1],2);
    case 0xddc2: return logical_shift(1,6);
    case 0xddc4: return test(load(indexed(2,1),2));
    case 0xddc8: return branch(!zero);
    case 0xddca: return repeat(0);
    default: throw std::logic_error("Unknown living continuation");
    }
}
} // namespace psii::timing
