// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/battle.h"

namespace psii::timing {
Step Battle::levels() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,carry=r.sr&Carry;
    switch(r.pc) {
    // Level check, one of the eight records per call. Remove equipment bonuses and compare
    // the experience with the next row of the member's table at $1619E. Level 50 is final.
    case 0xf328: case 0xf372: return move(3,load(address(),2));
    case 0xf330: return local_point(3);
    case 0xf334: return point(2);
    case 0xf33a: return move(1,load(address(),2));
    case 0xf33e: return publish(d[1],2);
    case 0xf342: return move(3,d[1]);
    case 0xf344: return logical_shift(1,2);
    case 0xf346: return offset(2,d[1]);
    case 0xf348: return cursor(2,load(r.a[2],4));
    case 0xf34a: return move(1,d[3]);
    case 0xf34c: return local_point(1);
    case 0xf350: return logical_shift(1,6);
    case 0xf352: return offset(1,d[1]);
    case 0xf354: return move(0,load(field(1),2));
    case 0xf358: return compare(d[0],literal(),16);
    case 0xf35c: return branch(zero);
    case 0xf35e: return product(0,literal());
    case 0xf362: return offset(2,d[0]);
    case 0xf364: return move(0,load(r.a[2],4),32);
    case 0xf366: return keep(0,32);
    case 0xf36c: return compare_long(0,load(field(1),4));
    case 0xf370: return branch(carry || zero);
    case 0xf37a: case 0xf386: return increment(1);
    case 0xf37e: return compare_local();
    case 0xf384: return branch(!zero);

    // A level gained: new level, nine scaled gains and new techniques, with their messages.
    // The same member is checked again on the next call, so several levels can follow.
    case 0xf38c: return publish(literal(),1);
    case 0xf392: case 0xf3a8: case 0xf3b8: case 0xf40a: return append(3,literal(),2);
    case 0xf396: return move(2,0,32);
    case 0xf398: return move(2,load(r.a[2],1),8);
    case 0xf39a: return write_field(d[2],1,false,2);
    case 0xf39e: return quick_advance(2,4);
    case 0xf3a0: case 0xf3b0: case 0xf3c0: case 0xf3ca: case 0xf3d4: case 0xf3de: case 0xf3e8:
    case 0xf3f2: case 0xf3fc: return move(2,take(2),8);
    case 0xf3a6: case 0xf3b6: case 0xf408: return branch(zero);
    case 0xf3ac: case 0xf3bc: case 0xf3c6: case 0xf3d0: case 0xf3da: case 0xf3e4: case 0xf3ee:
    case 0xf3f8: case 0xf402: return add_to_word(field(1),d[2]);
    case 0xf406: return move(0,take(2),8);
    case 0xf40e: return move(1,d[0],8);
    case 0xf410: return logical_shift(0,4,true,8);
    case 0xf412: return adjust(field(1),d[0]);
    case 0xf416: return keep(1);
    case 0xf41a: return adjust(field(1),d[1]);
    case 0xf41e: return move(3,load(address(),2));

    // After the eighth record, set mode 12 to return to the map.
    case 0xf428: return publish(literal(),1);

    // Scale one gain: the table byte times a draw from 128 to 383, divided by 256.
    case 0xf430: return move(2,std::int8_t(d[2]));
    case 0xf438: return filter(0);
    case 0xf43c: return change(0,literal(),false,16);
    case 0xf440: return product(2,d[0]);
    case 0xf442: return shift(2,8,true);

    // Escape: the step in $DE58 selects the attempt, success, the failure message or the
    // enemies' free round.
    case 0xf446: return logical_shift(1,2);
    case 0xf448: return filter(1);

    // Show the escape message with a living member's name ($DDB0). A draw from 0 to 255 at
    // most the formation's rate ($CB18) succeeds.
    case 0xf460: case 0xf466: return publish(literal(),2);
    case 0xf476: return filter(0);
    case 0xf47a: return compare(d[0],load(address(),2),16);
    case 0xf47e: return branch(carry || zero);
    case 0xf480: case 0xf484: return increment(1);

    // A successful escape returns to the map (mode 12) and restores the records, without
    // any reward.
    case 0xf48a: return publish(literal(),1);

    // A failed escape shows its own message.
    case 0xf494: case 0xf49a: return publish(literal(),2);
    case 0xf4a0: return increment(1);

    // After a failed escape the enemies get a free round: the party is skipped, fighting
    // starts and the menus come back after that round.
    case 0xf4a6: return move(0,1,32);
    case 0xf4a8: case 0xf4b0: case 0xf4b4: case 0xf4b8: return publish(d[0],2);
    case 0xf4ac: return publish(d[0],1);

    // Before a battle, check the stored command of each of the eight members.
    case 0xf4e8: return move(3,0,32);
    case 0xf4ea: return move(4,7,32);
    case 0xf4ec: return move(1,d[3]);
    case 0xf4f0: return change(3,1,false,16);
    case 0xf4f2: return repeat(4);

    // A technique becomes an attack. An item stays only while still in the bag and its flag
    // bit 6 at $12D74 is clear. Otherwise attack. An unarmed member defends.
    case 0xf4f8: return move(0,load(r.a[1],1),8);
    case 0xf4fa: return local_point(1);
    case 0xf4fe: return logical_shift(1,4);
    case 0xf500: return offset(1,d[1]);
    case 0xf502: return move(0,load(r.a[1],2));
    case 0xf504: case 0xf50c: return compare(d[0],literal(),16);
    case 0xf508: case 0xf510: case 0xf54c: return branch(!zero);
    case 0xf50a: case 0xf51c: case 0xf534: case 0xf546: return move(0,0,32);
    case 0xf512: return local_point(2);
    case 0xf516: return move(0,d[1]);
    case 0xf518: return logical_shift(0,2);
    case 0xf51a: return offset(2,d[0]);
    case 0xf51e: return move(0,take(2),8);
    case 0xf520: return change(0,1,true,16);
    case 0xf522: return branch(carry);
    case 0xf524: return move(2,take(2),8);
    case 0xf526: return filter(2);
    case 0xf52a: return compare(d[2],load(field(1),2),16);
    case 0xf52e: return branch(zero);
    case 0xf530: return repeat(0);
    case 0xf538: return move(2,load(field(1),2));
    case 0xf53c: return logical_shift(2,4);
    case 0xf53e: return point(2);
    case 0xf544: return offset(2,d[2]);
    case 0xf548: return flag(r.a[2],literal());

    // Clear all battle state from $CC00 to $CCFF and give each member a starting command.
    case 0xf550: return local_point(6);
    case 0xf554: return move(7,0,32);
    case 0xf556: return move(6,literal());
    case 0xf55a: return append(6,d[7],4);
    case 0xf55c: return repeat(6);
    case 0xf560: return move(3,0,32);
    case 0xf562: return move(4,7,32);
    case 0xf564: return move(1,d[3]);
    case 0xf568: return change(3,1,false,16);
    case 0xf56a: return repeat(4);

    // The starting command comes from the byte table at $F5A4. An unarmed member defends.
    // Clear the rest of the record.
    case 0xf570: return point(1);
    case 0xf576: case 0xf582: return offset(1,d[1]);
    case 0xf578: case 0xf598: return move(0,0,32);
    case 0xf57a: return move(0,load(r.a[1],1),8);
    case 0xf57c: return local_point(1);
    case 0xf580: return logical_shift(1,4);
    case 0xf584: return local_point(2);
    case 0xf588: return logical_shift(1,2);
    case 0xf58a: return offset(2,d[1]);
    case 0xf58c: case 0xf590: return test(take(2),8);
    case 0xf58e: case 0xf592: return branch(!zero);
    case 0xf594: return move(0,3,32);
    case 0xf596: case 0xf59a: return append(1,d[0],2);
    case 0xf59c: case 0xf59e: return append(1,d[0],4);
    case 0xf5a0: return port_address(d[0],1);
    default: throw std::logic_error("Unknown levels continuation");
    }
}

Step Battle::cleanup() {
    switch(r.pc) {
    // After any battle, keep only bits 15 and 8 of each member's status word and restore
    // offsets 20 to 31 from the copy at $C900, undoing changes made during the fight.
    case 0xf4be: return local_point(0);
    case 0xf4c2: return local_point(1);
    case 0xf4c6: return move(0,7,32);
    case 0xf4c8: return mask_at(1,false,2,false);
    case 0xf4cc: case 0xf4da: return offset(0,literal());
    case 0xf4d0: case 0xf4de: return offset(1,literal());
    case 0xf4d4: case 0xf4d6: case 0xf4d8: return copy_pair(0,1);
    case 0xf4e2: return repeat(0);
    default: throw std::logic_error("Unknown cleanup continuation");
    }
}
} // namespace psii::timing
