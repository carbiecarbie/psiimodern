// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/town.h"

namespace psii::timing {
Step Town::contents() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Ordinary speakers choose a dialogue by number. The first group
    // has two lists split by a story flag. The next checks the leader
    // and what the leader wears before choosing the reply.
    case 0xe4f8: case 0xe584: return pending();
    case 0xe4fc: case 0xe56a: case 0xe59e: case 0xe5e0: return branch(!zero);
    case 0xe4fe: return move(1,0,32);
    case 0xe500: return publish(d[1],2);
    case 0xe504: return byte_to(1);
    case 0xe508: case 0xe588: case 0xe598: return branch(zero);
    case 0xe50a: case 0xe510: case 0xe516: case 0xe51e: case 0xe526:
    case 0xe52e: return compare(d[1],literal(),8);
    case 0xe50e: case 0xe514: case 0xe5c2: case 0xe5d8: return branch(r.sr&Carry);
    case 0xe51a: case 0xe522: case 0xe52a: case 0xe532: return relative(zero);
    case 0xe53a: return local_point(1);
    case 0xe53e: case 0xe574: case 0xe5a8: case 0xe5f2: return move(0,literal());
    case 0xe542: return field_literal(1,1);
    case 0xe548: return offset(1,literal());
    case 0xe54c: return repeat(0);
    case 0xe554: case 0xe5b8: case 0xe5c4: case 0xe5e2: return request();
    case 0xe55a: case 0xe57e: case 0xe5b2: case 0xe5ca: case 0xe5d0: return increment(1);
    case 0xe560: case 0xe56c: case 0xe58e: case 0xe5a0: case 0xe5ea: return point(0);
    case 0xe566: return test(load(address(),1),8);
    case 0xe572: case 0xe5a6: case 0xe5f0: return offset(0,d[1]);
    case 0xe578: case 0xe5ac: case 0xe5f6: return move(0,load(r.a[0],1),8);
    case 0xe57a: case 0xe5ae: case 0xe5f8: return publish(d[0],2);
    case 0xe58a: return byte_to(0);
    case 0xe594: case 0xe59a: return compare(d[0],literal(),8);
    case 0xe5be: case 0xe5d4: return compare(d[1],literal(),16);
    case 0xe5da: return compare_panel_key();

    // One reply starts a wait. Only when the counter goes negative
    // does the party lose health. A borrow leaves zero in the record.
    case 0xe5fe: return test(d[2]);
    case 0xe600: case 0xe60c: case 0xe61c: case 0xe628: case 0xe638: case 0xe64e: return branch(!zero);
    case 0xe602: case 0xe60e: case 0xe61e: case 0xe62a: case 0xe63a: case 0xe640:
    case 0xe676: case 0xe688: case 0xe690: case 0xe69c: case 0xe6a2: case 0xe6a8: return request();
    case 0xe60a: case 0xe61a: case 0xe636: case 0xe64c: return change(2,1,true,16);
    case 0xe614: case 0xe630: case 0xe646: case 0xe67c: return increment(1);
    case 0xe624: return pending();
    case 0xe650: return increment(-1);
    case 0xe654: return branch(!(r.sr&Negative));
    case 0xe656: return local_point(0);
    case 0xe65a: return word_to(0);
    case 0xe65e: return local_point(1);
    case 0xe662: return move(1,take(0,2));
    case 0xe664: return logical_shift(1,6);
    case 0xe666: return offset(1,d[1]);
    case 0xe668: {
        W cost=literal();
        return write_back(r.a[1],sum(load(r.a[1],2),cost,16,true),false,true);
    }
    case 0xe66c: return branch(!(r.sr&Carry));
    case 0xe66e: return write_word(1,literal());
    case 0xe672: return repeat(0);
    case 0xe686: return branch(zero);
    case 0xe696: return record_byte();

    // A positive word is money, zero is empty, and a negative word
    // carries an item in its low byte. Check the saved mark first.
    case 0xe7c0: return pending();
    case 0xe7c4: return relative(!zero);
    case 0xe7c8: return move(1,0,32);
    case 0xe7ca: return byte_to(1);
    case 0xe7ce: case 0xe7e2: return branch(zero);
    case 0xe7d0: return local_point(0);
    case 0xe7d4: return offset(0,d[1]);
    case 0xe7d6: return point(1);
    case 0xe7dc: return add(1,d[1]);
    case 0xe7de: return offset(1,d[1]);
    case 0xe7e0: return test(load(r.a[0],1),8);
    case 0xe7e4: case 0xe806: return branch(r.sr&Negative);
    case 0xe7e6: case 0xe7f8: case 0xe820: return request();
    case 0xe7ec: case 0xe7fe: case 0xe826: return increment(1);
    case 0xe7f2: return test(load(r.a[1],2));
    case 0xe7f4: case 0xe808: return relative(zero);
    case 0xe804: return move(0,load(r.a[1],2));
    case 0xe80c: return move(0,std::int16_t(d[0]),32);
    case 0xe80e: return publish(d[0],4);
    case 0xe816: return record_byte();
    case 0xe81c: return store_byte(r.a[0],literal());

    // Money only needs a name for the message. An item needs a living
    // recipient with a free slot. A failed handout leaves the mark alone.
    case 0xe82a: case 0xe862: return local_point(2);
    case 0xe82e: case 0xe854: return local_point(1);
    case 0xe832: case 0xe858: case 0xe89e: return word_to(1);
    case 0xe836: case 0xe85c: return move(0,take(1,2));
    case 0xe838: case 0xe85e: return publish(d[0],2);
    case 0xe83c: case 0xe866: return logical_shift(0,6);
    case 0xe83e: return test(load(indexed(2,0),2));
    case 0xe842: return branch(!zero);
    case 0xe844: case 0xe884: return repeat(1);
    case 0xe84a: return publish(d[0],1);
    case 0xe84e: case 0xe870: case 0xe888: case 0xe896: case 0xe8b8: return request();
    case 0xe868: return offset(2,d[0]);
    case 0xe86a: return test(load(field(2),2));
    case 0xe86e: case 0xe87a: return branch(zero);
    case 0xe876: return move(0,15,32);
    case 0xe878: return test(take(2),8);
    case 0xe87c: case 0xe88e: case 0xe8ac: case 0xe8be: return increment(1);
    case 0xe880: return repeat(0);
    case 0xe892: return move(0,U(-1),32);
    case 0xe89c: return adjust(r.a[0],1,false,true);
    case 0xe8a6: return record_byte();
    case 0xe8b0: return move(0,0,32);
    case 0xe8b4: return store_byte(r.a[0],literal());

    // Special objects can move another actor before opening a room.
    // Wait for its coordinates, then leave through the regular panel.
    case 0xe97e: case 0xea3a: case 0xea7a: return pending();
    case 0xe982: return relative(!zero);
    case 0xe986: return move(0,0,32);
    case 0xe988: return byte_to(0);
    case 0xe98c: return relative(zero);
    case 0xe990: return move(1,d[0]);
    case 0xe9a8: case 0xe9ae: case 0xe9ca: case 0xe9d0: case 0xe9e0: case 0xe9e6:
    case 0xe9fe: case 0xea0e: case 0xea24: case 0xea2a: case 0xea40: case 0xea56:
    case 0xea6e: case 0xea80: case 0xea86: case 0xea8c: case 0xea92: case 0xea9e:
    case 0xeaa4: case 0xeab6: case 0xeac2: case 0xeac8: case 0xeace: return request();
    case 0xe9b4: case 0xe9d6: case 0xea04: case 0xea14: case 0xea30: case 0xea46:
    case 0xea5c: case 0xeaaa: case 0xeabc: case 0xead4: return increment(1);
    case 0xe9ba: return test(d[2]);
    case 0xe9bc: case 0xe9c2: case 0xe9c8: case 0xe9de: case 0xea0c: case 0xea1c:
    case 0xea22: case 0xea38: case 0xea3e: case 0xea4e: case 0xea54: case 0xea64:
    case 0xea6c: case 0xea78: case 0xea7e: case 0xea9c: return branch(!zero);
    case 0xe9c0: case 0xe9c6: case 0xe9dc: case 0xea0a: case 0xea1a: case 0xea20:
    case 0xea36: case 0xea4c: case 0xea52: case 0xea62: case 0xea76:
    case 0xea9a: return change(2,1,true,16);
    case 0xe9ec: return copy_local();
    case 0xe9f2: return word_to(0);
    case 0xe9f6: return change(0,literal(),true,16);
    case 0xe9fa: return publish(d[0],2);
    case 0xea66: return compare_local();
    case 0xeab0: return record_byte();
    default: throw std::logic_error("Unknown dialogue or contents step");
    }
}
} // namespace psii::timing
