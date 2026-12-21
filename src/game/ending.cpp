// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/battle.h"

namespace psii::timing {
Step Battle::ending() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,negative=r.sr&Negative,carry=r.sr&Carry;
    switch(r.pc) {
    // Mode 8 (from $02BE): music $93, display off, art via $FF0000 (color 11 cleared) to
    // video, background 40x28 at $E000, objects cleared, palette 1, 64x64 planes, display on.
    case 0x7590: return move(0,literal());
    case 0x759c: case 0x75b2: case 0x768c: return interrupt_mask();
    case 0x75a0: case 0x767e: return move(0,load(address(),2));
    case 0x75a4: return keep(0);
    case 0x75a8: case 0x7686: return send(d[0],2);
    case 0x75b6: return point(4);
    case 0x75bc: case 0x75fc: case 0x7610: case 0x7624: return point(0);
    case 0x75ca: return point(6);
    case 0x75d0: case 0x75d4: case 0x75d8: case 0x75dc: case 0x75e0: case 0x75e4:
        return write_word(6,literal());
    case 0x75e8: case 0x766a: case 0x7670: return publish(literal(),2);
    case 0x75ee: return write_word(6,load(address(),2));
    case 0x75f2: case 0x7606: case 0x761a: return send(immediate(),4);
    case 0x762e: return point(1);
    case 0x7634: return move(0,immediate(),32);
    case 0x763a: return move(1,39,32);
    case 0x763c: return move(2,27,32);
    case 0x7642: return local_point(6);
    case 0x7646: return move(7,0,32);
    case 0x7648: return move(6,literal());
    case 0x764c: return append(6,d[7],4);
    case 0x764e: return repeat(6);
    case 0x7652: return move(0,1,32);
    case 0x7658: return local_point(0);
    case 0x765c: return move(0,0,32);
    case 0x765e: return move(1,7,32);
    case 0x7660: return append(0,d[0],4);
    case 0x7662: return repeat(1);
    case 0x7666: return publish(d[0],2);
    case 0x7676: return send(literal(),2);
    case 0x7682: return combine(0,d[0]|literal());

    // Six scenes ($7914 picture, $7932 message $182A-$182F, palettes 68-73), a picture that
    // opens in 7 updates (palette 74), music $E0, then message $1830 with palette 75.
    case 0x7694: case 0x76ae: case 0x76c0: case 0x76da: case 0x76e8: case 0x76ee: case 0x7708:
    case 0x771a: case 0x7734: case 0x7746: case 0x7760: case 0x7772: case 0x7778: case 0x7792:
    case 0x77c8: case 0x77e4: case 0x77f6: return publish(literal(),2);
    case 0x769a: case 0x76c6: case 0x76f4: case 0x7720: case 0x774c: case 0x777e: case 0x77b2:
        return publish(literal(),1);
    case 0x76a4: return move(0,0,32);
    case 0x76aa: case 0x76d6: case 0x7704: case 0x7730: case 0x775c: case 0x778e: case 0x77f2:
        return move(1,literal());
    case 0x76b4: return move(0,68,32);
    case 0x76b6: case 0x7710: case 0x773c: case 0x7768: case 0x779a: return move(2,immediate(),32);
    case 0x76d0: return move(0,8,32);
    case 0x76e0: return move(0,69,32);
    case 0x76e2: return move(2,32,32);
    case 0x76fe: return move(0,16,32);
    case 0x770e: return move(0,70,32);
    case 0x772a: return move(0,24,32);
    case 0x773a: return move(0,71,32);
    case 0x7756: return move(0,32,32);
    case 0x7766: return move(0,72,32);
    case 0x7788: return move(0,40,32);
    case 0x7798: return move(0,73,32);
    case 0x77a8: return move(0,74,32);
    case 0x77ae: return move(3,48,32);
    case 0x77b0: return move(5,6,32);
    case 0x77bc: return move(0,d[3]);
    case 0x77c2: return change(3,8,false,16);
    case 0x77c4: return repeat(5);
    case 0x77d2: return move(0,literal(),8);
    case 0x77de: case 0x77fc: return move(0,75,32);
    case 0x77fe: return move(2,0,32);

    // Credits from $7A5A, music $97: per pass 3 updates, objects, sprites, $6AE0, scroll 1
    // pixel, a row each 8 ($787E). At $C5 wait for A, B or C, set 64x32 planes and mode 0.
    case 0x7804: return move(0,literal(),8);
    case 0x780c: case 0x7812: case 0x781e: return publish(literal(),2);
    case 0x7818: return point(3);
    case 0x7824: return move(0,2,32);
    case 0x7826: case 0x785c: case 0x7876: return publish(literal(),1);
    case 0x7830: return repeat(0);
    case 0x7840: return move(0,load(address(),2));
    case 0x7844: return change(0,1,false,16);
    case 0x7846: case 0x784e: return filter(0);
    case 0x784a: return publish(d[0],2);
    case 0x7852: case 0x785a: return branch(!zero);
    case 0x7856: return compare_byte_at(3);
    case 0x7866: return limit_local();
    case 0x786c: return branch(zero);
    case 0x786e: return send(literal(),2);

    // Write the row 32 lines below the view (40 cells). While $F770 counts blank rows clear
    // it; else 32 blank, <20 blank run, $C1/$C3/$C4 end, glyph code+$4BF (bit 5: line 1).
    case 0x787e: return move(0,load(address(),2));
    case 0x7882: case 0x788c: case 0x78e8: case 0x78ec: return change(0,literal(),false,16);
    case 0x7886: return logical_shift(0,4);
    case 0x7888: return filter(0);
    case 0x7890: return swap(0);
    case 0x7892: return move(0,literal());
    case 0x7896: return send(d[0],4);
    case 0x789c: return point(2);
    case 0x78a2: return move(1,39,32);
    case 0x78a4: case 0x78fe: return increment(-1);
    case 0x78a8: return branch(!negative);
    case 0x78aa: return increment(3);
    case 0x78ae: return move(0,0,32);
    case 0x78b0: return move(0,take(3),8);
    case 0x78b2: case 0x78b8: case 0x78be: case 0x78c4: case 0x78ca: case 0x78d0:
        return compare(d[0],literal());
    case 0x78b6: case 0x78bc: case 0x78c2: case 0x78c8: case 0x78ce: case 0x78e6:
        return branch(zero);
    case 0x78d4: return branch(!carry);
    case 0x78d6: case 0x78f6: case 0x790a: return write_word(2,literal());
    case 0x78da: return change(1,1,true,16);
    case 0x78dc: return repeat(0);
    case 0x78e2: return register_bit(0,Bit::Clear);
    case 0x78f0: return write_word(2,d[0]);
    case 0x78f2: case 0x78fa: case 0x790e: return repeat(1);
    case 0x7904: return publish(literal(),2);

    // Send picture block d0 from the eight-byte table at $79F2 (source, video address, width
    // minus 1, height minus 1) through $5E6A.
    case 0x7914: return point(0);
    case 0x791a: return offset(0,d[0]);
    case 0x791c: return cursor(1,take(0,4));
    case 0x791e: return move(0,take(0,2));
    case 0x7920: return swap(0);
    case 0x7922: return move(0,literal());
    case 0x7926: return move(1,0,32);
    case 0x7928: return move(1,take(0),8);
    case 0x792a: return move(2,0,32);
    case 0x792c: return move(2,take(0,1),8);

    // Window origin d1 ($CD16/$CD18), palette d0, slide $F61C/$F620 by d2 until both wrap to
    // 0, then $F61A passes of two updates with $F5AC so the message prints.
    case 0x7932: case 0x7936: return publish(d[1],2);
    case 0x793a: case 0x7940: return publish(literal(),2);
    case 0x794a: case 0x797c: case 0x7986: return publish(literal(),1);
    case 0x7954: case 0x7966: return add_to_word(address(),d[2]);
    case 0x7958: case 0x796a: return mask_word(true);
    case 0x795e: case 0x7970: case 0x797a: case 0x7998: return branch(!zero);
    case 0x7960: case 0x7972: return move(2,literal());
    case 0x7964: case 0x7976: return swap(2);
    case 0x7978: return test(d[2],32);
    case 0x7994: return increment(-1);

    // Clear video $C000-$DFFF (plane A) with a DMA fill, wait for it, then set a 60-update
    // wait that falls into $79D2.
    case 0x799a: return point(6);
    case 0x79a0: case 0x79a4: case 0x79a8: case 0x79ac: case 0x79b0: case 0x79b4: case 0x79c8:
        return write_word(6,literal());
    case 0x79b8: return send(literal(),2);
    case 0x79c0: return move(7,load(r.a[6],2));
    case 0x79c2: return filter(7);
    case 0x79c6: return branch(!zero);
    case 0x79cc: return publish(literal(),2);

    // Count $F61A down, one plain update (request 12) per step, then leave 360 for the next
    // scene.
    case 0x79d2: return publish(literal(),1);
    case 0x79dc: return increment(-1);
    case 0x79e0: return branch(!zero);
    case 0x79e2: return publish(literal(),2);

    // Short pause: 120 updates through $79D2.
    case 0x79ea: return publish(literal(),2);
    default: throw std::logic_error("Unknown ending continuation");
    }
}
} // namespace psii::timing
