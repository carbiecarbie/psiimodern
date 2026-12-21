// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/town.h"

namespace psii::timing {
Step Town::transactions() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,borrow=r.sr&Carry;
    switch(r.pc) {
    // Sales and cash chests compare the credit itself with the cap.
    // Paying first debits the account. A borrow puts the money back
    // in a second operation, with an interrupt possible between them.
    case 0xd006: case 0xd01c: case 0xd022: {
        const bool debit=r.pc==0xd01c;
        const auto dest=address();
        const auto amount=sum(load(dest,4),d[0],32,debit);
        return write_back(dest,amount,true);
    }
    case 0xd00a: {
        sum(d[0],immediate(),32,true,true);
        next(true);clocks(2);
        return {};
    }
    case 0xd010: case 0xd086: return branch(borrow);
    case 0xd012: case 0xd0ba: return notice();
    case 0xd020: return branch(!borrow);
    case 0xd026: case 0xd062: return move(0,~U{},32);
    case 0xd02a: return move(0,0,32);

    // Search all sixteen item places for each active member. A worn
    // item still qualifies. Keep the owner and place for later removal.
    case 0xd02e: case 0xd066: case 0xd0c2: return local_point(1);
    case 0xd032: return word_to(1);
    case 0xd036: return move(0,take(1,2));
    case 0xd038: return publish(d[0],2);
    case 0xd03c: return local_point(2);
    case 0xd040: return logical_shift(0,6);
    case 0xd042: return offset(2,d[0]);
    case 0xd044: return request();
    case 0xd04a: return move(0,15,32);
    case 0xd04c: return move(3,take(2),8);
    case 0xd04e: return keep(3);
    case 0xd052: return compare(d[2],d[3]);
    case 0xd054: case 0xd072: case 0xd08c: case 0xd094: return branch(zero);
    case 0xd056: case 0xd0b6: return increment(1);
    case 0xd05a: case 0xd074: return repeat(0);
    case 0xd05e: return repeat(1);

    // Four stores share this departure check. Member seven must be
    // present, alive and have room. The last store also tests level.
    // A successful first draw alone calls for the item draw.
    case 0xd06a: return word_to(0);
    case 0xd06e: case 0xd0c6: return check_next_member(1);
    case 0xd07a: return compare(d[2],literal(),16);
    case 0xd07e: case 0xd09e: case 0xd0ca: return branch(!zero);
    case 0xd080: return compare_local();
    case 0xd088: return pending();
    case 0xd08e: return compare_panel_key();
    case 0xd09a: case 0xd0a4: return filter(0);
    case 0xd0a8: return add(2,d[0]);
    case 0xd0aa: return copy_byte(lookup(2));
    case 0xd0b0: return move(1,7,32);

    // The item stays with the departing member. Close the gap in
    // the party order and set up the next field event.
    case 0xd0cc: case 0xd0d0: case 0xd0d4: return move_back(1);
    case 0xd0ce: case 0xd0d2: return quick_advance(1,4);
    case 0xd0d6: return quick_advance(1,2);
    case 0xd0d8: return write_word(1,literal());
    case 0xd0dc: return increment(-1);
    case 0xd0e0: return request();

    // Permission to do business and the price adjustment are distinct.
    // Two pieces of equipment pass the first check. Only one doubles
    // the amount, even when called just to display a quote.
    case 0xd108: case 0xd10e: case 0xd128: return pending();
    case 0xd10c: case 0xd112: case 0xd11c: case 0xd122: case 0xd12c: return branch(zero);
    case 0xd114: return byte_to(0);
    case 0xd118: case 0xd11e: return compare(d[0],literal());
    case 0xd124: return move(1,1,32);
    case 0xd12e: return compare_panel_key();
    case 0xd134: return branch(!zero);
    case 0xd136: return add(0,d[0],32);
    default: throw std::logic_error("Unknown transaction step");
    }
}
} // namespace psii::timing
