// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
Step Display::cell(unsigned index) {
    // A zero-extended byte selects a cell in one of four rows of
    // seventeen. A transient left move from zero wraps to byte 255.
    // With this small dividend the only variable part of the unsigned
    // division cost is the set quotient bits above the lowest bit.
    const U width=literal(),pos=r.d[index];
    if(!width || pos>255) throw std::logic_error("Invalid name grid position");
    const U row=pos/width;
    clocks(132-2*std::popcount(row>>1));
    flags(row,16);
    r.d[index]=(pos%width)<<16|row;
    return next();
}

Step Display::naming() {
    auto& d=r.d;
    const bool zero=r.sr&Zero,negative=r.sr&Negative,borrow=r.sr&Carry;
    switch(r.pc) {
    // The list cursor, keyboard cursor and insertion point are separate
    // objects. Only the active pair read the current menu selection.
    case 0x14ee: case 0x15b0: case 0x15d6: case 0x1780: return move(0,load(field(0),2));
    case 0x14f2: case 0x15da: case 0x1784: return behavior_index();
    case 0x14f4: case 0x15dc: case 0x1786: return dispatch_offset(d[0],true);
    case 0x14fa: case 0x14fe: case 0x15e2: case 0x15e6: case 0x178c: case 0x1790: return relative();
    case 0x1502: return write_field(load(field(0),2),0,true,2);
    case 0x1508: case 0x1576: case 0x159a: case 0x1662: return move(1,0,32);
    case 0x150a: case 0x1578: case 0x1588: case 0x1664: return move(1,load(field(0),1),8);
    case 0x150e: return logical_shift(1,4,false,8);
    case 0x1510: case 0x15a2: return add(1,load(field(0),2));
    case 0x1514: case 0x15a6: case 0x1712: case 0x171e: return write_field(d[1],0,false,2);
    case 0x1518: case 0x155a: case 0x15f6: case 0x163e: case 0x17a0: case 0x17e0:
        return field_literal(1);
    case 0x151e: case 0x152c: case 0x1568: case 0x15aa: case 0x15ea: case 0x15f0:
    case 0x15fc: case 0x160a: case 0x1610: case 0x1616: case 0x161c: case 0x164c:
    case 0x172a: case 0x1736: case 0x173c: case 0x1794: case 0x179a: case 0x17a6:
    case 0x17b4: case 0x17ba: case 0x17c0: case 0x17ee: return field_literal(2);
    case 0x1524: case 0x1602: case 0x17ac: return field_literal(4);
    case 0x1532: return publish(literal(),2);
    case 0x1538: case 0x1544: case 0x1622: case 0x17c6: return test(load(address(),2));
    case 0x153c: case 0x1548: case 0x1626: case 0x16b8:
    case 0x16d6: case 0x16f0: case 0x17ca: return branch(!zero);
    case 0x153e: case 0x154a: case 0x1628: case 0x162e:
    case 0x17cc: case 0x17d2: case 0x17fa: return move(0,load(address(),2));
    case 0x1542: case 0x1558: case 0x162c: case 0x163c: case 0x165e:
    case 0x16a4: case 0x16c6: case 0x17d0: case 0x17de: return branch(zero);
    case 0x154e: case 0x1632: return change(0,1,true,16);
    case 0x1550: case 0x1634: case 0x17d6: return logical_shift(0,6);
    case 0x1552: case 0x1636: case 0x17d8: case 0x1800: return change(0,literal(),false,16);
    case 0x1556: case 0x163a: case 0x17dc:
        sum(r.a[0],std::int16_t(d[0]),32,true,true);
        next(true);
        clocks(2);
        return {};
    case 0x1562: case 0x15c2: case 0x15ce: case 0x1646: case 0x174c:
    case 0x175a: case 0x1768: case 0x1776: case 0x17e8: return adjust_word(field(0));
    case 0x1566: case 0x1586: case 0x164a: case 0x167a: case 0x17ec: return branch(!negative);
    case 0x156e: case 0x1652: case 0x17f4: return object_flag(Bit::Toggle);

    // Newly pressed directions take precedence. Holding a direction
    // uses a separate delay before repeating in the same order.
    case 0x1574: return move(2,16,32);
    case 0x157c: case 0x15ba: case 0x166e: case 0x1744: return move(0,load(address(),1),8);
    case 0x1580: case 0x158e: case 0x15be: case 0x15ca: case 0x1672: case 0x1682:
    case 0x1696: case 0x16ac: case 0x1748: case 0x1756: case 0x1764:
    case 0x1772: return logical_shift(0,1,true,8);
    case 0x1582: case 0x1590: case 0x15c0: case 0x15cc: case 0x1674: case 0x1684:
    case 0x1698: case 0x174a: case 0x1758: case 0x1766: case 0x1774: return branch(!borrow);
    case 0x1584: case 0x169a: return change(1,1,true);
    case 0x158c: case 0x1680: case 0x1694: case 0x16aa: case 0x16e4: case 0x16f6: return branch(true);
    case 0x1592: case 0x16b2: return change(1,1);
    case 0x1594: return compare(d[1],load(field(0),1));
    case 0x1598: return branch(borrow || zero);
    case 0x159c: case 0x16f8: return write_field(d[1],0);
    case 0x15a0: return product(1,d[2]);
    case 0x15b4: return publish(d[0],2);
    case 0x15c6: case 0x15d2: return branch(negative);

    // Grid navigation wraps across rows and columns. Skip unused
    // symbols in the direction selected by the cartridge.
    case 0x1658: return local_flag();
    case 0x1668: return move(2,d[1],32);
    case 0x166a: return cell(2);
    case 0x1676: case 0x1690: case 0x16ba: case 0x16c8: return change(1,literal(),true);
    case 0x167c: case 0x1686: case 0x16a6: return change(1,literal());
    case 0x168a: case 0x16b4: case 0x16dc: return compare(d[1],literal());
    case 0x168e: case 0x16e0: case 0x1734: return branch(borrow);
    case 0x169c: case 0x16be: return move(3,d[1],32);
    case 0x169e: case 0x16c0: return cell(3);
    case 0x16a2: case 0x16c4: return compare(d[3],d[2],16);
    case 0x16ae: return relative(!borrow);
    case 0x16cc: case 0x16e6: case 0x1722: return point(1);
    case 0x16d2: case 0x16ec: return offset(1,d[1]);
    case 0x16d4: case 0x16ee: return test(load(r.a[1],1),8);
    case 0x16d8: return quick_advance(1,1);
    case 0x16da: return change(1,1,false,16);
    case 0x16e2: return move(1,51,32);
    case 0x16f2: return quick_advance(1,U(-1));
    case 0x16f4: return change(1,1,true,16);
    case 0x16fc: return publish(d[1],2);
    case 0x1700: return move(0,d[1]);
    case 0x1702: return cell(1);
    case 0x1706: case 0x1718: return logical_shift(1,3);
    case 0x1708: return move(2,d[1]);
    case 0x170a: return logical_shift(1,1);
    case 0x170c: return add(1,d[2]);
    case 0x170e: case 0x171a: return change(1,literal(),false,16);
    case 0x1716: return swap(1);
    case 0x1728: return offset(1,d[0]);
    case 0x1730: {
        B value=literal();
        return compare(load(r.a[1],1),value);
    }
    case 0x1750: case 0x175e: case 0x176c: case 0x177a: return relative(negative);
    case 0x17fe: return logical_shift(0,3);
    case 0x1804: return write_field(d[0],0,false,2);
    case 0x14f8: case 0x1560: case 0x15b8: case 0x15c8: case 0x15d4: case 0x15e0:
    case 0x1644: case 0x1660: case 0x1742: case 0x1754: case 0x1762: case 0x1770:
    case 0x177e: case 0x178a: case 0x17e6: case 0x1808: return finish();
    default: throw std::logic_error("Unknown name cursor continuation");
    }
}
} // namespace psii::timing
