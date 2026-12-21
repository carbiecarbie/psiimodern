// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/music.h"

namespace psii::timing {
Step Music::selection() {
    const bool zero=r.sr&Zero,negative=r.sr&Negative;
    switch(r.pc) {
    // Either look up a transposed note in the cartridge's pitch table,
    // or assemble a raw two-byte pitch and add a signed adjustment.
    case 0xba2fa: return change(5,literal(),true);
    case 0xba2fe: return relative(!zero);
    case 0xba302: return track_flag(Bit::Set);
    case 0xba308: return relative();
    case 0xba30c: return move(6,literal());
    case 0xba310: return move(6,load(field(),1),8);
    case 0xba314: return relative(zero);
    case 0xba318: return change(6,2,true);
    case 0xba31a: return cursor(5,r.a[3]);
    case 0xba31c: case 0xba326: return call();
    case 0xba320: return offset(3,literal());
    case 0xba324: return move(5,take(),8);
    case 0xba32a: return repeat(6);
    case 0xba32e: return cursor(3,r.a[5]);
    case 0xba332: return change(5,load(field(),1));
    case 0xba336: return keep(5,16);
    case 0xba33a: return point(0);
    case 0xba340: return shift(5,1);
    case 0xba342: return write_field(load(indexed(0,5),2),3,true,2);
    case 0xba34a: return shift(5,8);
    case 0xba34c: return change(5,take());
    case 0xba34e: return move(0,0,32);
    case 0xba350: return move(0,load(field(),1),8);
    case 0xba354: return relative(!negative);
    case 0xba358: return combine(0,r.d[0]|literal(),16);
    case 0xba35c: return add(5,r.d[0]);
    case 0xba35e: return write_field(r.d[5],3,false,2);
    case 0xba330: case 0xba348: case 0xba362: return finish();

    // Scan up to three queued bytes, clearing them in order. Pending
    // priority can reject a request. A special request ends the scan.
    case 0xba364: return move(0,0,32);
    case 0xba366: return move(1,0,32);
    case 0xba368: return point(0);
    case 0xba36e: return point(1);
    case 0xba374: return point(2);
    case 0xba37a: return move(6,literal());
    case 0xba37e: return move(0,load(r.a[0],1),8);
    case 0xba380: return move(2,r.d[0]);
    case 0xba382: return compare(r.d[2],literal());
    case 0xba386: return relative(!(r.sr&Carry));
    case 0xba38a: return append(0,literal(),1);
    case 0xba38e: return change(0,literal(),true,16);
    case 0xba392: case 0xba39a: return relative(negative);
    case 0xba396: return move(1,load(indexed(2),1),8);
    case 0xba39e: return compare(r.d[1],load(r.a[1],1));
    case 0xba3a0: return relative(r.sr&Carry);
    case 0xba3a4: return store_byte(r.a[1],r.d[1]);
    case 0xba3a6: case 0xba3b6: case 0xba3c4: return send(r.d[2]);
    case 0xba3ac: return repeat(6);
    case 0xba3b2: return store_byte(r.a[0],literal());
    case 0xba3bc: return register_flag(1);
    case 0xba3c0: return relative(zero);
    case 0xba3b0: case 0xba3ca: return finish();

    // Route the selected request to a song, an effect or the control
    // table. Both comparisons with the same threshold consume time.
    case 0xba3cc: return move(0,0,32);
    case 0xba3ce: return system_flag();
    case 0xba3d6: return relative(zero);
    case 0xba3da: return move(0,load(absolute(),1),8);
    case 0xba3e0: case 0xba3e8: case 0xba3f0: case 0xba3f8: case 0xba400:
        return compare(r.d[0],literal());
    case 0xba3e4: case 0xba3ec: case 0xba3f4: case 0xba3fc: case 0xba404:
        return relative(r.sr&Carry);
    case 0xba408: case 0xba41c: case 0xba420: case 0xba424: return relative();
    case 0xba40c: return change(0,literal(),true);
    case 0xba410: return keep(0,32);
    case 0xba416: return shift(0,2);
    case 0xba418: return select(W(r.d[0]),0xba420,2,true);

    // Normal effects borrow music channels. Stop earlier effects and
    // install the nine-byte header of each new track in a fresh record.
    case 0xba428: return send(literal());
    case 0xba430: return push_selection(2);
    case 0xba432: return call();
    case 0xba436: return pop_selection(2);
    case 0xba438: case 0xba4b0: case 0xba4e8: return change(0,literal(),true);
    case 0xba43c: case 0xba4b4: return point(0);
    case 0xba442: case 0xba4ba: return call();
    case 0xba446: case 0xba4be: return move(5,literal());
    case 0xba44a: case 0xba4c2: return move(5,take(0),8);
    case 0xba44c: return change(5,1,true);
    case 0xba44e: return move(0,load(field(0),1),8);
    case 0xba452: return change(0,2,true);
    case 0xba454: return shift(0,2,false,8);
    case 0xba456: return point(1);
    case 0xba45c: return cursor(2,load(indexed(1),4));
    case 0xba460: {
        B bit=literal();
        return flag(field(2),bit,Bit::Set);
    }
    case 0xba466: return advance(2,immediate());
    case 0xba46c: case 0xba47e: return cursor(1,r.a[2]);
    case 0xba46e: return move(0,0,32);
    case 0xba470: return move(6,11,32);
    case 0xba472: return append(1,r.d[0],4);
    case 0xba474: case 0xba486: case 0xba4d2: return repeat(6);
    case 0xba478: return cursor(3,r.a[0]);
    case 0xba47a: return call();
    case 0xba480: case 0xba4c4: return move(6,literal());
    case 0xba484: case 0xba4d0: return append(1,take(0),1);
    case 0xba48a: case 0xba4d6: return write_field(literal(),2,false,2);
    case 0xba490: return offset(2,literal());
    case 0xba494: return repeat(5);
    case 0xba498: case 0xba4e4: return relative();
    case 0xba4c8: return point(1);
    case 0xba4ce: return cursor(2,r.a[1]);
    case 0xba4dc: {
        B bit=literal();
        return flag(absolute(),bit,Bit::Set);
    }

    // Restart the song from the bank selected by the video standard.
    // The two independent tempo reads set the reload and current counts.
    case 0xba4ec: return relative(r.sr&Carry);
    case 0xba4f0: return push_selection(4);
    case 0xba4f2: return call();
    case 0xba4f6: return pop_selection(4);
    case 0xba4f8: case 0xba50a: case 0xba520: case 0xba52e: return point(0);
    case 0xba4fe: case 0xba57e: return system_flag();
    case 0xba506: case 0xba586: return relative(zero);
    case 0xba510: case 0xba518: case 0xba526: return copy_absolute(load(indexed(0),1));
    case 0xba534: return call();
    case 0xba538: return move(5,0,32);
    case 0xba53a: return move(5,take(0),8);
    case 0xba53c: return change(5,1,true);
    case 0xba53e: return point(2);
    case 0xba544: return cursor(1,r.a[2]);
    case 0xba546: return move(6,literal());
    case 0xba54a: return append(1,take(0),1);
    case 0xba54c: return repeat(6);
    case 0xba550: return write_field(literal(),2,false,2);
    case 0xba556: return write_field(literal(),2);
    case 0xba55c: return advance(2,immediate());
    case 0xba562: return repeat(5);
    case 0xba566: case 0xba56e: case 0xba576: return send(literal());
    case 0xba58a: return move(0,load(absolute(),1),8);
    case 0xba590: case 0xba596: case 0xba59c: case 0xba5a2:
    case 0xba5a8: case 0xba5ae: case 0xba5b4: return send(r.d[0]);
    case 0xba5ba: return relative();
    case 0xba5be: return call();
    case 0xba5c2: return send(literal());
    case 0xba5ca: return finish();

    // Resolve the little-endian pointer relative to the sound bank.
    case 0xba5cc: return shift(0,1);
    case 0xba5ce: return move(1,load(indexed(0),2));
    case 0xba5d2: return cursor(0,immediate());
    case 0xba5d8: {
        W value=std::rotl(W(r.d[1]),8);
        next(true);clocks(18);
        flags(value,16,value&1);
        assign(1,value);
        return {};
    }
    case 0xba5da: return cursor(0,U(std::int16_t(r.d[1])));
    case 0xba5dc: return advance(0,immediate());
    case 0xba5e2: return finish();

    // Preserve the last song and one effect flag across a work-area
    // clear. Silence the two sound chips separately.
    case 0xba5e4: return move(0,literal(),8);
    case 0xba5e8: return move(1,literal(),8);
    case 0xba5ec: case 0xba618: case 0xba61c: return call();
    case 0xba5f0: return point(6);
    case 0xba5f6: return move(0,load(r.a[6],1),8);
    case 0xba5f8: return move(1,load(absolute(),1),8);
    case 0xba5fe: return move(6,literal());
    case 0xba602: return append(6,immediate(),4);
    case 0xba608: return repeat(6);
    case 0xba60c: return send(r.d[0]);
    case 0xba612: return send(r.d[1]);
    case 0xba620: return finish();

    // Tempo compensation adds one tick to the six music tracks.
    case 0xba622: case 0xba63c: return point(0);
    case 0xba628: return point(1);
    case 0xba62e: return test(load(r.a[0],1),8);
    case 0xba630: return relative(zero);
    case 0xba634: return adjust(r.a[1],1,true,true);
    case 0xba636: return relative(!zero);
    case 0xba63a: return store_byte(r.a[1],load(r.a[0],1));
    case 0xba642: return move(6,literal());
    case 0xba646: return adjust_word(field(0),false);
    case 0xba64a: return advance(0,immediate());
    case 0xba650: return repeat(6);
    case 0xba654: return finish();

    // Release the borrowed channels. One form includes the fourth slot.
    case 0xba656: case 0xba682: return point(5);
    case 0xba65c: case 0xba67e: case 0xba688: case 0xba6ca:
        std::swap(r.a[5],r.a[3]);next(true);clocks(2);return {};
    case 0xba65e: case 0xba68a: return move(7,2,32);
    case 0xba660: case 0xba68c: case 0xba6b0: return test(load(field(),2));
    case 0xba664: case 0xba690: return relative(!negative);
    case 0xba668: case 0xba694: case 0xba6b8: return write_field(literal());
    case 0xba66e: case 0xba672: case 0xba69a: case 0xba69e: case 0xba6be: case 0xba6c6: return call();
    case 0xba676: case 0xba6a2: return offset(3,literal());
    case 0xba67a: case 0xba6a6: return repeat(7);
    case 0xba6aa: return point(3);
    case 0xba6b4: return relative(zero);
    case 0xba6c2: return offset(3,-U(literal()));
    case 0xba680: case 0xba6cc: return finish();

    // Begin a fade and copy the linked voice levels. Attenuation
    // increases periodically until the final clear.
    case 0xba6ce: case 0xba6d6: case 0xba6de: case 0xba74e: return send(literal());
    case 0xba6e6: return point(0);
    case 0xba6ec: return move(6,0,32);
    case 0xba6ee: return move(6,load(field(0),1),8);
    case 0xba6f2: case 0xba72e: case 0xba738: case 0xba74a: return relative(zero);
    case 0xba6f6: return change(6,1,true,16);
    case 0xba6f8: return point(1);
    case 0xba6fe: case 0xba704: case 0xba70a: case 0xba710: case 0xba716:
        return write_field(load(field(0),1),1,true);
    case 0xba71c: return offset(1,literal());
    case 0xba720: case 0xba770: return repeat(6);
    case 0xba726: return move(0,0,32);
    case 0xba728: case 0xba732: return move(0,load(absolute(),1),8);
    case 0xba73c: case 0xba744: return adjust(absolute(),1,true,true);
    case 0xba756: return point(3);
    case 0xba75c: return move(6,literal());
    case 0xba760: return adjust(field(),1,false,true);
    case 0xba764: return move(3,load(field(),1),8);
    case 0xba768: return call();
    case 0xba76c: return offset(3,literal());
    case 0xba724: case 0xba742: case 0xba774: return finish();
    default: throw std::logic_error("Unknown song or effect continuation");
    }
}
} // namespace psii::timing
