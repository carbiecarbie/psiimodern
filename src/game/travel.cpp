// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/town.h"

namespace psii::timing {
Step Town::travel() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // A trip in either direction changes the arrival coordinates.
    // Both paths draw the same travelling object, with the palette
    // selected after setting the destination.
    case 0xc4ee: case 0xc62c: case 0xc640: case 0xc7ac: case 0xc8a0: return pending();
    case 0xc4f2: case 0xc506: case 0xc644: case 0xc658: case 0xc8a4:
    case 0xca72: case 0xca96: return relative(!zero);
    case 0xc500: case 0xc5e0: case 0xc652: case 0xc9de: return compare_local();
    case 0xc50a: case 0xc52a: case 0xc530: case 0xc53c: case 0xc554: case 0xc55a:
    case 0xc560: case 0xc566: case 0xc578: case 0xc57e: case 0xc584:
    case 0xc5d8: case 0xc5f4: return request();
    case 0xc510: case 0xc536: case 0xc542: case 0xc54e: case 0xc56c: return increment(1);
    case 0xc548: case 0xc58a: case 0xc5fa: return word_to(0);
    case 0xc54c: case 0xc5e6: return branch(zero);
    case 0xc58e: return keep(0);
    case 0xc592: case 0xc602: return send(d[0],2);
    case 0xc59c: case 0xc5b0: return send(immediate(),4);
    case 0xc5a6: case 0xc5ba: return point(0);
    case 0xc5c4: case 0xc80e: case 0xcb6c: return point(1);
    case 0xc5ca: return move(0,immediate(),32);
    case 0xc5d0: return move(1,5,32);
    case 0xc5d2: return move(2,5,32);
    case 0xc5de: return move(0,57,32);
    case 0xc5e8: return change(0,1,false,16);
    case 0xc5ee: case 0xcad8: return move(0,60,32);
    case 0xc5fe: return combine(0,d[0]|literal());
    case 0xc608: case 0xc616: case 0xc632: case 0xc638: return record_byte();
    case 0xc630: case 0xc7b0: case 0xc7ec: case 0xc9c4: case 0xca84:
    case 0xcaf8: case 0xcb4e: return branch(!zero);

    // Lessons have two prices. The long wait and the change to the
    // pupil's record come only after accepting and paying the fee.
    case 0xc65c: case 0xc6a4: case 0xc6aa: case 0xc6b6: case 0xc6c8: case 0xc6d4:
    case 0xc6e2: case 0xc6fa: case 0xc706: case 0xc718: case 0xc724: case 0xc730:
    case 0xc74a: case 0xc75a: case 0xc78e: case 0xc79a: case 0xc7a0: case 0xc7d6:
    case 0xc7f0: case 0xc7fc: case 0xc802: return request();
    case 0xc662: case 0xc6b0: case 0xc6bc: case 0xc6ce: case 0xc6e8: case 0xc6f4:
    case 0xc700: case 0xc70c: case 0xc72a: case 0xc736: case 0xc73c: case 0xc772:
    case 0xc77e: case 0xc7a6: case 0xc7d0: case 0xc808: return increment(1);
    case 0xc6c2: case 0xc6ee: case 0xc712: case 0xc740: case 0xc778: case 0xc7e0: return word_to(0);
    case 0xc6c6: case 0xc6f2: case 0xc716: case 0xc748: case 0xc77c: case 0xc78c: return branch(zero);
    case 0xc6da: return add_request();
    case 0xc71e: case 0xc794: case 0xc7f6: case 0xcb04: case 0xcbaa: return increment(2);
    case 0xc744: case 0xc820: return filter(0);
    case 0xc750: case 0xc760: case 0xc76a: case 0xc918: case 0xc9e6:
    case 0xca42: case 0xca4a: case 0xcabe: return notice();
    case 0xc784: case 0xcb46: return move(0,load(address(),4),32);
    case 0xc7b6: case 0xc7be: return record_byte();
    case 0xc7bc: return move(0,119,32);
    case 0xc7c8: return repeat(0);
    case 0xc7dc: return local_point(0);
    case 0xc7e4: return logical_shift(0,6);
    case 0xc7e6: return offset(0,d[0]);
    case 0xc7e8: return flag(r.a[0],literal(),Bit::Set);
    case 0xc7ee: return adjust(r.a[0],1,false,true);

    // The music list wraps at either end. Skip entries whose event
    // has not happened. The chosen record supplies the sound request.
    case 0xc814: case 0xcae8: case 0xcb5a: return local_point(2);
    case 0xc818: case 0xc952: return word_to(1);
    case 0xc81c: return byte_to(0);
    case 0xc824: case 0xc82a: case 0xc836: case 0xc848: case 0xc84e:
    case 0xc858: case 0xc864: return branch(zero);
    case 0xc826: case 0xc832: case 0xc854: case 0xc860: return register_flag(0);
    case 0xc82c: return change(1,2,true);
    case 0xc82e: return branch(!(r.sr&Negative));
    case 0xc830: return move(1,42,32);
    case 0xc838: return change(1,2);
    case 0xc83a: return compare(d[1],literal(),16);
    case 0xc83e: return branch(r.sr&Carry);
    case 0xc840: return move(1,0,32);
    case 0xc842: return move(2,0,32);
    case 0xc844: return move(2,load(indexed(1,1),1),8);
    case 0xc84a: return test(load(indexed(2,2),1),8);
    case 0xc850: return publish(d[1],2);
    case 0xc85a: return increment(1);
    case 0xc866: return copy_byte(load(indexed(1,1),1));
    case 0xc86c: return request();

    // A return home can continue an earlier event. The item search
    // and story state decide which conversation comes next.
    case 0xc8ca: case 0xc8d0: case 0xc8d6: case 0xc8ea: case 0xc8f6:
    case 0xc902: case 0xc922: case 0xc92a: case 0xc940: case 0xc960:
    case 0xc98e: case 0xc99a: case 0xc9a4: case 0xc9aa: case 0xc9b0: case 0xc9b6:
    case 0xc9c6: case 0xc9cc: case 0xc9d8: case 0xc9f4: case 0xca00: case 0xca06:
    case 0xca0c: case 0xca12: case 0xca18: case 0xca22: case 0xca28: case 0xca2e:
    case 0xca36: return request();
    case 0xc8dc: case 0xc8f0: case 0xc908: case 0xc90e: case 0xc930: case 0xc936:
    case 0xc9ee: case 0xca3c: case 0xca52: return increment(1);
    case 0xc8e2: return move(2,11,32);
    case 0xc8e8: case 0xc916: case 0xc93e: case 0xc998: case 0xc9e4: return branch(zero);
    case 0xc8fc: case 0xc9fa: return increment(3);
    case 0xc912: case 0xc93a: return word_to(0);
    case 0xc94c: case 0xc95a: case 0xca58: case 0xca5e: return record_byte();
    case 0xca64: return request();
    case 0xc994: return test(load(address(),1),8);
    case 0xc9a0: return increment(6);
    case 0xc9be: return move(2,10,32);
    case 0xc9d2: return increment(2);

    // The station scans the twelve remembered destinations for a
    // different town. On success translate the chosen row back to a
    // map number, then convert its tile coordinates to pixels.
    case 0xca6e: case 0xcb3a: case 0xcb5e: return word_to(0);
    case 0xca80: case 0xca92: return compare(d[0],literal(),16);
    case 0xca86: case 0xca9a: case 0xcacc: case 0xcae2: case 0xcafe: case 0xcb0a:
    case 0xcb16: case 0xcb22: case 0xcb2e: case 0xcb50: case 0xcb76: case 0xcb7c:
    case 0xcb82: case 0xcba4: return request();
    case 0xca8c: case 0xcaa0: case 0xcb10: case 0xcb1c: case 0xcb28:
    case 0xcb34: case 0xcb40: case 0xcb56: return increment(1);
    case 0xcaca: case 0xcaf2: case 0xcb3e: return branch(zero);
    case 0xcad2: case 0xcbb6: return increment(3);
    case 0xcade: return publish(d[0],4);
    case 0xcaec: case 0xcb64: case 0xcb8e: case 0xcb98: return move(0,0,32);
    case 0xcaee: return move(1,11,32);
    case 0xcaf0: return move(0,take(2),8);
    case 0xcaf4: return compare(d[0],load(address(),2),16);
    case 0xcafa: return repeat(1);
    case 0xcb62: return offset(2,d[0]);
    case 0xcb66: return move(0,load(r.a[2],1),8);
    case 0xcb68: case 0xcb94: case 0xcb9e: return publish(d[0],2);
    case 0xcb72: return change(0,4,true,16);
    case 0xcb74: return branch(!(r.sr&Carry));
    case 0xcb8a: return add(0,d[0]);
    case 0xcb8c: return offset(1,d[0]);
    case 0xcb90: return move(0,take(1),8);
    case 0xcb92: case 0xcb9c: return logical_shift(0,4);
    case 0xcb9a: return move(0,load(r.a[1],1),8);
    case 0xcbb0: return record_byte();
    default: throw std::logic_error("Unknown travel step");
    }
}
} // namespace psii::timing
