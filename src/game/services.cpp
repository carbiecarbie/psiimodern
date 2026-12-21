// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/town.h"

namespace psii::timing {
Step Town::storage() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // The counter offers different destinations after a story change.
    // A choice can start another service with a different portrait.
    case 0xc066: case 0xc07a: case 0xc08e: case 0xc09a: case 0xc0a0: case 0xc0ac:
    case 0xc0b8: case 0xc102: case 0xc10a: case 0xc116: case 0xc122: case 0xc128:
    case 0xc12e: return request();
    case 0xc06c: case 0xc0c4: case 0xc136: case 0xc1ea: case 0xc2f8: case 0xc396:
    case 0xc3ec: return pending();
    case 0xc070: case 0xc08c: case 0xc0b6: case 0xc0d2: case 0xc0da: case 0xc0e2:
        return branch(zero);
    case 0xc072: case 0xc3f2: return move(2,10,32);
    case 0xc078: case 0xc0ee: case 0xc1c4: case 0xc2a8: case 0xc2fc:
    case 0xc30e: case 0xc3f8: return branch(!zero);
    case 0xc080: case 0xc2b6: case 0xc400: return increment(5);
    case 0xc086: case 0xc148: case 0xc3a8: return compare_local();
    case 0xc094: case 0xc0be: case 0xc0e4: case 0xc0f0: case 0xc110: case 0xc11c: return increment(1);
    case 0xc0a6: return increment(3);
    case 0xc0b2: case 0xc0ea: case 0xc2a4: case 0xc41e: case 0xc42a: case 0xc436:
        return test(load(address(),1),8);
    case 0xc0c8: case 0xc13a: case 0xc14e: case 0xc39a: case 0xc3ae: return relative(!zero);
    case 0xc0cc: return move(2,20,32);
    case 0xc0ce: case 0xc200: case 0xc302: case 0xc4d4: return word_to(1);
    case 0xc0d4: return move(2,8,32);
    case 0xc0d6: case 0xc0de: return compare(d[1],literal(),16);
    case 0xc0dc: case 0xc15c: return move(2,24,32);
    case 0xc0f6: return add(1,literal());
    case 0xc0fa: return publish(d[1],2);
    case 0xc0fe: return publish(d[2],2);

    // The store room uses inventory number 24. Before taking an item
    // off its owner check both the place count and the storage bit.
    case 0xc152: case 0xc1a2: case 0xc1a8: case 0xc1b4: case 0xc1c6: case 0xc1d8:
    case 0xc1de: case 0xc1f0: case 0xc20c: case 0xc218: case 0xc224: case 0xc242:
    case 0xc24e: case 0xc262: case 0xc26e: case 0xc298: return request();
    case 0xc158: case 0xc1ae: case 0xc1ba: case 0xc1cc: case 0xc1e4: case 0xc1f6:
    case 0xc212: case 0xc21e: case 0xc268: case 0xc274: case 0xc280: return increment(1);
    case 0xc1c0: case 0xc27a: case 0xc286: case 0xc362: case 0xc36e: case 0xc45a:
    case 0xc482: return word_to(0);
    case 0xc1d2: return increment(6);
    case 0xc1ee: case 0xc20a: case 0xc230: case 0xc24c: case 0xc27e: case 0xc366: return branch(zero);
    case 0xc1fc: case 0xc2fe: return local_point(2);
    case 0xc204: case 0xc306: return logical_shift(1,6);
    case 0xc206: case 0xc308: return offset(2,d[1]);
    case 0xc208: return test(load(r.a[2],1),8);
    case 0xc22a: return compare_panel_key();
    case 0xc232: return move(0,0,32);
    case 0xc234: return byte_to(0);
    case 0xc238: return logical_shift(0,4);
    case 0xc23a: case 0xc454: return point(0);
    case 0xc240: case 0xc45e: return offset(0,d[0]);
    case 0xc248: return flag(r.a[0],literal());
    case 0xc25c: return move(1,24,32);
    case 0xc28a: case 0xc374: return logical_shift(0,3,true);
    case 0xc28c: case 0xc376: return filter(0);
    case 0xc290: case 0xc37a: return add(0,literal());
    case 0xc294: case 0xc37e: case 0xc466: return publish(d[0],2);
    case 0xc29e: return increment(-5);

    // Withdrawal saves the recipient while removing the old entry.
    // An empty list sets a negative cursor and skips closing a page.
    case 0xc2aa: case 0xc2b0: case 0xc2bc: case 0xc2c8: case 0xc2ce: case 0xc2da:
    case 0xc2e6: case 0xc2ec: case 0xc310: case 0xc31c: case 0xc322: case 0xc32a:
    case 0xc336: case 0xc34a: case 0xc356: case 0xc382: case 0xc388: return request();
    case 0xc2c2: case 0xc2d4: case 0xc2e0: case 0xc2f2: case 0xc316: case 0xc344:
    case 0xc350: case 0xc35c: case 0xc368: return increment(1);
    case 0xc30a: return compare_byte_at(2);
    case 0xc330: return copy_local();
    case 0xc372: return branch(r.sr&Negative);
    case 0xc38e: {
        W amount=literal();
        U dest=address();
        return write_back(dest,sum(load(dest,2),amount,16,true),false,true);
    }

    // The next desk selects its messages from progress flags. Finding
    // the requested item can open an exchange instead of the usual list.
    case 0xc3b2: case 0xc3e6: case 0xc3fa: case 0xc406: case 0xc40c: case 0xc412:
    case 0xc418: case 0xc424: case 0xc430: case 0xc43c: case 0xc448: case 0xc46a:
    case 0xc476: case 0xc48e: case 0xc49a: case 0xc4a6: case 0xc4be: return request();
    case 0xc3b8: case 0xc442: case 0xc44e: case 0xc470: case 0xc47c: case 0xc4a0:
    case 0xc4ac: case 0xc4b8: case 0xc4c4: case 0xc488: return increment(1);
    case 0xc3f0: case 0xc422: case 0xc42e: case 0xc43a: case 0xc486: return branch(zero);
    case 0xc460: return move(0,literal());
    case 0xc464: return move(0,load(r.a[0],1),8);
    case 0xc494: return increment(-2);
    case 0xc4b2: return move(0,50,32);
    case 0xc4ce: case 0xc4dc: return record_byte();
    case 0xc4e2: return increment(2);
    default: throw std::logic_error("Unknown deposit or exchange step");
    }
}
} // namespace psii::timing
