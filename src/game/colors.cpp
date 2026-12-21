// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
Step Display::fade() {
    auto& d=r.d;
    const bool zero=r.sr&Zero,borrow=r.sr&Carry;
    switch(r.pc) {
    // Fades from black or white initialize the current colors first.
    // A second entry at $61F4 reuses the caller's partial range.
    case 0x61ec: case 0x6268: case 0x62cc: case 0x634e: return publish(immediate(),4);
    case 0x61f4: case 0x6220: case 0x6286:
    case 0x62d4: case 0x6302: case 0x636c: return local_point(0);
    case 0x6224: case 0x6306: return local_point(1);
    case 0x61f8: case 0x6228: case 0x6230: case 0x628a: case 0x6290:
    case 0x62d8: case 0x630a: case 0x6312: case 0x6370: case 0x6376:
        return move(0,load(address(),2));
    case 0x61fc: case 0x622c: case 0x628e:
    case 0x62dc: case 0x630e: case 0x6374: return offset(0,d[0]);
    case 0x622e: case 0x6310: return offset(1,d[0]);
    case 0x61fe: return move(0,0,32);
    case 0x62de: return move(0,literal());
    case 0x6200: case 0x62e2: return move(1,load(address(),2));
    case 0x6204: case 0x62e6: return append(0,d[0],2);
    case 0x6206: case 0x62e8: return repeat(1);

    // Each of the 21 passes requests the screen update and waits
    // before adjusting a component of each selected color.
    case 0x620a: case 0x6270: case 0x62ec: case 0x6356: return move(4,literal());
    case 0x620e: case 0x6274: case 0x62f0: case 0x635a: return publish(literal(),1);
    case 0x6214: case 0x627a: case 0x62f6: case 0x6360: return call();
    case 0x6218: case 0x627e: case 0x62fa: case 0x6364:
    case 0x6234: case 0x6294: case 0x6316: case 0x637a: return local_call();
    case 0x621a: case 0x6280: case 0x62fc: case 0x6366: return repeat(4);
    case 0x6236: case 0x6296: case 0x6318: case 0x637c: return repeat(0);

    // From either extreme, approach the target in blue, green, red
    // order. Do not cross the target or borrow from another component.
    case 0x623c: case 0x631e: return move(2,take(1,2));
    case 0x623e: case 0x6320: return move(3,load(r.a[0],2));
    case 0x6240: case 0x6322: return compare(d[3],d[2],16);
    case 0x6244: case 0x6252: case 0x6326: case 0x6336: return move(1,d[3]);
    case 0x6246: case 0x6254: return change(1,literal(),false,16);
    case 0x6328: case 0x6338: return change(1,literal(),true,16);
    case 0x624a: case 0x6258: case 0x632e: case 0x633e: return compare(d[1],d[2],16);
    case 0x624c: case 0x625a: return branch(!zero && !borrow);
    case 0x632c: case 0x6330: case 0x633c: case 0x6340: return branch(borrow);
    case 0x624e: case 0x625c: case 0x6332: case 0x6342: return append(0,d[1],2);

    // To black or white, test red first, then green and blue.
    case 0x629c: case 0x6382: return move(2,load(r.a[0],2));
    case 0x6384: return compare(d[2],literal(),16);
    case 0x62a0: case 0x62ac: case 0x62ba:
    case 0x638a: case 0x639a: case 0x63ac: return move(1,d[2]);
    case 0x62a2: case 0x62ae: case 0x62bc:
    case 0x638c: case 0x639c: case 0x63ae: return filter(1);
    case 0x6390: case 0x63a0: case 0x63b2: return compare(d[1],literal(),16);
    case 0x6242: case 0x629e: case 0x62a6: case 0x62b2: case 0x62c0: case 0x6324:
    case 0x6388: case 0x6394: case 0x63a4: case 0x63b6: return branch(zero);
    case 0x6260: case 0x6396: return change_color(false,true);
    case 0x62a8: case 0x6346: return change_color(true,true);
    case 0x62b4: case 0x62c2: return change_color(true,false);
    case 0x63a6: case 0x63b8: return change_color(false,false);
    case 0x6264: case 0x62c8: case 0x634a: case 0x63be: return quick_advance(0,2);

    case 0x621e: case 0x623a: case 0x6250: case 0x625e: case 0x6262: case 0x6266:
    case 0x6284: case 0x629a: case 0x62aa: case 0x62b8: case 0x62c6: case 0x62ca:
    case 0x6300: case 0x631c: case 0x6334: case 0x6344: case 0x6348: case 0x634c:
    case 0x636a: case 0x6380: case 0x6398: case 0x63aa: case 0x63bc: case 0x63c0:
        return finish();
    default: throw std::logic_error("Unknown color transition");
    }
}
Step Display::cycle() {
    // Choose a scene-specific animation. Most use the same countdown
    // and phase, but each selects its own spacing and palette entries.
    auto& d=r.d;
    const bool zero=r.sr&Zero,borrow=r.sr&Carry,negative=r.sr&Negative;
    switch(r.pc) {
    case 0x63c2: case 0x643c: case 0x651c: case 0x6556: case 0x6598:
    case 0x670a: case 0x6762: case 0x67c6: case 0x6804: case 0x6ae0: return increment(-1);
    case 0x63c6: case 0x6440: case 0x6520: case 0x655a: case 0x659c:
    case 0x670e: case 0x6766: case 0x67ca: case 0x6ae4: return branch(!negative);
    case 0x6808: return relative(!negative);
    case 0x63c8: case 0x6442: case 0x6522: case 0x655c: case 0x659e:
    case 0x6710: case 0x672c: case 0x6738: case 0x6768: case 0x67cc: case 0x67e6:
    case 0x680c: case 0x6854: case 0x6880: case 0x6886: case 0x68b8: case 0x68f2:
    case 0x68f8: case 0x6928: case 0x6ae6: case 0x6af4: return publish(literal(),2);
    case 0x63ce: case 0x6430: case 0x6448: case 0x6528: case 0x6562: case 0x65ba:
    case 0x66f6: case 0x6716: case 0x676e: case 0x67b8: case 0x67d2: case 0x6872:
    case 0x68ae: case 0x68e2: case 0x691e: case 0x6aec: return move(0,load(address(),2));
    case 0x63d2: case 0x6af0: return branch(negative);
    case 0x63d4: case 0x68b2: case 0x6922: return increment(-2);
    case 0x644e: case 0x652c: case 0x6566: case 0x65a8: case 0x671a: case 0x6772:
    case 0x67d6: return increment(1);
    case 0x65be: case 0x681e: case 0x6876: case 0x68e6: return increment(2);
    case 0x6afa: return increment(-8);

    case 0x6434: case 0x650e: case 0x6548: case 0x6586: case 0x66fa: case 0x6732:
    case 0x6754: case 0x67e0: case 0x687a: return compare(d[0],literal(),16);
    case 0x6466: case 0x649c: case 0x6514: case 0x654e: case 0x658e: case 0x6702:
    case 0x675a: case 0x6812: case 0x68ea: return compare_local();
    case 0x6438: case 0x658a: case 0x66fe: case 0x67bc: case 0x6800: return relative(!zero);
    case 0x646c: case 0x6496: case 0x64c0: case 0x6512: case 0x654c: case 0x6554:
    case 0x6724: case 0x6758: case 0x67c4: case 0x67e4: case 0x6852: case 0x6870:
    case 0x687e: case 0x68e0: case 0x68f0: case 0x6af2: return branch(!zero);
    case 0x64a2: case 0x64aa: case 0x653a: case 0x65b8: case 0x6818:
    case 0x6834: return branch(zero);
    case 0x6868: return relative(zero);
    case 0x651a: case 0x6708: case 0x6736: case 0x68b6: case 0x6926: return branch(!borrow);
    case 0x6594: return relative(borrow);
    case 0x6760: return branch(borrow);
    case 0x644c: case 0x671e: case 0x67da: return move(1,d[0]);
    case 0x6476: case 0x64ac: case 0x64e8: case 0x6822: case 0x6846: return move(0,d[1]);
    case 0x6452: case 0x6478: case 0x6492: case 0x64ae: case 0x64ea: case 0x6536:
    case 0x656a: case 0x65c2: case 0x6720: case 0x673e: case 0x6776: case 0x67dc:
    case 0x6826: case 0x685a: case 0x688c: case 0x68be: case 0x68fe: case 0x692e:
        return filter(0);
    case 0x647c: case 0x6742: case 0x67ee: return logical_shift(0,1);
    case 0x6456: return logical_shift(0,2);
    case 0x677a: case 0x6890: case 0x6b5e: case 0x6b7a: return logical_shift(0,3);
    case 0x64ee: case 0x656e: case 0x6902: return product(0,literal());

    // Some scenes combine a sliding group with individual blinking
    // colors or a sound request on a particular turn of the cycle.
    case 0x63d8: case 0x6458: case 0x647e: case 0x64b2: case 0x64ca: case 0x64f2:
    case 0x6572: case 0x65c6: case 0x6744: case 0x677c: case 0x67f0: case 0x682a:
    case 0x6836: case 0x6892: case 0x68c2: case 0x6906: case 0x6932: case 0x6afe:
        return point(0);
    case 0x63de: case 0x645e: case 0x6484: case 0x64d0: case 0x64f8: case 0x6578:
    case 0x674a: case 0x6782: case 0x683c: case 0x6898: case 0x68c8: case 0x690c:
    case 0x6938: return local_point(1);
    case 0x63e2: case 0x6b08: return offset(0,d[0]);
    case 0x63e4: case 0x63e6: case 0x63e8: case 0x63ea: case 0x63ec: return copy_pair(0,1);
    case 0x63ee: return append(1,take(0,2),2);
    case 0x6462: case 0x678a: case 0x68a8: case 0x68d8:
        return transfer_pair(load(indexed(0),4),1,false);
    case 0x646e: return offset(0,literal());
    case 0x6472: return prepend_pair(load(indexed(0),4),1);
    case 0x6488: case 0x64fc: case 0x6502: return append(1,load(indexed(0),2),2);
    case 0x648c: return move(2,immediate(),32);
    case 0x6498: return swap(2);
    case 0x649a: return port_address(d[2],1);
    case 0x64a6: return test(load(address(),1),8);
    case 0x64b8: return move(0,load(indexed(0),1),8);
    case 0x64bc: return compare(d[0],literal());
    case 0x64c2: return move(0,0,32);
    case 0x64c4: case 0x6726: return publish(literal(),1);
    case 0x64d4: case 0x64d8: case 0x64dc: case 0x64e0: case 0x657c: case 0x6786:
    case 0x689c: case 0x68a0: case 0x68a4: case 0x68cc: case 0x68d0: case 0x68d4:
    case 0x6910: case 0x6914: case 0x6918: case 0x693c: case 0x6940: case 0x6944:
        return transfer_pair(load(indexed(0),4),1,true);
    case 0x64e4: case 0x6508: case 0x6580: case 0x674e: return write_word(1,load(indexed(0),2));
    case 0x6500: return quick_advance(1,8);
    case 0x6506: return quick_advance(1,2);
    case 0x6530: case 0x653c: return move(1,immediate(),32);
    case 0x6542: return publish(d[1],4);
    case 0x65a4: case 0x681a: return move(1,load(address(),2));
    case 0x65ac: return call();
    case 0x65b0: return move(2,literal());
    case 0x65b4: case 0x6830: case 0x6864: case 0x686c: case 0x68dc: return test(load(address(),2));
    case 0x65cc: return move(2,load(indexed(0),2));
    case 0x65d0: return publish(d[2],2);
    case 0x67c2: case 0x67fe: return change(0,1,true,16);
    case 0x67f6: return publish(load(indexed(0),2),2);
    case 0x6824: return change(0,2,true,16);
    case 0x6840: return indexed_word(literal(),1,0);
    case 0x6848: return move(2,d[1]);
    case 0x684a: return filter(2);
    case 0x684e: return compare(d[2],literal(),16);
    case 0x685e: return indexed_word(load(indexed(0,2),2),1,0,true);
    case 0x6b04: return local_point(2);
    case 0x6b0a: case 0x6b0c: return copy_pair(0,2);

    // Load the named group into the current or target palette.
    case 0x6b58: case 0x6b74: return point(1);
    case 0x6b60: case 0x6b7c: return offset(1,d[0]);
    case 0x6b62: case 0x6b7e: return cursor(2,take(1,4));
    case 0x6b64: case 0x6b80: return cursor(3,std::int16_t(take(1,2)));
    case 0x6b66: return offset(3,literal());
    case 0x6b6a: case 0x6b82: return move(7,take(1,2));
    case 0x6b6c: case 0x6b84: return copy_pair(2,3);
    case 0x6b6e: case 0x6b86: return repeat(7);
    case 0x63f0: case 0x64a4: case 0x650c: case 0x6546: case 0x6584: case 0x65d4:
    case 0x65d6: case 0x6752: case 0x678e: case 0x67c0: case 0x67ec: case 0x67fc:
    case 0x68ac: case 0x691c: case 0x6948: case 0x694a: case 0x6b0e: case 0x6b72:
    case 0x6b8a: return finish();
    default: throw std::logic_error("Unknown scene color cycle");
    }
}

Step Display::map_tiles() {
    // Two map animations. The first alternates banks directly. The
    // second uses a four-step sequence and writes twice as many tiles.
    auto& d=r.d;
    switch(r.pc) {
    case 0x118f4: return local_point(1);
    case 0x118f8: return local_point(2);
    case 0x118fc: return point(3);
    case 0x11902: return move(0,load(address(),2));
    case 0x11906: case 0x1193a: return branch(!(r.sr&Zero));
    case 0x11908: case 0x1193c: return adjust_word(r.a[2]);
    case 0x1190a: case 0x1193e: return branch(!(r.sr&Negative));
    case 0x1190c: case 0x11940: return write_word(2,literal());
    case 0x11910: case 0x11944: return move(1,load(r.a[1],2));
    case 0x11912: case 0x11946: return adjust_word(r.a[1],false);
    case 0x11914: case 0x11948: return filter(1);
    case 0x11918: case 0x11956: return logical_shift(1,8);
    case 0x1191a: case 0x1194c: case 0x11958: return point(0);
    case 0x11920: case 0x1195e: return offset(0,d[1]);
    case 0x11922: case 0x11960: return send(immediate(),4);
    case 0x1192c: return move(0,63,32);
    case 0x1192e: case 0x1196e: return copy_to_port(0,3);
    case 0x11930: case 0x11970: return repeat(0);
    case 0x11936: return compare(d[0],literal(),16);
    case 0x11952: return move(1,load(indexed(0,1),1),8);
    case 0x1196a: return move(0,literal());
    case 0x11934: case 0x11974: case 0x11976: return finish();
    default: throw std::logic_error("Unknown map animation");
    }
}
} // namespace psii::timing
