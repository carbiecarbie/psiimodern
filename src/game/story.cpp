// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/town.h"

namespace psii::timing {
Step Town::story() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // A departure starts by checking the leader. On the next visit,
    // find the departing member and close the gap in the active lineup.
    case 0xddd0: case 0xde1e: case 0xde42: return test(d[2]);
    case 0xddd2: case 0xddd8: case 0xde00: case 0xde20: case 0xde26: case 0xde44: return branch(!zero);
    case 0xddd6: case 0xde24: case 0xde48: return change(2,1,true,16);
    case 0xddda: return store_byte(r.a[0],literal());
    case 0xddde: case 0xdde4: case 0xde16: case 0xde28: case 0xde2e: case 0xde3a: return request();
    case 0xddea: case 0xde34: case 0xde4c: return increment(1);
    case 0xddf0: return notice();
    case 0xddf8: return local_point(1);
    case 0xddfc: return check_next_member(1);
    case 0xde02: case 0xde06: case 0xde0a: return move_back(1);
    case 0xde04: case 0xde08: return quick_advance(1,4);
    case 0xde0c: return quick_advance(1,2);
    case 0xde0e: return write_word(1,literal());
    case 0xde12: return increment(-1);
    case 0xde4a: return branch(zero);

    // Sixteen objects appear at given tiles. Each gets a separate
    // random delay, with a longer wait in one version of the scene.
    case 0xde52: return move(3,d[0]);
    case 0xde54: return point(2);
    case 0xde5a: return local_point(1);
    case 0xde5e: return move(2,literal());
    case 0xde62: return field_literal(2,1);
    case 0xde68: case 0xde72: return move(0,0,32);
    case 0xde6a: case 0xde74: return move(0,take(2),8);
    case 0xde6c: case 0xde76: return logical_shift(0,4);
    case 0xde6e: case 0xde78: case 0xde8e: return write_field(d[0],1,false,2);
    case 0xde80: return filter(0);
    case 0xde84: return compare(d[3],literal(),16);
    case 0xde88: return branch(!zero);
    case 0xde8a: return add(0,literal());
    case 0xde92: return offset(1,literal());
    case 0xde96: return repeat(2);
    case 0xde9a: return request();
    case 0xdea0: return increment(1);

    // Preserve all eight character records before replacing the
    // equipment and inventory. The arrival at $CE5E restores the items.
    case 0xdec6: case 0xdf32: case 0xdfa8: return test(d[2]);
    case 0xdec8: case 0xdece: case 0xdf34: case 0xdfaa: case 0xdfb0: return branch(!zero);
    case 0xdecc: case 0xdfae: return change(2,1,true,16);
    case 0xded4: case 0xdeda: case 0xdee6: case 0xdeec: case 0xdef2: case 0xdef8:
    case 0xdefe: case 0xdf04: case 0xdf0a: case 0xdf10: case 0xdf16: case 0xdf1c:
    case 0xdf24: case 0xdf38: case 0xdf3e: case 0xdf48: case 0xdf4e: case 0xdfb8:
    case 0xdfd4: case 0xdfda: case 0xdfea: case 0xdff0: return request();
    case 0xdee2: case 0xdf2a: case 0xdf44: case 0xdfbe: case 0xdfe0: return increment(1);
    case 0xdf54: case 0xdf70: return local_point(0);
    case 0xdf58: return local_point(1);
    case 0xdf74: return move(1,0,32);
    case 0xdf76: return move(0,7,32);
    case 0xdf78: return quick_advance(0,6);
    case 0xdf7a: return write_word(0,d[1]);
    case 0xdf7c: return offset(0,literal());
    case 0xdf80: case 0xdf82: case 0xdf84: case 0xdf8a: return append(0,d[1],1);
    case 0xdf86: case 0xdf8e: return append(0,literal(),1);
    case 0xdf8c: return quick_advance(0,2);
    case 0xdf92: return append(0,literal(),2);
    case 0xdf96: return append(0,d[1],2);
    case 0xdf98: case 0xdf9a: case 0xdf9c: return append(0,d[1],4);
    case 0xdf9e: return quick_advance(0,8);
    case 0xdfa0: return repeat(0);
    case 0xdfb2: case 0xdff6: return record_byte();
    case 0xdfc4: return pending();
    case 0xdfc8: return branch(zero);
    case 0xdfca: return increment(-1);
    case 0xdfd0: case 0xdfe6: return store_byte(r.a[0],literal());

    // Scan the active lineup for a survivor. Different story states
    // can reopen the previous area or start a room at the current tile.
    case 0xdffe: case 0xe07a: case 0xe0be: case 0xe0f8: return test(d[2]);
    case 0xe000: case 0xe006: case 0xe030: case 0xe07c: case 0xe0c0:
    case 0xe0fa: case 0xe100: return branch(!zero);
    case 0xe004: case 0xe0fe: return change(2,1,true,16);
    case 0xe008: case 0xe00e: case 0xe042: case 0xe048: case 0xe052:
    case 0xe05a: case 0xe06c: case 0xe072: case 0xe07e: case 0xe08a: case 0xe09c:
    case 0xe0aa: case 0xe0b0: case 0xe0c2: case 0xe0d2: case 0xe0f0: case 0xe102:
    case 0xe108: case 0xe114: return request();
    case 0xe014: case 0xe03c: case 0xe04e: case 0xe090: case 0xe0c8: case 0xe10e: return increment(1);
    case 0xe01a: return local_point(1);
    case 0xe01e: case 0xe0d8: case 0xe0e4: return word_to(0);
    case 0xe022: return local_point(2);
    case 0xe026: return move(1,take(1,2));
    case 0xe028: return move(2,d[1]);
    case 0xe02a: return logical_shift(1,6);
    case 0xe02c: return test(load(indexed(2,1),2));
    case 0xe032: return repeat(0);
    case 0xe036: case 0xe066: case 0xe0b6: case 0xe11a: return record_byte();
    case 0xe060: return pending();
    case 0xe064: case 0xe088: case 0xe09a: return branch(zero);
    case 0xe084: case 0xe096: return test(load(address(),1),8);
    case 0xe0a2: return adjust(address(),1,false,true);
    case 0xe0ce: return store_byte(r.a[0],literal());
    case 0xe0dc: case 0xe0e8: return filter(0);
    case 0xe0e0: case 0xe0ec: return publish(d[0],2);

    // The two choices skip different parts of the conversation.
    // A battle request and a return to the field are separate phases.
    case 0xe122: return test(d[2]);
    case 0xe124: case 0xe12a: case 0xe132: case 0xe154: case 0xe164:
    case 0xe186: case 0xe196: case 0xe19c: case 0xe1b8: return branch(!zero);
    case 0xe128: case 0xe152: case 0xe162: case 0xe184: case 0xe194: case 0xe1b6:
        return change(2,1,true,16);
    case 0xe12c: return compare_local();
    case 0xe134: case 0xe13a: case 0xe140: case 0xe14a: case 0xe156: case 0xe16c:
    case 0xe178: case 0xe188: case 0xe19e: case 0xe1aa: case 0xe1be:
    case 0xe1ca: case 0xe1dc: return request();
    case 0xe146: case 0xe15c: case 0xe17e: case 0xe18e: case 0xe1b0: case 0xe1d2: return increment(1);
    case 0xe166: case 0xe198: return pending();
    case 0xe16a: return branch(zero);
    case 0xe172: return increment(4);
    case 0xe1a4: return increment(2);
    case 0xe1ba: return store_byte(r.a[0],literal());
    case 0xe1c4: case 0xe1d6: return record_byte();

    // Count the fallen before restoring everyone's health. That count
    // determines whether to include the extra line of dialogue.
    case 0xe1e4: case 0xe29e: return test(d[2]);
    case 0xe1e6: case 0xe1ec: case 0xe218: case 0xe238: case 0xe24a: case 0xe250:
    case 0xe26e: case 0xe2a0: case 0xe2a6: return branch(!zero);
    case 0xe1ea: case 0xe236: case 0xe248: case 0xe26c: case 0xe2a4: return change(2,1,true,16);
    case 0xe1ee: case 0xe1f4: case 0xe1fa: case 0xe22a: case 0xe252: case 0xe258:
    case 0xe25e: case 0xe264: case 0xe270: case 0xe276: case 0xe27c: case 0xe28c:
    case 0xe296: case 0xe2b2: case 0xe2b8: case 0xe2c8: case 0xe2ce:
    case 0xe2d4: case 0xe2da: return request();
    case 0xe200: return local_point(1);
    case 0xe204: return word_to(0);
    case 0xe208: return local_point(2);
    case 0xe20c: return move(3,0,32);
    case 0xe20e: return move(1,take(1,2));
    case 0xe210: return move(2,d[1]);
    case 0xe212: return logical_shift(1,6);
    case 0xe214: return test(load(indexed(2,1),2));
    case 0xe21a: return change(3,1,false,16);
    case 0xe21c: return indexed_word(load(indexed(2,1),2),2,1,true);
    case 0xe222: return repeat(0);
    case 0xe226: return test(d[3]);
    case 0xe228: return branch(zero);
    case 0xe230: case 0xe242: case 0xe282: case 0xe292: case 0xe2be: return increment(1);
    case 0xe23a: return notice();
    case 0xe24c: return pending();
    case 0xe2a8: return move(0,literal(),8);

    // Assemble the rest of the cast for the last scene. Match against
    // the four old slots before appending any unused party number.
    case 0xe2e2: return test(d[2]);
    case 0xe2e4: case 0xe308: case 0xe318: case 0xe33c: case 0xe34c:
    case 0xe358: case 0xe36c: case 0xe37c: return branch(!zero);
    case 0xe2e8: case 0xe306: case 0xe316: case 0xe33a: case 0xe34a:
    case 0xe36a: case 0xe37a: case 0xe398: return change(2,1,true,16);
    case 0xe2ea: case 0xe39a: return relative(!zero);
    case 0xe2ee: case 0xe2f4: case 0xe2fa: case 0xe30a: case 0xe31a: case 0xe326:
    case 0xe33e: case 0xe34e: case 0xe35a: case 0xe36e: case 0xe37e: case 0xe39e:
    case 0xe404: case 0xe42c: case 0xe436: return request();
    case 0xe300: case 0xe310: case 0xe334: case 0xe344: case 0xe364: case 0xe374:
    case 0xe392: case 0xe3a4: case 0xe458: return increment(1);
    case 0xe320: case 0xe354: case 0xe384: return pending();
    case 0xe324: case 0xe388: return branch(zero);
    case 0xe32c: case 0xe38a: return notice();
    case 0xe360: return increment(2);
    case 0xe3a8: case 0xe3cc: return local_point(0);
    case 0xe3ac: return cursor(1,r.a[0]);
    case 0xe3ae: return word_to(0);
    case 0xe3b2: return move(1,d[0]);
    case 0xe3b4: case 0xe3c0: return change(1,1,false,16);
    case 0xe3b6: return add(1,d[1]);
    case 0xe3b8: return offset(1,d[1]);
    case 0xe3ba: return move(1,2,32);
    case 0xe3bc: case 0xe3d4: return move(0,5,32);
    case 0xe3c2: case 0xe400: return repeat(0);
    case 0xe3c6: return point(1);
    case 0xe3d0: return move(1,literal());
    case 0xe3d6: return write_word(0,literal());
    case 0xe3da: return field_literal(4);
    case 0xe3e2: return write_field(d[1],0,false,2);
    case 0xe3e6: case 0xe3f4: return field_literal(2);
    case 0xe3ec: case 0xe3f0: return write_field(take(1,2),0,true,2);
    case 0xe3fa: return change(1,8,false,16);
    case 0xe3fc: return offset(0,literal());
    case 0xe40e: return point(6);
    case 0xe414: case 0xe418: case 0xe41c: case 0xe420: case 0xe424: case 0xe428:
        return write_word(6,literal());
    case 0xe432: return write_word(6,load(address(),2));
    case 0xe43e: return compare(d[1],load(r.a[0],2),16);
    case 0xe440: case 0xe446: case 0xe44c: case 0xe452: return branch(zero);
    case 0xe442: case 0xe448: case 0xe44e: return compare(d[1],load(field(0),2),16);
    case 0xe454: return append(1,d[1],2);
    case 0xe45c: return record_byte();

    // Each of the six views shares the countdown. Only the last
    // comes back from that countdown to change the mode.
    case 0xe47c: case 0xe482: case 0xe492: case 0xe49c: case 0xe4b4:
    case 0xe4c0: case 0xe4cc: case 0xe4d8: return request();
    case 0xe488: case 0xe4ba: case 0xe4c6: case 0xe4d2: case 0xe4de:
    case 0xe4e4: return move(1,literal());
    case 0xe48c: return change(2,1,true,16);
    case 0xe48e: return relative(!zero);
    case 0xe498: return publish(d[1],2);
    case 0xe4a2: case 0xe4ae: return increment(1);
    case 0xe4a8: return increment(-1);
    case 0xe4ac: case 0xe4ee: return branch(!zero);
    case 0xe4ea: return pending();
    case 0xe4f0: return record_byte();
    default: throw std::logic_error("Unknown story step");
    }
}
} // namespace psii::timing
