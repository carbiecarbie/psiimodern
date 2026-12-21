// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/town.h"

namespace psii::timing {
Step Town::departures() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Pause twice around the sound and fade. Reaching zero on the
    // decrement has the same effect as finding the timer empty.
    case 0xcbe8: case 0xcbee: case 0xcbf8: case 0xcc1e:
    case 0xcc2a: case 0xcc30: case 0xcc36: return request();
    case 0xcbf4: case 0xcc04: case 0xcc1a: return increment(1);
    case 0xcc02: case 0xcc28: return branch(!zero);
    case 0xcc08: case 0xcc14: return record_byte();
    case 0xcc3e: return pending();
    case 0xcc42: return branch(zero);
    case 0xcc44: return increment(-1);

    // The larger pictures have different patterns but fill the same
    // rectangle. Clear its top and bottom rows before the smaller pair.
    case 0xcc7c: case 0xcc82: case 0xccc4: case 0xcd18: case 0xcd22:
    case 0xcd3e: case 0xcd48: case 0xcdc6: case 0xcdd0: case 0xcdd6:
    case 0xcdf8: return request();
    case 0xcc88: case 0xccc0: case 0xcce0: case 0xcd1e: case 0xcd44:
    case 0xcdcc: case 0xcdfe: return increment(1);
    case 0xcc8e: case 0xcce6: case 0xcd90: case 0xcdde: return point(1);
    case 0xcc94: case 0xccb2: case 0xccd2: case 0xccec: case 0xcd0a:
    case 0xcd30: case 0xcd96: case 0xcdb8: case 0xcdea: return move(0,immediate(),32);
    case 0xcc9a: case 0xccf2: return move(1,27,32);
    case 0xcc9c: case 0xccf4: return move(2,13,32);
    case 0xcca2: case 0xccfa: case 0xcda8: return point(4);
    case 0xcca8: case 0xcd00: case 0xcdae: return point(0);
    case 0xccb8: case 0xccd8: case 0xcd10: case 0xcd36: case 0xcdbe: return move(7,literal());
    case 0xccd0: case 0xcd2e: return branch(!zero);
    case 0xcd54: return relative(!zero);
    case 0xcd58: case 0xcd5e: return move(0,42,32);
    case 0xcd64: return point(3);
    case 0xcd6a: case 0xcd7e: return send(immediate(),4);
    case 0xcd74: return move(1,0,32);
    case 0xcd76: case 0xcd88: return move(0,27,32);
    case 0xcd78: case 0xcd8a: return write_word(3,d[1]);
    case 0xcd7a: case 0xcd8c: return repeat(0);
    case 0xcd9c: return move(1,12,32);
    case 0xcd9e: case 0xcdf2: return move(2,11,32);
    case 0xcda4: return move(0,0,32);
    case 0xcde4: return product(0,literal());
    case 0xcde8: return offset(1,d[0]);
    case 0xcdf0: return move(1,14,32);
    case 0xce02: return move(0,1,32);

    // Read one cue every fourth update. Zero holds the picture,
    // positive entries select a new one, and -1 ends the sequence.
    case 0xce20: return increment(-1);
    case 0xce24: case 0xce3c: return branch(!(r.sr&Negative));
    case 0xce26: case 0xce44: case 0xce52: return request();
    case 0xce2c: return word_to(0);
    case 0xce30: case 0xce4c: case 0xce58: return increment(1);
    case 0xce34: return move(0,lookup(0),8);
    case 0xce38: case 0xce42: return branch(zero);
    case 0xce3a: return test(d[0],8);
    case 0xce3e: return compare(d[0],literal(),8);

    // Refill the two meters for each of the eight party records,
    // then restore selected bytes and four long fields from the backup.
    case 0xce62: return local_point(1);
    case 0xce66: return local_point(0);
    case 0xce6a: return move(1,0,32);
    case 0xce6c: return move(0,7,32);
    case 0xce6e: return quick_advance(0,4);
    case 0xce70: case 0xce74: return move_back(0);
    case 0xce72: return quick_advance(0,6);
    case 0xce76: return offset(1,literal());
    case 0xce7a: return offset(0,literal());
    case 0xce7e: case 0xce80: case 0xce82: case 0xce84: case 0xce86:
    case 0xce8c: return append(0,take(1),1);
    case 0xce88: return quick_advance(0,2);
    case 0xce8a: return quick_advance(1,2);
    case 0xce8e: case 0xce90: case 0xce92: case 0xce94: return copy_pair(1,0);
    case 0xce96: return quick_advance(0,8);
    case 0xce98: return quick_advance(1,8);
    case 0xce9a: return repeat(0);
    case 0xcea2: case 0xcea8: case 0xceae: case 0xceba: case 0xcec0:
    case 0xcec6: case 0xcecc: case 0xced2: case 0xced8: return request();
    case 0xceb4: return record_byte();

    // Check the whole equipment list on the first visit. Later a
    // single item is enough to reach the shared party search.
    case 0xcee0: return pending();
    case 0xcee4: return relative(!zero);
    case 0xcf0a: case 0xcf10: case 0xcf2a: case 0xcf3e: case 0xcf68:
    case 0xcf7a: case 0xcf88: case 0xcf96: case 0xcfa8: case 0xcfb4:
    case 0xcfc0: case 0xcfc6: case 0xcfcc: case 0xcfde: case 0xcfe4: case 0xcfea: return request();
    case 0xcf16: return compare_panel_key();
    case 0xcf1c: case 0xcf3c: case 0xcf54: case 0xcf60: case 0xcf86: case 0xcfa6: return branch(!zero);
    case 0xcf1e: return notice();
    case 0xcf26: return increment(4);
    case 0xcf30: case 0xcf62: case 0xcf6e: case 0xcfd8: return record_byte();
    case 0xcf38: return test(load(address(),1),8);
    case 0xcf44: return point(3);
    case 0xcf4a: return move(4,7,32);
    case 0xcf4c: return move(5,0,32);
    case 0xcf4e: return move(2,take(3),8);
    case 0xcf56: return change(5,1,false,16);
    case 0xcf58: return repeat(4);
    case 0xcf5c: return compare(d[5],literal(),8);
    case 0xcf74: case 0xcf8e: case 0xcf9c: case 0xcfae:
    case 0xcfd2: case 0xcff0: case 0xcff6: return increment(1);
    case 0xcf80: return move(2,108,32);
    case 0xcfa2: return word_to(0);
    case 0xcfba: return increment(3);
    default: throw std::logic_error("Unknown departure step");
    }
}
} // namespace psii::timing
