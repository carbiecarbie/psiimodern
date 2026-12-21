// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
// A request advances by one strip per visit unless the caller asks
// for the full width. Each boundary below can suspend the renderer.
Step Display::window() {
    if(r.pc<0x9588) return window_request();
    if(r.pc<0x96ec) return window_message();
    if(r.pc<0x978c) return window_numbers();
    if(r.pc<0x9858) return window_draw();
    if(r.pc>=0x9872 && r.pc<0x997e) return window_restore();
    return window_tiles();
}

Step Display::window_request() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Finish pending work before considering a new message. A close
    // has the sign bit set. Opening waits for both scroll coordinates.
    case 0x937a: return move(1,load(address(),2));
    case 0x937e: return relative(!zero);
    case 0x9382: case 0x939c: case 0x93a8: return move(0,load(address(),2));
    case 0x9386: return relative(zero);
    case 0x938a: case 0x947e: return relative(r.sr&Negative);
    case 0x938e: case 0x93a0: case 0x93ac: return filter(0);
    case 0x9392: return point(1);
    case 0x9398: return logical_shift(0,3);
    case 0x939a: case 0x9542: return offset(1,d[0]);
    case 0x93a4: case 0x93b0: return relative(!zero);

    // Sixteen records. Form the plane address without carrying a
    // horizontal wrap into the next row. Keep a pointer to the saved
    // background, the template pointer, dimensions and request key.
    case 0x93b4: case 0x944c: case 0x9482: case 0x94fe: case 0x954c:
        return local_point(0);
    case 0x93b8: case 0x9450: case 0x9486: case 0x9502: case 0x953c: case 0x9550:
        return move(0,load(address(),2));
    case 0x93bc: case 0x9454: case 0x948a: case 0x9506: case 0x9554:
        return logical_shift(0,4);
    case 0x93be: case 0x9456: case 0x948c: case 0x9508: case 0x9556:
        return offset(0,d[0]);
    case 0x93c0: return local_point(5);
    case 0x93c4: return move(4,take(5,2));
    case 0x93c6: return move(5,load(r.a[5],2));
    case 0x93c8: return filter(4);
    case 0x93cc: return filter(5);
    case 0x93d0: return logical_shift(4,4);
    case 0x93d2: return logical_shift(5,2,true);
    case 0x93d4: return add(4,d[5]);
    case 0x93d6: return move(0,d[4]);
    case 0x93d8: return move(1,load(r.a[1],2));
    case 0x93da: case 0x93e2: case 0x9416: return filter(1);
    case 0x93de: case 0x93e8: return add(0,d[1]);
    case 0x93e0: return move(1,take(1,2));
    case 0x93e6: return move(2,d[0]);
    case 0x93ea: return combine(2,d[0]^d[2],16);
    case 0x93ec: return filter(2);
    case 0x93f0: return branch(zero);
    case 0x93f2: return change(0,literal(),true,16);
    case 0x93f6: case 0x943e: case 0x945a: return filter(0);
    case 0x93fa: case 0x9406: case 0x9434: return append(0,d[0],2);
    case 0x93fc: return transfer_pair(load(address(),4),0,true);
    case 0x9400: return copy_pair(1,0);
    case 0x9402: return move(0,0,32);
    case 0x9404: case 0x9432: return move(0,take(1),8);
    case 0x9408: case 0x9412: case 0x9436: case 0x9512: case 0x9582:
        return publish(d[0],2);
    case 0x940c: case 0x950c: return move(1,d[0]);
    case 0x940e: case 0x950e: return logical_shift(0,1,true);
    case 0x9410: case 0x9510: return change(0,1,false,16);
    case 0x941a: return publish(d[1],2);
    case 0x941e: case 0x9444: case 0x9470: case 0x94ae: case 0x951c: case 0x9530:
        return local_flag();
    case 0x9424: case 0x9476: case 0x9522: return branch(zero);
    case 0x9426: case 0x9524: return publish(load(address(),2),2);
    case 0x942c: case 0x9516: case 0x952a: return publish(literal(),2);
    case 0x943a: case 0x947a: case 0x9578: return move(0,load(address(),2));
    case 0x9442: return write_word(0,d[0]);
    case 0x944a: case 0x94b4: case 0x9536: return branch(!zero);

    // Save the covered tiles unless this is a redraw. Drawing expands
    // from the centre. Completing the last strip advances the index.
    case 0x9458: case 0x948e: case 0x950a: case 0x9558: return move(0,take(0,2));
    case 0x945e: return quick_advance(0,8);
    case 0x9460: return move(1,take(0,2));
    case 0x9462: case 0x949a: case 0x9564: return move(2,take(0,2));
    case 0x9464: return cursor(1,load(address(),4));
    case 0x9468: case 0x94a0: case 0x956a: return call();
    case 0x946c: case 0x955c: return publish(r.a[1],4);
    case 0x9478: case 0x94ec: case 0x954a: case 0x9586: return finish();
    case 0x9490: case 0x9560: return quick_advance(0,4);
    case 0x9492: case 0x955a: return cursor(1,take(0,4));
    case 0x9494: return change(1,1,true,16);
    case 0x9496: return offset(1,d[1]);
    case 0x9498: case 0x9562: return move(3,take(0,2));
    case 0x949c: case 0x9566: return move(1,load(address(),2));
    case 0x94a4: case 0x956e: return increment(2);
    case 0x94a8: case 0x94f4: case 0x9572: return increment(-1);
    case 0x94ac: case 0x94c0: case 0x9576: return branch(!zero);
    case 0x94b6: return increment(1);
    case 0x94ba: case 0x94f8: {
        const W mask=literal();
        U dest=address();
        W index=load(dest,2)&mask;
        flags(index,16);
        return write_back(dest,index,false);
    }
    case 0x94c2: return cursor(0,immediate());
    case 0x94c8: return publish(r.a[0],4);

    // Shift the request queue. Closing removes the record first,
    // clears its object using the inherited slot, then restores tiles.
    case 0x94cc: case 0x94d4: case 0x94dc: case 0x94e4: return move(0,load(address(),4),32);
    case 0x94d0: case 0x94d8: case 0x94e0: case 0x94e8: return publish(d[0],4);
    case 0x94ee: return test(load(address(),2));
    case 0x94f2: return branch(zero);
    case 0x9538: return local_point(1);
    case 0x9540: return logical_shift(0,6);
    case 0x9544: return move(1,0,32);
    case 0x9546: return relative(true,Exit::Tail);
    case 0x957c: return change(0,1,true);
    case 0x957e: return relative(zero);
    default: throw std::logic_error("Unknown window request continuation");
    }
}

// The busy flag belongs to the reader and its caller. This pass only
// advances the script pointer and the immediate-output flag.
Step Display::window_message() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    case 0x9588: return move(1,load(address(),2));
    case 0x958c: return relative(zero);
    case 0x9590: return point(2);
    case 0x9596: return point(3);
    case 0x959c: case 0x967c: case 0x9694: return cursor(1,load(address(),4));
    case 0x95a0: return local_call();
    case 0x95a2: return publish(r.a[1],4);
    case 0x95a6: return test(load(address(),2));
    case 0x95aa: case 0x95b6: case 0x95f8: case 0x96be: return branch(!zero);
    case 0x95ac: case 0x95f2: case 0x9606: case 0x9614: case 0x9664:
    case 0x96ac: case 0x96ea: return finish();
    case 0x95ae: return move(1,0,32);
    case 0x95b0: return move(1,load(r.a[1],1),8);
    case 0x95b2: case 0x95f4: case 0x9608: return compare(d[1],literal());
    // A line break waits for the countdown to become negative. At
    // the last line the game moves the previous rows up by one.
    case 0x95b8: return increment(-1);
    case 0x95bc: return branch(!(r.sr&Negative));
    case 0x95be: case 0x960e: case 0x96e4: return publish(literal(),2);
    case 0x95c4: case 0x95dc: case 0x9620: case 0x9648:
    case 0x9666: case 0x9684: case 0x96ae: return move(0,load(address(),2));
    case 0x95c8: return compare(d[0],load(address(),2),16);
    case 0x95cc: case 0x967a: return branch(zero);
    case 0x95ce: return increment(1);
    case 0x95d2: return branch(true);
    case 0x95d4: return cursor(4,r.a[1]);
    case 0x95d6: case 0x95fa: case 0x9680: case 0x9698: case 0x96a0: case 0x96d0:
        return call();
    case 0x95da: return cursor(1,r.a[4]);
    case 0x95e0: return move(1,load(address(),2));
    case 0x95e4: return logical_shift(1,7);
    case 0x95e6: return add(0,d[1]);
    case 0x95e8: case 0x9624: case 0x963a: case 0x965a: case 0x966e:
    case 0x9688: case 0x96b2: return filter(0);
    case 0x95ec: case 0x965e: return publish(d[0],2);
    case 0x95f0: case 0x9604: case 0x9662: return quick_advance(1,1);
    case 0x95fe: return publish(load(address(),2),2);
    case 0x960c: return branch(r.sr&Carry);

    // Each ordinary symbol selects two tiles, one above the other.
    // The horizontal advance wraps within the same plane row.
    case 0x9616: return add(1,d[1]);
    case 0x9618: return point(4);
    case 0x961e: return offset(4,d[1]);
    case 0x9628: case 0x963e: return write_word(2,d[0]);
    case 0x962a: case 0x9640: return write_word(2,literal());
    case 0x962e: return move(2,literal());
    case 0x9632: return move(2,take(4),8);
    case 0x9634: case 0x9646: return write_word(3,d[2]);
    case 0x9636: case 0x966a: return change(0,literal(),false,16);
    case 0x9644: return move(2,load(r.a[4],1),8);
    case 0x964c: return move(1,d[0],8);
    case 0x964e: return keep(1);
    case 0x9652: return change(0,2);
    case 0x9654: return keep(0);
    case 0x9658: return combine(0,d[0]|d[1]);

    // Row copy and page clear share the tile address routine.
    case 0x9672: case 0x968c: case 0x969c: case 0x96b6: case 0x96c0: return move(1,literal());
    case 0x9676: case 0x9690: case 0x96ba: return move(2,load(address(),2));
    case 0x96a4: case 0x96d4: return write_word(3,literal());
    case 0x96a8: return repeat(1);
    case 0x96c4: return change(2,1,false,16);
    case 0x96c6: return move(7,immediate(),32);
    case 0x96cc: return move(4,d[1]);
    case 0x96ce: return move(5,d[0]);
    case 0x96d8: return repeat(4);
    case 0x96dc: return move(0,d[5]);
    case 0x96de: return add(0,d[7],32);
    case 0x96e0: return repeat(2);
    default: throw std::logic_error("Unknown window message continuation");
    }
}

// Three changing values move one unit per update towards the target.
// Each occupies three positions with leading blanks.
Step Display::window_numbers() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    case 0x96ec: return test(load(address(),2));
    case 0x96f0: case 0x9756: case 0x976e: return branch(!zero);
    case 0x96f2: case 0x9780: case 0x978a: return finish();
    case 0x96f4: return publish(literal(),2);
    case 0x96fa: return point(2);
    case 0x9700: return point(3);
    case 0x9706: case 0x9710: case 0x971a: return local_point(0);
    case 0x970a: case 0x9714: case 0x971e: return move(1,literal());
    case 0x970e: case 0x9718: return local_call();
    case 0x9722: return move(5,take(0,2));
    case 0x9724: return compare(d[5],load(r.a[0],2),16);
    case 0x9726: case 0x9740: case 0x9774: return branch(zero);
    case 0x9728: case 0x9764: return branch(r.sr&Carry);
    case 0x972a: return adjust_word(r.a[0],false);
    case 0x972c: case 0x9768: return branch(true);
    case 0x972e: return adjust_word(r.a[0]);
    case 0x9730: return move(5,load(r.a[0],2));
    case 0x9732: return move(0,load(address(),2));
    case 0x9736: return move(2,d[0]);
    case 0x9738: return add(0,d[1]);
    case 0x973a: return combine(2,d[0]^d[2],16);
    case 0x973c: return filter(2);
    case 0x9742: return change(0,literal(),true,16);
    case 0x9746: return point(1);
    case 0x974c: return move(1,2,32);
    case 0x974e: return move(4,0,32);
    case 0x9750: return call();
    case 0x9754: return test(d[1],8);
    case 0x9758: case 0x9776: return move(4,literal(),8);
    case 0x975c: return move(2,literal());
    case 0x9760: return move(3,take(1,4),32);
    case 0x9762: return change(5,d[3],true,16);
    case 0x9766: return change(2,1);
    case 0x976a: return add(5,d[3]);
    case 0x976c: return test(d[4],8);
    case 0x9770: return compare(d[2],literal(),16);
    case 0x977a: return write_word(3,d[2]);
    case 0x977c: case 0x9786: return repeat(1);
    case 0x9782: return write_word(3,literal());
    default: throw std::logic_error("Unknown changing-number continuation");
    }
}

// The top, middle and bottom rows have different frame tiles. The
// visible width grows around a fixed centre within the template.
Step Display::window_draw() {
    auto& d=r.d;
    switch(r.pc) {
    case 0x978c: return point(2);
    case 0x9792: return point(3);
    case 0x9798: return move(7,immediate(),32);
    case 0x979e: return move(5,d[3]);
    case 0x97a0: return change(5,d[1],true,16);
    case 0x97a2: return filter(5);
    case 0x97a6: return move(6,d[0],8);
    case 0x97a8: return keep(6);
    case 0x97ac: return add(0,d[5],8);
    case 0x97ae: return keep(0);
    case 0x97b2: return combine(0,d[0]|d[6]);
    case 0x97b4: return change(2,2,true,16);
    case 0x97b6: return change(3,d[1],true,16);
    case 0x97b8: case 0x97c2: return move(5,literal());
    case 0x97bc: return register_flag(0);
    case 0x97c0: return branch(r.sr&Zero);
    case 0x97c6: case 0x97f6: return prepend_long(d[0],r.ssp);
    case 0x97c8: case 0x97f8: case 0x982e: return move(4,d[1]);
    case 0x97ca: case 0x97dc: case 0x97e6: case 0x97fa: case 0x980a:
    case 0x981a: case 0x9830: case 0x9842: case 0x984c: return call();
    case 0x97ce: case 0x97ea: case 0x97fe: case 0x981e: case 0x9834: case 0x9850:
        return move(5,literal(),8);
    case 0x97d2: case 0x97e0: case 0x97ee: case 0x9802: case 0x9822:
    case 0x9838: case 0x9846: case 0x9854: return write_word(3,d[5]);
    case 0x97d4: case 0x97e2: case 0x9804: case 0x9816: case 0x983a: case 0x9848:
        return repeat(4);
    case 0x97d8: case 0x9808: return branch(true);
    case 0x97da: case 0x9840: return move(5,take(1),8);
    case 0x97f0: case 0x9824: return restore_row();
    case 0x97f2: case 0x9826: return offset(1,d[3]);
    case 0x97f4: case 0x9828: return add(0,d[7]);
    case 0x980e: return move(6,load(address(),2));
    case 0x9812: return move(6,take(1),8);
    case 0x9814: return write_word(3,d[6]);
    case 0x982a: return repeat(2);
    case 0x983e: case 0x9856: return finish();
    default: throw std::logic_error("Unknown window row continuation");
    }
}

// Restore both edges of the saved rectangle and move the border
// inwards. The final pass copies just the remaining two columns.
Step Display::window_restore() {
    auto& d=r.d;
    switch(r.pc) {
    case 0x9872: return point(2);
    case 0x9878: return point(3);
    case 0x987e: return move(7,immediate(),32);
    case 0x9884: return cursor(4,r.a[1]);
    case 0x9886: return add(3,d[3]);
    case 0x9888: return compare_local();
    case 0x988e: return relative(!(r.sr&Zero));
    case 0x9892: case 0x9928: return filter(1);
    case 0x9896: case 0x98d0: case 0x992c: return move(6,d[0],8);
    case 0x9898: case 0x98d2: case 0x992e: return keep(6);
    case 0x989c: case 0x9932: return add(0,d[1],8);
    case 0x989e: case 0x98d8: case 0x9934: return keep(0);
    case 0x98a2: case 0x98dc: case 0x9938: return combine(0,d[0]|d[6]);
    case 0x98a4: case 0x993a: return offset(1,d[1]);
    case 0x98a6: case 0x98e0: case 0x993c: return move(4,d[2]);
    case 0x98a8: return move(5,d[0]);
    case 0x98aa: case 0x98b0: case 0x98e8: case 0x98f0: case 0x98fe:
    case 0x9906: case 0x9916: case 0x991e: case 0x9940: case 0x9946:
    case 0x9956: case 0x995c: case 0x996e: case 0x9974: return call();
    case 0x98ae: case 0x98f4: case 0x990a: case 0x9944: case 0x995a:
        return write_word(3,take(1,2));
    case 0x98b4: case 0x9922: case 0x9972: return write_word(3,load(r.a[1],2));
    case 0x98b6: return move(0,d[5]);
    case 0x98b8: case 0x98f8: case 0x990e: case 0x9950: case 0x9966: return offset(1,d[3]);
    case 0x98ba: case 0x98fa: case 0x9910: case 0x9952: case 0x9968: return add(0,d[7]);
    case 0x98bc: case 0x9912: case 0x996a: return repeat(4);
    case 0x98c0: case 0x997c: return finish();
    case 0x98c2: case 0x98e6: case 0x98fc: case 0x993e: case 0x9954:
        return prepend_long(d[0],r.ssp);
    case 0x98c4: return move(5,d[3]);
    case 0x98c6: return change(5,d[1],true,16);
    case 0x98c8: return filter(5);
    case 0x98cc: return offset(1,d[5]);
    case 0x98ce: return change(5,2,true,16);
    case 0x98d6: return add(0,d[5],8);
    case 0x98de: return change(2,2,true,16);
    case 0x98e2: return move(5,literal());
    case 0x98ec: case 0x9902: case 0x991a: case 0x994a: case 0x9960: case 0x9978:
        return write_word(3,literal());
    case 0x98f6: case 0x990c: case 0x9924: case 0x994e: case 0x9964: return restore_row();
    case 0x9926: return cursor(1,r.a[4]);
    default: throw std::logic_error("Unknown window restore continuation");
    }
}

Step Display::window_tiles() {
    auto& d=r.d;
    switch(r.pc) {
    // Program the next tile address with two separate control strobes.
    case 0x9858: return filter(0);
    case 0x985c: return write_word(2,d[0]);
    case 0x985e: return write_word(2,literal());
    case 0x9862: return move(6,d[0],8);
    case 0x9864: return keep(6);
    case 0x9868: return change(0,2);
    case 0x986a: return keep(0);
    case 0x986e: return combine(0,d[0]|d[6]);
    case 0x9870: return finish();

    // The capture and redraw loops have different data directions.
    // Keep each word on the bus, including waits and prefetch.
    case 0x997e: case 0x99a8: return point(2);
    case 0x9984: case 0x99ae: return point(3);
    case 0x998a: case 0x99b4: return move(7,immediate(),32);
    case 0x9990: case 0x99ba: return move(4,d[1]);
    case 0x9992: case 0x99bc: return move(5,d[0]);
    case 0x9994: case 0x99be: return call();
    case 0x9998: return write_word(3,take(1,2));
    case 0x99c2: return append(1,load(r.a[3],2),2);
    case 0x999a: case 0x99c4: return repeat(4);
    case 0x999e: case 0x99c8: return move(0,d[5]);
    case 0x99a0: case 0x99ca: return add(0,d[7],32);
    case 0x99a2: case 0x99cc: return repeat(2);
    case 0x99a6: case 0x99d0: return finish();
    default: throw std::logic_error("Unknown window tile continuation");
    }
}
} // namespace psii::timing
