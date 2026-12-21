// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/town.h"

namespace psii::timing {
Step Town::treatment() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Recovery can be requested by the player or by a scripted
    // journey. The latter checks the roster itself and advances to
    // another service when it has finished reviving members.
    case 0xb666: case 0xb6bc: case 0xb6fa: case 0xb750: case 0xb828: case 0xba18: return pending();
    case 0xb66a: case 0xb67e: case 0xb82c: case 0xb840: return relative(!zero);
    case 0xb678: case 0xb83a: return compare_local();
    case 0xb682: case 0xb6b6: case 0xb6c2: case 0xb6e8: case 0xb6ee: case 0xb700:
    case 0xb71a: case 0xb744: case 0xb772: case 0xb77e: case 0xb78a: case 0xb790:
    case 0xb796: case 0xb79c: case 0xb7a6: case 0xb7d6: case 0xb7e2: case 0xb81c: return request();
    case 0xb688: case 0xb6e2: case 0xb6f4: case 0xb706: case 0xb720: case 0xb74a:
    case 0xb778: case 0xb784: case 0xb7ac: case 0xb7b8: case 0xb7dc: case 0xb7e8:
    case 0xb7fc: case 0xb80a: case 0xb816: return increment(1);
    case 0xb6ae: case 0xb7f4: case 0xb802: return notice();
    case 0xb6c0: case 0xb6dc: case 0xb7b6: case 0xb814: return branch(zero);
    case 0xb6c8: case 0xb70c: case 0xb8b4: case 0xb9d8: return local_point(0);
    case 0xb6cc: case 0xb710: case 0xb7b2: case 0xb810: return word_to(0);
    case 0xb6d0: case 0xb730: case 0xb75a: case 0xb7c8: case 0xb8be:
    case 0xb92a: case 0xb9b0: case 0xb9e0: return local_point(2);
    case 0xb6d4: case 0xb8c2: case 0xb9e4: return move(1,take(0,2));
    case 0xb6d6: case 0xb734: case 0xb75e: case 0xb7d0: case 0xb8c4:
    case 0xb932: case 0xb9b8: case 0xb9e6: return logical_shift(1,6);
    case 0xb6d8: return test(load(indexed(2,1),2));
    case 0xb6de: case 0xb8d8: case 0xb9f4: return repeat(0);
    case 0xb6fe: case 0xb73a: case 0xb754: case 0xb764: case 0xb7c6: return branch(!zero);
    case 0xb714: return compare(d[0],load(address(),2),16);
    case 0xb718: return branch(r.sr&(Carry|Zero));
    case 0xb726: return add(0,d[0]);
    case 0xb728: return move(1,load(indexed(0),2));
    case 0xb72c: return publish(d[1],2);
    case 0xb736: case 0xb760: case 0xb7d2: case 0xb8c6:
    case 0xb934: case 0xb9ba: case 0xb9e8: return offset(2,d[1]);
    case 0xb738: case 0xb936: return test(take(2,2));
    case 0xb73c: case 0xb7d4: case 0xb9ee: case 0xb9f2: return move_back(2);
    case 0xb73e: case 0xb7ee: case 0xb9c0: case 0xb9f8: return record_byte();
    case 0xb756: case 0xb7cc: case 0xb92e: case 0xb9b4: return word_to(1);
    case 0xb762: case 0xb946: return test(load(r.a[2],2));
    case 0xb766: return quick_advance(2,8);
    case 0xb768: return move(0,load(r.a[2],2));
    case 0xb76a: return product(0,literal());
    case 0xb76e: case 0xb8f8: case 0xb91a: return publish(d[0],4);
    case 0xb7be: case 0xb976: return move(0,load(address(),4),32);
    case 0xb822: return increment(-6);

    // The hospital counts only living members missing health or
    // technique points. A healthy party skips the fee. Treatment of
    // a status condition is a separate quote for one member.
    case 0xb844: case 0xb88a: case 0xb896: case 0xb8a2: case 0xb902: case 0xb90e:
    case 0xb94a: case 0xb952: case 0xb95e: case 0xb988: case 0xb994:
    case 0xb9c6: case 0xb9cc: case 0xba06: case 0xba0c: case 0xba1e:
    case 0xba30: case 0xba42: case 0xba4c: return request();
    case 0xb84a: case 0xb89c: case 0xb8a8: case 0xb908: case 0xb91e: case 0xb958:
    case 0xb964: case 0xb970: case 0xb98e: case 0xb9d2: case 0xba12: case 0xba24: return increment(1);
    case 0xb87c: case 0xb8e0: case 0xb93a: case 0xb980: return notice();
    case 0xb888: case 0xb8ca: case 0xb8d4: case 0xb928: case 0xb96e:
    case 0xb9ec: case 0xba2e: case 0xba40: return branch(zero);
    case 0xb890: case 0xb8fc: case 0xb99a: case 0xba36: return increment(2);
    case 0xb8ae: case 0xb8b8: case 0xb924: case 0xb96a: case 0xb9a6: case 0xb9dc:
    case 0xba2a: case 0xba3c: return word_to(0);
    case 0xb8b2: case 0xb8ce: case 0xb8de: case 0xb948: case 0xb97e: case 0xb9aa: case 0xba1c:
        return branch(!zero);
    case 0xb8bc: return move(2,0,32);
    case 0xb8c8: case 0xb8d0: case 0xb9ea: return move(1,take(2,2));
    case 0xb8cc: return compare(d[1],take(2,2),16);
    case 0xb8d2: return compare(d[1],load(r.a[2],2),16);
    case 0xb8d6: return change(2,1,false,16);
    case 0xb8dc: return test(d[2],8);
    case 0xb8e8: return increment(7);
    case 0xb8ee: return move(0,d[2]);
    case 0xb8f0: return product(0,load(address(),2));
    case 0xb914: return move(0,10,32);
    case 0xb938: return branch(r.sr&Negative);
    case 0xb942: return increment(5);

    // The countdown goes through zero. Only then apply the cure,
    // request the sound and start the second delay.
    case 0xb9a0: case 0xba00: return increment(-1);
    case 0xb9a4: case 0xba04: return branch(!(r.sr&Negative));
    case 0xb9bc: {
        W keep=literal();
        W value=load(r.a[2],2)&keep;
        flags(value,16);
        return write_back(r.a[2],value,false);
    }
    case 0xb9f0: return quick_advance(2,6);
    case 0xba48: return increment(-8);
    default: throw std::logic_error("Unknown treatment step");
    }
}
} // namespace psii::timing
