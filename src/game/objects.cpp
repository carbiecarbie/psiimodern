// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
Step Display::perspective() {
    // Rejected depths have already cleared the object. The remaining
    // signed division cannot overflow: |height| <= 32768, depth >= 1024.
    const int divisor=std::int16_t(load(field(0),2));
    const auto scaled=std::int32_t(r.d[0]);
    if(divisor<1024 || divisor>=16384 || scaled < -33554432 || scaled>33553408)
        throw std::logic_error("Invalid object projection");
    int row=scaled/divisor;
    // The division takes two extra clocks for each clear quotient
    // bit above bit zero. Sign handling adds six clocks for negatives.
    clocks(146+(scaled<0?6:0)-2*std::popcount(unsigned(std::abs(row))>>1));
    flags(row,16);
    r.d[0]=(U(scaled%divisor)<<16)|W(row);
    return next();
}

Step Display::objects() {
    auto& d=r.d;
    const bool zero=r.sr&Zero,negative=r.sr&Negative,borrow=r.sr&Carry;
    if(r.pc>=0x682) return relative(true,Exit::Tail);
    if(r.pc>=0x4ca) return sprites();
    switch(r.pc) {
    // Scan all 64 work records, even empty ones. A behavior can
    // delete itself, hide, or change its projection before sorting.
    case 0x304: return local_point(0);
    case 0x308: return move(7,literal());
    case 0x30c: return local_call();
    case 0x30e: return offset(0,literal());
    case 0x312: return repeat(7);
    case 0x318: return move(0,load(r.a[0],2));
    case 0x31a: case 0x340: return relative(zero);
    case 0x31e: return point(1);
    case 0x324:
        if(!W(d[0]) || W(d[0])>region(0x326)->slots) throw std::logic_error("Invalid object type");
        return logical_shift(0,2);
    case 0x326:
        if(r.a[1]!=0x67e) throw std::logic_error("Invalid object table");
        return dispatch_offset(d[0],true,r.a[1]);
    case 0x32a: case 0x33a: case 0x3a8: case 0x3ee: case 0x40e:
    case 0x428: case 0x456: case 0x484: case 0x492: return object_flag();
    case 0x330: return relative(!zero);
    case 0x334: return object_flag(Bit::Clear);
    case 0x3dc: return cursor(1,r.a[0]);
    case 0x3e0: return relative(true,Exit::Tail);

    // Perspective objects accumulate fractional motion. Reject
    // extreme distances before projecting the signed vertical offset.
    case 0x344: case 0x34c: return move(0,load(field(0),4),32);
    case 0x348: case 0x350: {
        U dest=field(0);
        return write_back(dest,sum(load(dest,4),d[0],32),true);
    }
    case 0x354: case 0x372: case 0x37a: case 0x3e4: case 0x404: case 0x424:
    case 0x452: case 0x49a: return move(0,load(field(0),2));
    case 0x358: return move(1,load(field(0),2));
    case 0x35c: return add(1,d[0]);
    case 0x35e: case 0x366: return compare(d[1],literal(),16);
    case 0x362: return relative(borrow);
    case 0x36a: case 0x3a0: case 0x44a: case 0x47c: return relative(!borrow);
    case 0x36e: return write_field(d[1],0,false,2);
    case 0x376: case 0x3a4: case 0x400: case 0x420: case 0x44e:
    case 0x480: return write_field(d[0],0,false,2);
    case 0x37e: case 0x49e: return change(0,literal(),true,16);
    case 0x382: {
        const int scale=std::int16_t(literal());
        U value=std::int16_t(d[0])*scale;
        flags(value,32);
        assign(0,0);
        next(true);
        clocks(38);
        d[0]=value;
        return {};
    }
    case 0x386: return perspective();
    case 0x38a: return negate(0);
    case 0x38c: case 0x43a: case 0x468: return change(0,literal(),false,16);
    case 0x390: case 0x39c: case 0x43e: case 0x446: case 0x46c:
    case 0x478: return compare(d[0],literal(),16);
    case 0x394: case 0x442: case 0x470: return relative(borrow || zero);
    case 0x398: case 0x474: return relative(negative);
    case 0x3ae: case 0x3f4: case 0x414: case 0x42e: case 0x45c:
    case 0x48a: case 0x498: return branch(!zero);

    // Flat objects wrap around the map, then subtract the camera.
    // Screen-relative objects skip that adjustment.
    case 0x3e8: case 0x408: return add(0,load(field(0),2));
    case 0x3ec: case 0x40c: return branch(negative);
    case 0x3f6: case 0x416: case 0x430: case 0x45e: return change(0,load(address(),2),true,16);
    case 0x3fa: case 0x41a: case 0x434: case 0x462: return branch(!borrow);
    case 0x3fc: case 0x41c: case 0x436: case 0x464: return add(0,load(address(),2));

    // Each depth bucket holds seven pointers. Full buckets spill
    // forward in insertion order. The head stores a byte count.
    case 0x3b0: case 0x48c: return local_point(1);
    case 0x3b4: case 0x490: return move(0,0,32);
    case 0x3b6: return move(0,load(field(0),1),8);
    case 0x3ba: return logical_shift(0,4,false,16,true);
    case 0x4a2: return combine(0,~d[0],16);
    case 0x4a4: return filter(0);
    case 0x4a8: return logical_shift(0,2,false,16,true);
    case 0x3bc: case 0x4aa: return advance(1,d[0]);
    case 0x3be: case 0x4ac: {
        W limit=literal();
        return compare(load(r.a[1],2),limit,16);
    }
    case 0x3c2: case 0x4b0: return branch(borrow);
    case 0x3c4: case 0x4b2: return offset(1,literal());
    case 0x3c8: case 0x4b6: return branch(true);
    case 0x3ca: case 0x4b8: return write_back(r.a[1],sum(load(r.a[1],2),2,16),false);
    case 0x3cc: case 0x3de: case 0x4ba: return move(1,0,32);
    case 0x3ce: case 0x4bc: return move(1,load(r.a[1],2));
    case 0x3d0: case 0x4be: return advance(1,d[1]);
    case 0x3d2: case 0x4c0: return write_word(1,r.a[0]);
    case 0x3d4: case 0x4c2: return object_flag(Bit::Set);
    case 0x316: case 0x3da: case 0x4c8: return finish();
    default: throw std::logic_error("Unknown object update");
    }
}

Step Display::sprites() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Consume the depth lists. A positive piece count describes
    // sprites. A nonpositive header instead patches background cells.
    case 0x4ca: case 0x4d0: return publish(literal(),1);
    case 0x4d6: return local_point(1);
    case 0x4da: return publish(r.a[1],4);
    case 0x4de: return local_point(6);
    case 0x4e2: return move(7,63,32);
    case 0x4e4: return move(0,load(r.a[6],2));
    case 0x4e6: case 0x53c: case 0x5aa: return branch(zero);
    case 0x4e8: return move(6,2,32);
    case 0x4ea: return cursor(5,r.a[6]);
    case 0x4ec: return offset(5,d[6]);
    case 0x4ee: return cursor(0,std::int16_t(load(r.a[5],2)));
    case 0x4f0: return cursor(1,load(field(0),4));
    case 0x4f4: return move(0,load(field(0),2));
    case 0x4f8: return logical_shift(0,1);
    case 0x4fa: return offset(1,load(indexed(1),2));
    case 0x4fe: return test(load(r.a[1],1),8);
    case 0x500: return relative(zero);
    case 0x504: return relative(r.sr&Negative);
    case 0x508: return call();
    case 0x50c: return change(6,2,false,16);
    case 0x50e: return write_back(r.a[6],sum(load(r.a[6],2),2,16,true),false);
    case 0x510: return branch(!zero);
    case 0x512: case 0x514: return quick_advance(6,8);
    case 0x516: return repeat(7);
    case 0x51a: return cursor(0,load(address(),4));
    case 0x51e: return port_address(immediate(),0);

    // Build the linked hardware list, at most 80 pieces total.
    case 0x526: return cursor(2,load(address(),4));
    case 0x52a: return move(1,0,32);
    case 0x52c: return move(1,take(1),8);
    case 0x52e: return change(1,1,true);
    case 0x530: return move(2,load(field(0),2));
    case 0x534: return move(3,load(field(0),2));
    case 0x538: return test(load(address(),1),8);
    case 0x53e: return adjust(address(),1,true,true);
    case 0x542: case 0x554: case 0x558: case 0x560: return move(0,take(1),8);
    case 0x544: case 0x562: return move(0,std::int8_t(d[0]));
    case 0x546: return add(0,d[2]);
    case 0x548: case 0x55e: case 0x566: return append(2,d[0],2);
    case 0x54a: return append(2,take(1),1);
    case 0x54c: return adjust(address(),1,false,true);
    case 0x550: return append(2,load(address(),1),1);
    case 0x556: return logical_shift(0,8);
    case 0x55a: case 0x576: case 0x5ac: return add(0,load(field(0),2));
    case 0x564: return add(0,d[3]);
    case 0x568: return repeat(1);
    case 0x56c: return publish(r.a[2],4);

    case 0x572: case 0x5a8: return move(0,take(1,2));
    case 0x574: return move(1,take(1,2));
    case 0x57a: return change(0,literal(),true,16);
    case 0x57e: return add(1,load(field(0),2));
    case 0x582: return change(1,literal(),true,16);
    case 0x586: return filter(0);
    case 0x58a: return logical_shift(0,2,true,16,true);
    case 0x58c: return filter(1);
    case 0x590: return logical_shift(1,4,false,16,true);
    case 0x592: return add(1,d[0]);
    case 0x594: return move(2,immediate(),32);
    case 0x59a: return add(2,d[1]);
    case 0x59c: return move(3,take(1),8);
    case 0x59e: return move(3,std::int8_t(d[3]));
    case 0x5a0: return move(4,take(1),8);
    case 0x5a2: return move(4,std::int8_t(d[4]));
    case 0x5a4: return cursor(5,d[2]);
    case 0x5a6: return move(5,d[3]);
    case 0x5b0: return append(5,d[0],2);
    case 0x5b2: return repeat(5);
    case 0x5b6: return change(2,literal(),false,16);
    case 0x5ba: return repeat(4);
    case 0x5be: return relative();
    case 0x524: case 0x570: return finish();
    default: throw std::logic_error("Unknown sprite list continuation");
    }
}
} // namespace psii::timing
