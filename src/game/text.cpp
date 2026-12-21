// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
// Consume a key only when the previous message is clear. The high byte
// selects a block, the low byte counts lengths from the start of it.
Step Display::text() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    if(r.pc>=0x11272) return text_fields();
    if(r.pc>=0x111f6 && r.pc<0x11232) return digits();
    switch(r.pc) {
    case 0x110ee: return test(load(address(),2));
    case 0x110f2: case 0x110f8: return branch(!zero);
    case 0x110f4: return move(0,load(address(),2));
    case 0x110fa: case 0x11270: return finish();
    // Four overlapping pairs. The final read includes the busy word.
    case 0x110fc: case 0x11102: case 0x11108: case 0x1110e:
        return publish(load(address(),4),4);
    case 0x11114: return move(1,d[0]);
    case 0x11116: return logical_shift(0,6,true);
    case 0x11118: return filter(0);
    case 0x1111c: return point(1);
    case 0x11122: case 0x11134: return offset(1,d[0]);
    case 0x11124: return cursor(1,load(r.a[1],4));
    case 0x11126: return cursor(2,r.a[1]);
    case 0x11128: return filter(1);
    case 0x1112c: return branch(zero);
    case 0x1112e: return change(1,1,true,16);
    case 0x11130: return move(0,0,32);
    case 0x11132: return move(0,take(2),8);
    case 0x11136: return repeat(1);
    case 0x1113a: return local_point(4);
    case 0x1113e: return local_point(2);
    case 0x11142: return publish(r.a[2],4);
    case 0x11146: case 0x11248: {
        B marker=literal();
        return compare(load(r.a[1],1),marker);
    }
    case 0x1114a: return branch(zero);
    case 0x1114c: return move(0,load(address(),2));
    case 0x11150: return compare(d[0],load(address(),2),16);
    case 0x11154: return relative(!zero);

    // Read one token. Names use four cells, techniques five and
    // items or opponents ten. Each call rejoins the reader.
    case 0x11158: return move(0,take(1),8);
    case 0x1115a: case 0x1117c: case 0x11194: case 0x111b0:
    case 0x111ce: case 0x111ee: case 0x11232: case 0x11240: case 0x1125c:
        return compare(d[0],literal());
    case 0x111f2: return relative(!zero);
    case 0x1115e: case 0x11180: case 0x11198: case 0x111b4:
    case 0x111d2: case 0x11236: case 0x11244:
        return branch(!zero);
    case 0x11160: case 0x11182: return local_point(3);
    case 0x11164: case 0x11186: case 0x111a0: return move(1,load(address(),2));
    case 0x11168: return compare(d[1],literal(),16);
    case 0x1116c: return branch(r.sr&Carry);
    // An indirect name consumes the next nonzero party slot.
    case 0x1116e: return move(1,take(4,2));
    case 0x11170: return branch(zero);
    case 0x11172: case 0x1118a: return logical_shift(1,2);
    case 0x11174: case 0x1118c: case 0x111a8: case 0x111c6: case 0x111e4:
        return offset(3,d[1]);
    case 0x11176: case 0x1118e: case 0x111aa: case 0x111c8: case 0x111e6:
        return call();
    case 0x1117a: case 0x11192: case 0x111ae: case 0x111cc: return branch(true);
    case 0x111ea: case 0x1123c: case 0x11258: case 0x11264: return relative();
    case 0x1119a: case 0x111b6: case 0x111d4: return point(3);
    case 0x111a4: return product(1,literal());
    case 0x111bc: case 0x111da: return move(1,load(address(),1),8);
    case 0x111c0: case 0x111de: return filter(1);
    case 0x111c4: return logical_shift(1,3);
    case 0x111e2: return logical_shift(1,4);

    // Duplicate a line break. A page change can add an extra pair
    // unless the next token suppresses it. Keep the terminator too.
    case 0x11238: case 0x1123a: case 0x11246: case 0x11262: case 0x11268:
        return append(2,d[0],1);
    case 0x1124c: return relative(zero);
    case 0x11250: case 0x11254: return append(2,literal(),1);
    case 0x11260: return branch(!(r.sr&Carry));
    case 0x1126a: return publish(literal(),2);
    default: throw std::logic_error("Unknown message continuation");
    }
}

// Repeated subtraction costs time for every digit. Only the panel
// forms pad the unused places. All forms keep the units place.
Step Display::digits() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    case 0x111f6: return move(0,load(address(),4),32);
    case 0x111fa: return point(3);
    case 0x11200: return move(1,5,32);
    case 0x11350: case 0x1135a: case 0x11364: case 0x113a6: case 0x113b0: return point(2);
    case 0x11356: return move(1,3,32);
    case 0x11360: return move(1,2,32);
    case 0x1136a: return move(1,1,32);
    case 0x113ac: return move(1,7,32);
    case 0x113b6: return move(1,6,32);
    case 0x11358: case 0x11362: case 0x113ae: return branch(true);
    case 0x11202: case 0x1136c: case 0x113b8: return move(4,0,32);
    case 0x11204: case 0x1136e: case 0x113ba: return test(d[1],8);
    case 0x11206: case 0x11370: case 0x113bc:
    case 0x1121c: case 0x11386: case 0x113d2: return branch(!zero);
    case 0x11208: case 0x11222: case 0x11372: case 0x1138c:
    case 0x113be: case 0x113d8: return move(4,literal(),8);
    case 0x1120c: case 0x11376: case 0x113c2: return move(2,0,32);
    case 0x1120e: return move(3,take(3,4),32);
    case 0x11378: case 0x113c4: return move(3,take(2,4),32);
    case 0x11210: case 0x113c6: {
        next(true);
        U remaining=sum(d[0],d[3],32,true);
        clocks(4);
        d[0]=remaining;
        return {};
    }
    case 0x1137a: return change(0,d[3],true,16);
    case 0x11212: case 0x1137c: case 0x113c8: return branch(r.sr&Carry);
    case 0x11214: case 0x11226: case 0x1137e: case 0x113ca: return change(2,1);
    case 0x11216: case 0x11380: case 0x113cc: return branch(true);
    case 0x11218: case 0x113ce: return add(0,d[3],32);
    case 0x11382: return add(0,d[3]);
    case 0x1121a: case 0x11384: case 0x113d0: return test(d[4],8);
    case 0x1121e: case 0x11388: case 0x113d4: return test(d[2]);
    case 0x11220: case 0x1138a: case 0x113d6: return branch(zero);
    case 0x11228: return append(2,d[2],1);
    case 0x11390: case 0x113dc: return change(2,literal());
    case 0x11394: case 0x113e0: return append(1,d[2],1);
    case 0x1139c: case 0x113e8: return append(1,literal(),1);
    case 0x1122a: case 0x11396: case 0x113a0: case 0x113e2: case 0x113ec: return repeat(1);
    case 0x1122e: return relative();
    case 0x1139a: case 0x113a4: case 0x113e6: case 0x113f0: return finish();
    default: throw std::logic_error("Unknown number continuation");
    }
}

Step Display::text_fields() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    if(r.pc>=0x11350 && r.pc<0x116a4) return digits();
    // Three entry points share the end of this bounded copy. Each
    // character has its own read, branch and optional write.
    if(r.pc>=0x11272 && r.pc<0x112c2) {
        switch((r.pc-0x11272)%8) {
        case 0: {
            B end=literal();
            return compare(load(r.a[3],1),end);
        }
        case 4: return branch(zero);
        case 6: return append(2,take(3),1);
        }
    }
    switch(r.pc) {
    case 0x112c2: case 0x112d4: case 0x11328: case 0x1134e: case 0x116b8: return finish();
    // Expand the two learned technique lists for each party record.
    case 0x112c4: return local_point(1);
    case 0x112c8: return move(2,0,32);
    case 0x112ca: case 0x112ec: return local_call();
    case 0x112cc: return change(2,1,false,16);
    case 0x112ce: return compare(d[2],literal(),16);
    case 0x112d2: return branch(!zero);
    case 0x112d6: return local_point(0);
    case 0x112da: case 0x112fc: return move(1,d[2]);
    case 0x112dc: return logical_shift(1,6);
    case 0x112de: return offset(0,d[1]);
    case 0x112e0: case 0x112f0: return move(0,load(r.a[0],1),8);
    case 0x112e2: case 0x112f2: return filter(0);
    case 0x112e6: case 0x112f6: return point(2);
    case 0x112ee: return quick_advance(0,U(-1));
    case 0x112fe: return logical_shift(1,5);
    case 0x11300: return offset(2,d[1]);
    case 0x11302: return move(1,d[0]);
    case 0x11304: return change(1,1,true,16);
    case 0x11306: case 0x1131e: return branch(r.sr&Carry);
    case 0x11308: return append(1,take(2),1);
    case 0x1130a: case 0x11324: return repeat(1);
    case 0x1130e: return flag(r.a[0],literal());
    case 0x11312: return branch(zero);
    case 0x11314: return cursor(3,r.a[1]);
    case 0x11316: {
        B value=literal();
        flags(value,8);
        prepare_write();
        r.output=value;
        return replace_byte(--r.a[3],value);
    }
    case 0x1131a: return move(1,15,32);
    case 0x1131c: return change(1,d[0],true,16);
    case 0x11320: return append(1,literal(),1);

    // Set up the window object belonging to the current panel.
    case 0x1132a: return local_point(0);
    case 0x1132e: return move(3,load(address(),2));
    case 0x11332: return change(3,1,true,16);
    case 0x11334: return logical_shift(3,6);
    case 0x11336: return offset(0,d[3]);
    case 0x11338: return write_word(0,literal());
    case 0x1133c: return field_literal(2);
    case 0x11342: return write_field(d[0],0,false,2);
    case 0x11346: return write_field(d[1],0,false,2);
    case 0x1134a: return write_field(d[2],0,false,2);

    // Initialize the shared work area from the player's cartridge.
    case 0x116a4: return point(1);
    case 0x116aa: return local_point(2);
    case 0x116ae: return move(0,literal());
    case 0x116b2: return copy_pair(1,2);
    case 0x116b4: return repeat(0);
    default: throw std::logic_error("Unknown text field continuation");
    }
}
} // namespace psii::timing
