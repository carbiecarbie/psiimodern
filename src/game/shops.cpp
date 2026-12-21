// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/town.h"

namespace psii::timing {
Step Town::equipment_shop() {
    // Both equipment stores use the same sequence, including the
    // question for a customer who cannot wear the selection. Only
    // normalize the labels. All requests still use the real PC.
    const auto& d=r.d;
    const bool second=r.pc>=0xbbea,zero=r.sr&Zero;
    switch(second?r.pc-0x196:r.pc) {
    case 0xba54: case 0xbbb4: return pending();
    case 0xba58: case 0xba6c: return relative(!zero);
    case 0xba66: return compare_local();
    case 0xba70: case 0xbab6: case 0xbac2: case 0xbace: case 0xbada:
    case 0xbae6: case 0xbb04: case 0xbb28: return request();
    case 0xba76: case 0xbac8: case 0xbad4: case 0xbae0: case 0xbaec:
    case 0xbb0a: case 0xbb2e: return increment(1);
    case 0xba7a: return move(2,second?8:0,32);
    case 0xbaa8: return notice();
    case 0xbab4: case 0xbb46: case 0xbb84: case 0xbbca: return branch(zero);
    case 0xbabc: return increment(2);

    // Capacity comes before the wearer's permission bit. A confirmed
    // exception returns straight to the price without another fit test.
    case 0xbaf2: case 0xbb5a: return word_to(1);
    case 0xbaf6: return local_point(0);
    case 0xbafa: return logical_shift(1,6);
    case 0xbafc: return offset(0,d[1]);
    case 0xbafe: return compare_byte_at(0);
    case 0xbb02: case 0xbb26: case 0xbbb8: return branch(!zero);
    case 0xbb10: case 0xbb36: case 0xbb96: return move(0,0,32);
    case 0xbb12: case 0xbb98: return byte_to(0);
    case 0xbb16: case 0xbb9c: return logical_shift(0,4);
    case 0xbb18: case 0xbb9e: return point(0);
    case 0xbb1e: case 0xbba4: return offset(0,d[0]);
    case 0xbb20: case 0xbb80: case 0xbbc6: return word_to(0);
    case 0xbb24: return flag(r.a[0],d[0]);
    case 0xbb34: return quick_advance(0,-3);
    case 0xbb38: return move(0,load(r.a[0],2));
    case 0xbb3e: return publish(d[0],4);

    // Sound and the next purchase prompt follow a successful debit.
    case 0xbb48: case 0xbb54: case 0xbb68: case 0xbb74: case 0xbb86: case 0xbba8:
    case 0xbbba: case 0xbbcc: case 0xbbd8: case 0xbbe2: return request();
    case 0xbb4e: case 0xbb7a: case 0xbb8c: case 0xbbc0: case 0xbbd2: return increment(1);
    case 0xbb62: return record_byte();
    case 0xbb6e: return increment(4);
    case 0xbb92: return increment(-2);
    case 0xbbae: return increment(-3);
    case 0xbbde: return increment(-7);
    default: throw std::logic_error("Unknown equipment store step");
    }
}

Step Town::supply_shop() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Choose between putting an item up for sale and buying from
    // the stock list. An empty bag returns to the party selection.
    case 0xbd80: case 0xbe4e: case 0xbe8a: case 0xbecc:
    case 0xbf44: case 0xbf92: case 0xc014: return pending();
    case 0xbd84: case 0xbd98: return relative(!zero);
    case 0xbd92: return compare_local();
    case 0xbd9c: case 0xbdfa: case 0xbe06: case 0xbe12: case 0xbe24: case 0xbe30:
    case 0xbe3c: case 0xbe42: case 0xbe64: case 0xbe70: case 0xbe76: case 0xbe7e: return request();
    case 0xbda2: case 0xbe0c: case 0xbe18: case 0xbe2a: case 0xbe48: case 0xbe6a:
    case 0xbe84: return increment(1);
    case 0xbda6: return move(2,16,32);
    case 0xbdec: return notice();
    case 0xbdf8: case 0xbe22: case 0xbed0: case 0xbf1c: case 0xbfd6: case 0xc02a: return branch(zero);
    case 0xbe00: return increment(2);
    case 0xbe1e: case 0xbf02: case 0xbf18: case 0xbf56: case 0xc026: return word_to(0);
    case 0xbe36: return increment(8);
    case 0xbe52: case 0xbe62: case 0xbe8e: case 0xbea4: case 0xbeb2: case 0xbed8:
    case 0xbf48: case 0xbf5a: case 0xbf96: case 0xbfa8: case 0xc018: return branch(!zero);
    case 0xbe54: case 0xbf98: case 0xbfea: return word_to(1);
    case 0xbe58: case 0xbf9c: return local_point(0);
    case 0xbe5c: case 0xbfa0: return logical_shift(1,6);
    case 0xbe5e: case 0xbfa2: return offset(0,d[1]);
    case 0xbe60: return test(load(r.a[0],1),8);

    // Only a sellable item gets an offer. Start with half the price,
    // then apply the special rate. The answer closes the corresponding
    // page before any equipment, inventory or balance change.
    case 0xbe90: case 0xbec6: case 0xbfb6: case 0xbfc6: return move(0,0,32);
    case 0xbe92: case 0xbfb8: return byte_to(0);
    case 0xbe96: case 0xbfbc: return logical_shift(0,4);
    case 0xbe98: case 0xbfbe: return point(0);
    case 0xbe9e: case 0xbfc4: return offset(0,d[0]);
    case 0xbea0: return flag(r.a[0],literal());
    case 0xbea6: case 0xbeb4: case 0xbec0: case 0xbee6: case 0xbef6:
    case 0xbf1e: case 0xbf36: case 0xbf3c: case 0xbf4a: case 0xbf5c: return request();
    case 0xbeac: case 0xbed2: return compare_panel_key();
    case 0xbeba: case 0xbee0: case 0xbeec: case 0xbefc: case 0xbf14: case 0xbf50:
    case 0xbf68: return increment(1);
    case 0xbec8: return move(0,previous(0,2));
    case 0xbeca: return logical_shift(0,1,true);
    case 0xbeda: return move(0,10,32);
    case 0xbedc: case 0xbfce: return publish(d[0],4);
    case 0xbef0: case 0xc00e: return move(1,0,32);
    case 0xbf06: return logical_shift(0,3,true);
    case 0xbf08: return filter(0);
    case 0xbf0c: return add(0,literal());
    case 0xbf10: return publish(d[0],2);
    case 0xbf2e: return move(0,load(address(),4),32);
    case 0xbf62: return increment(-7);

    // Reopen the item list or finish. A full inventory can send the
    // player back to choose a different recipient.
    case 0xbf6e: case 0xbf7a: case 0xbf86: case 0xbfaa: case 0xbfd8: case 0xbfe4:
    case 0xbff8: case 0xc004: case 0xc01a: case 0xc032: case 0xc03c: return request();
    case 0xbf74: case 0xbf80: case 0xbf8c: case 0xbfb0: case 0xbfde: case 0xbffe:
    case 0xc00a: case 0xc020: case 0xc02c: return increment(1);
    case 0xbfa4: return compare_byte_at(0);
    case 0xbfc8: return move(0,load(r.a[0],2));
    case 0xbff2: return record_byte();
    case 0xc038: return increment(-4);
    default: throw std::logic_error("Unknown supply store step");
    }
}
} // namespace psii::timing
