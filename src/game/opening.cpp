// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
Step Display::title_objects() {
    const bool zero=r.sr&Zero;
    auto& d=r.d;
    switch(r.pc) {
    case 0x58b2: case 0x5928: case 0x5966: case 0x59fa: return move(0,load(field(0),2));
    case 0x58b6: case 0x592c: case 0x596a: case 0x59fe: return behavior_index();
    case 0x58b8: case 0x592e: case 0x596c: case 0x5a00: return dispatch_offset(d[0],true);
    case 0x58be: case 0x58c2: case 0x5934: case 0x5938: case 0x5972: case 0x5976:
    case 0x5a06: case 0x5a0a: case 0x5a0e: return relative();

    // One title object blinks after a button other than Start.
    // The other sets up once and leaves its picture in place.
    case 0x58c6: case 0x58cc: case 0x58d2: case 0x58e0: case 0x58ec: case 0x58fc:
    case 0x5910: case 0x593c: case 0x5942: case 0x5948: case 0x595c:
    case 0x5980: case 0x598e: case 0x599e: case 0x59aa: case 0x5a18: case 0x5a26:
    case 0x5a2c: case 0x5a32: case 0x5a46: case 0x5a4c: case 0x5a88: return field_literal(2);
    case 0x58d8: case 0x594e: case 0x5986: case 0x5a1e: return field_literal(4);
    case 0x58e6: case 0x5904: case 0x5920: case 0x5956: case 0x597a:
    case 0x59dc: case 0x5a12: case 0x5a40: case 0x5a5a: return field_literal(1);
    case 0x58f2: return move(0,load(address(),1),8);
    case 0x58f6: return keep(0);
    case 0x58fa: return branch(zero);
    case 0x590a: case 0x59a4: case 0x5a3a: case 0x5a54: case 0x5a82: return adjust_word(field(0));
    case 0x590e: case 0x59a8: case 0x5a3e: case 0x5a58: case 0x5a86: return branch(!(r.sr&Negative));
    case 0x5918: case 0x59d4: return compare_field();
    case 0x591e: return branch(!zero && !(r.sr&Carry));

    // Two later effects share these object conventions. One follows
    // eleven pairs of coordinates. The other delays visibility and
    // consumes its remaining timer twice on each visible pass.
    case 0x5994: case 0x5a70: return point(1);
    case 0x599a: case 0x59d0: return long_field(r.a[1]);
    case 0x59b0: return cursor(1,load(field(0),4));
    case 0x59b4: case 0x5a66: return adjust_word(field(0),false);
    case 0x59b8: case 0x59c4: return move(0,0,32);
    case 0x59ba: case 0x59c6: return move(0,take(1),8);
    case 0x59bc: case 0x59c8: return change(0,literal(),false,16);
    case 0x59c0: case 0x59cc: case 0x5a7e: return write_field(d[0],0,false,2);
    case 0x59da: return branch(!zero);
    case 0x5a62: return move(0,load(field(0),2));
    case 0x5a6a: {
        W bits=literal();
        U dest=field(0);
        W phase=load(dest,2)&bits;
        flags(phase,16);
        return write_back(dest,phase,false);
    }
    case 0x5a76: return offset(1,d[0]);
    case 0x5a78: return move(0,load(r.a[1],1),8);
    case 0x5a7a: return add(0,load(field(0),2));
    case 0x58bc: case 0x5902: case 0x5916: case 0x5926: case 0x5932: case 0x5962:
    case 0x5964: case 0x5970: case 0x59e2: case 0x5a04: case 0x5a38: case 0x5a52:
    case 0x5a60: case 0x5a8e: return finish();
    default: throw std::logic_error("Unknown animated title object");
    }
}

Step Display::title() {
    const bool zero=r.sr&Zero;
    auto& d=r.d;
    switch(r.pc) {
    // The logo and the title have separate timers. Check for a new
    // Start press at each of the original waits, even during a reveal.
    case 0x72b0: case 0x7402: case 0x8998: return move(0,literal(),8);
    case 0x72b4: case 0x72b8: case 0x72ce: case 0x72e2: case 0x72f6: case 0x72fc:
    case 0x731e: case 0x7328: case 0x732c: case 0x7348: case 0x735e: case 0x73a8:
    case 0x73bc: case 0x73d0: case 0x73e4: case 0x73f8: case 0x73fe: case 0x7406:
    case 0x744a: case 0x7460: case 0x746a: case 0x7478: case 0x747c: case 0x74a8:
    case 0x74c4: case 0x74da: case 0x74fa: case 0x7514: case 0x7530: case 0x7534:
    case 0x7538: case 0x88e6: case 0x88fc: case 0x8942: case 0x894c: case 0x8962:
    case 0x899c: case 0x89b2: case 0x89bc: case 0x89cc: case 0x89d0: return call();
    case 0x72bc: case 0x731a: case 0x734c: case 0x7394: case 0x745c:
    case 0x88ea: case 0x89ae: return interrupt_mask();
    case 0x72c0: case 0x730c: case 0x7350: case 0x744e:
    case 0x88ee: case 0x89a0: return move(0,load(address(),2));
    case 0x72c4: case 0x7354: case 0x88f2: return keep(0);
    case 0x7310: case 0x7452: case 0x89a4: return combine(0,d[0]|literal());
    case 0x72c8: case 0x7314: case 0x7358: case 0x7456: case 0x88f6: case 0x89a8:
        return send(d[0],2);
    case 0x72d2: case 0x7398: case 0x73ac: case 0x73c0: case 0x8932: return send(immediate(),4);
    case 0x72dc: case 0x73a2: case 0x73b6: case 0x73ca: case 0x7444: case 0x74d4:
    case 0x893c: return point(0);
    case 0x72e6: case 0x73d4: case 0x73e8: case 0x7498: case 0x74ea: return point(1);
    case 0x72ec: case 0x73da: case 0x73ee: case 0x74ba: case 0x750a: return move(0,immediate(),32);
    case 0x72f2: return move(1,11,32);
    case 0x72f4: return move(2,3,32);
    case 0x72fa: case 0x740a: return move(0,0,32);
    case 0x7300: case 0x7306: case 0x7428: case 0x7486: case 0x751e: case 0x7524:
    case 0x754a: case 0x7556: case 0x755e: case 0x756a: case 0x7570: case 0x7576:
    case 0x757c: case 0x7582: case 0x8976: case 0x897c: case 0x8982: return publish(literal(),2);
    case 0x7322: case 0x7340: case 0x7464: case 0x74a2: case 0x74f4: case 0x752a:
    case 0x7550: case 0x7564: case 0x7588: case 0x89b6: case 0x89e6: return publish(literal(),1);
    case 0x7330: case 0x7480: case 0x753c: case 0x8946: case 0x89d4: return test(load(address(),2));
    case 0x7334: return relative(zero);
    case 0x7338: case 0x746e: case 0x74ac: case 0x74fe: case 0x7542: return limit_local();
    case 0x733e: case 0x7540: case 0x7548: case 0x89e2: return branch(zero);
    case 0x7346: case 0x755c: case 0x758e: case 0x89e4: case 0x89ec: return finish();

    // Both screens fill VRAM with display off and wait for completion.
    case 0x7362: case 0x8900: return point(6);
    case 0x7368: case 0x736c: case 0x7370: case 0x7374: case 0x7378: case 0x737c: case 0x7390:
    case 0x8906: case 0x890a: case 0x890e: case 0x8912: case 0x8916: case 0x891a: case 0x892e:
        return write_word(6,literal());
    case 0x7380: case 0x7418: case 0x7420: case 0x891e: return send(literal(),2);
    case 0x7388: case 0x8926: return move(7,load(r.a[6],2));
    case 0x738a: case 0x8928: return filter(7);
    case 0x738e: case 0x7484: case 0x7504: case 0x892c: case 0x894a: case 0x89da: return branch(!zero);
    case 0x73e0: case 0x73f4: return move(1,39,32);
    case 0x73e2: case 0x73f6: return move(2,27,32);
    case 0x73fc: case 0x8960: return move(0,1,32);
    case 0x740c: return publish(d[0],4);
    case 0x7410: case 0x7414: return publish(d[0],2);
    case 0x742e: case 0x8950: case 0x8966: return local_point(6);
    case 0x7432: case 0x8954: case 0x896a: return move(7,0,32);
    case 0x7434: case 0x8956: case 0x896c: return move(6,literal());
    case 0x7438: case 0x895a: case 0x8970: return append(6,d[7],4);
    case 0x743a: case 0x895c: case 0x8972: return repeat(6);
    case 0x743e: case 0x74ce: return point(4);
    case 0x7474: case 0x74b2: return relative(!zero);
    case 0x748c: case 0x74de: return point(2);
    case 0x7492: case 0x74e4: return point(3);
    case 0x749e: case 0x74f0: return move(5,63,32);
    case 0x74a0: case 0x74f2: return move(4,3,32);
    case 0x74b6: case 0x7506: return repeat(4);
    case 0x74c0: case 0x7510: return move(7,literal());
    case 0x74c8: case 0x7518: return quick_advance(1,1);
    case 0x74ca: case 0x751a: return repeat(5);

    // The menu can return to this screen or leave for the field.
    case 0x8988: return cursor(0,immediate());
    case 0x898e: return publish(r.a[0],4);
    case 0x8992: case 0x89c0: case 0x89c6: return call_absolute();
    case 0x89d8: return branch(r.sr&Negative);
    case 0x89dc: {
        B value=literal();
        return compare(load(address(),1),value);
    }
    default: throw std::logic_error("Unknown opening screen");
    }
}

Step Display::intro() {
    return r.pc<0x89ee ? title() : party();
}

Step Display::party() {
    auto& d=r.d;
    switch(r.pc) {
    // Clear working data and seed three copies of the starting location.
    case 0x89ee: case 0x89fe: return local_point(6);
    case 0x89f2: case 0x8a02: return move(7,0,32);
    case 0x89f4: case 0x8a04: return move(6,literal());
    case 0x89f8: case 0x8a08: return append(6,d[7],4);
    case 0x89fa: case 0x8a0a: return repeat(6);
    case 0x8a0e: case 0x8a14: case 0x8a1a: case 0x8a44: case 0x8a4a: case 0x8a50:
    case 0x8a66: return publish(literal(),2);
    case 0x8a20: case 0x8a26: case 0x8a2c: case 0x8a32: case 0x8a38:
    case 0x8a3e: return publish(load(address(),2),2);
    case 0x8a56: case 0x8a5e: return publish(immediate(),4);
    case 0x8a6c: case 0x8a84: case 0x8a92: return point(0);
    case 0x8a72: case 0x8a8a: case 0x8a98: case 0x8aca: return local_point(1);
    case 0x8a76: return move(0,7,32);
    case 0x8a78: case 0x8a8e: case 0x8a9c: case 0x8aa0: case 0x8aa4: return call();
    case 0x8a7c: return offset(1,literal());
    case 0x8a80: return repeat(0);
    case 0x8aa8: return relative(true,Exit::Tail);

    // Each of eight characters has a separate ROM stat record.
    // Current and maximum resources initially agree. The final two
    // values share one packed byte in the source.
    case 0x8aac: return move(3,0,32);
    case 0x8aae: return move(4,7,32);
    case 0x8ab0: return local_call();
    case 0x8ab2: return change(3,1,false,16);
    case 0x8ab4: return repeat(4);
    case 0x8aba: case 0x8ac8: return move(1,d[3]);
    case 0x8abc: return point(2);
    case 0x8ac2: return logical_shift(1,2);
    case 0x8ac4: return offset(2,d[1]);
    case 0x8ac6: return cursor(2,load(r.a[2],4));
    case 0x8ace: return logical_shift(1,6);
    case 0x8ad0: return offset(1,d[1]);
    case 0x8ad2: return move(0,0,32);
    case 0x8ad4: return move(0,load(r.a[2],1),8);
    case 0x8ad6: return write_word(1,d[0]);
    case 0x8ad8: return quick_advance(1,U(-8));
    case 0x8ada: return quick_advance(2,4);
    case 0x8adc: case 0x8ae2: case 0x8aea: case 0x8aee: case 0x8af2: case 0x8af6:
    case 0x8afa: case 0x8afe: case 0x8b04: case 0x8b0a: return move(0,take(2),8);
    case 0x8ade: case 0x8ae0: case 0x8ae4: case 0x8ae6: case 0x8aec: case 0x8af0:
    case 0x8af4: case 0x8af8: case 0x8afc: case 0x8b00: case 0x8b02:
    case 0x8b06: return append(1,d[0],2);
    case 0x8ae8: return quick_advance(1,6);
    case 0x8b08: return quick_advance(1,5);
    case 0x8b0c: return move(1,d[0],8);
    case 0x8b0e: return logical_shift(0,4,true,8);
    case 0x8b10: return append(1,d[0],1);
    case 0x8b12: return keep(1);
    case 0x8b16: return append(1,d[1],1);
    case 0x8ab8: case 0x8b18: return finish();
    default: throw std::logic_error("Unknown party initialization");
    }
}
} // namespace psii::timing
