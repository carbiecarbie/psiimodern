// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/music.h"

namespace psii::timing {
Step Music::modulation() {
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // A command installs a mode and a period at $B9FEA. The two tables
    // use the same mode on note starts and intervening ticks. Several
    // different slots deliberately share a handler.
    case 0xb9c34: return track_flag();
    case 0xb9c3a: return relative(!zero);
    case 0xb9c3e: case 0xb9cec: return move(5,load(field(),1),8);
    case 0xb9c42: case 0xb9cf0: return keep(5,32);
    case 0xb9c48: case 0xb9cf6: return shift(5,2);
    case 0xb9c4a: return select(W(r.d[5]),0xb9c4e,7,false);
    case 0xb9cf8: return select(W(r.d[5]),0xb9cfc,7,false);
    case 0xb9c4e: case 0xb9c52: case 0xb9c56: case 0xb9c5a: case 0xb9c5e:
    case 0xb9c62: case 0xb9c66: case 0xb9cfc: case 0xb9d00: case 0xb9d04:
    case 0xb9d08: case 0xb9d0c: case 0xb9d10: case 0xb9d14: return relative();

    // Count down or reload the period and cycle through stereo positions.
    case 0xb9c6a: return test(load(field(),1),8);
    case 0xb9c6e: case 0xb9c9c: case 0xb9d28: case 0xb9d46: return relative(!zero);
    case 0xb9c72: case 0xb9cbc: case 0xb9ccc: case 0xb9cdc: case 0xb9d4a:
        return write_field(load(field(),1),3,true);
    case 0xb9c78: case 0xb9cb2: case 0xb9d24: case 0xb9d42: return adjust(field(),1,true,true);
    case 0xb9c7c: case 0xb9d36: return move(0,load(field(),1),8);
    case 0xb9c80: return keep(0,16);
    case 0xb9c84: return point(0);
    case 0xb9c8a: return move(1,load(indexed(0),1),8);
    case 0xb9c8e: case 0xb9cc2: case 0xb9cd2: case 0xb9ce2: case 0xb9d2c: {
        bool enable=r.pc==0xb9d2c;
        B mask=literal();
        U dest=field();
        B value=load(dest,1);
        value=enable ? value|mask : value&mask;
        flags(value,8);
        prepare_write();
        r.output=value;
        return replace_byte(dest,value);
    }
    case 0xb9c94: {
        U dest=field();
        B value=load(dest,1)|r.d[1];
        flags(value,8);
        prepare_write();
        r.output=value;
        return replace_byte(dest,value);
    }
    case 0xb9c98: return compare(r.d[0],literal(),16);
    case 0xb9ca0: return write_field(literal());
    case 0xb9caa: return adjust(field(),1,false,true);
    case 0xb9ca6: case 0xb9cae: case 0xb9cc8: case 0xb9cd8:
    case 0xb9ce8: case 0xb9d32: return relative();
    case 0xb9d1a: {
        B limit=literal();
        return compare(load(field(),1),limit);
    }
    case 0xb9d20: case 0xb9d3e: return relative(!(r.sr&Negative));
    case 0xb9d3a: return compare(r.d[0],literal());
    case 0xb9d50: {
        B amount=literal();
        U dest=field();
        U value=sum(load(dest,1),amount,8);
        r.pc+=2;
        r.input=r.data=fetch();
        r.output=W(value);
        r.fc=5;clocks(2);
        r.opcode=r.prefetch;r.prefetch=r.data;
        strobe(dest,true,B(value),true,true);
        clocks(2);
        return {};
    }

    // Broadcast the stereo register to one channel or the whole group.
    case 0xb9d56: return move(1,load(field(),1),8);
    case 0xb9d5a: return move(7,literal(),8);
    case 0xb9d5e: case 0xb9d70: return move(0,r.d[7],8);
    case 0xb9d60: return move(6,load(field(),1),8);
    case 0xb9d64: return keep(6,16);
    case 0xb9d68: return relative(zero);
    case 0xb9d6c: return change(6,1,true);
    case 0xb9d6e: return cursor(6,r.a[3]);
    case 0xb9d72: return call();
    case 0xb9d76: return advance(3,immediate());
    case 0xb9d7c: return repeat(6);
    case 0xb9d80: return cursor(3,r.a[6]);

    // When three ticks remain, peek at the next command before key-off.
    case 0xb9d86: {
        W ticks=literal();
        return compare(load(field(),2),ticks,16);
    }
    case 0xb9d8c: case 0xb9dae: return relative(!zero);
    case 0xb9d90: case 0xb9d9c: return call();
    case 0xb9d94: {
        B token=literal();
        return compare(load(r.a[4],1),token);
    }
    case 0xb9d98: case 0xb9da6: return relative(zero);
    case 0xb9da2: return move(7,load(field(),1),8);
    case 0xb9daa: return test(load(field(),1),8);
    case 0xb9cb6: case 0xb9d18: case 0xb9d82: case 0xb9d84: case 0xb9da0: return finish();
    default: throw std::logic_error("Unknown stereo control");
    }
}

Step Music::pitch() {
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Apply pitch to the linked channels, preserving the track pointer.
    case 0xb9db2: return move(6,literal());
    case 0xb9db6: return move(6,load(field(),1),8);
    case 0xb9dba: return relative(zero);
    case 0xb9dbe: return change(6,1,true);
    case 0xb9dc0: return cursor(5,r.a[3]);
    case 0xb9dc2: return call();
    case 0xb9dc6: return offset(3,literal());
    case 0xb9dca: return repeat(6);
    case 0xb9dce: return cursor(3,r.a[5]);
    case 0xb9dd0: return finish();

    // Read the pitch envelope. Special values end it, loop back or
    // change the scale before the next offset is applied.
    case 0xb9dd2: return move(4,load(field(),2));
    case 0xb9dd6: return move(7,load(field(),1),8);
    case 0xb9dda: return relative(zero);
    case 0xb9dde: return change(7,1,true,16);
    case 0xb9de0: return move(3,0,32);
    case 0xb9de2: case 0xb9e50: return move(3,load(field(),1),8);
    case 0xb9de6: return move(0,r.d[7],8);
    case 0xb9de8: return point(0);
    case 0xb9dee: return call();
    case 0xb9df2: return move(0,0,32);
    case 0xb9df4: return move(0,load(field(),1),8);
    case 0xb9df8: case 0xb9e48: return move(1,load(indexed(0),1),8);
    case 0xb9dfc: case 0xb9e54: return add(0,1);
    case 0xb9dfe: return write_field(r.d[0]);
    case 0xb9e02: case 0xb9e0a: case 0xb9e12: case 0xb9e1a: case 0xb9e22:
        return compare(r.d[1],literal());
    case 0xb9e06: case 0xb9e0e: case 0xb9e16: case 0xb9e1e: case 0xb9e26: return relative(zero);
    case 0xb9e2a: return relative(r.sr&Carry);
    case 0xb9e2e: return combine(1,r.d[1]|literal(),16);
    case 0xb9e32: return product(1,r.d[3]);
    case 0xb9e34: return add(4,r.d[1]);
    case 0xb9e36: return relative();
    case 0xb9e3a: return write_field(literal());
    case 0xb9e40: return finish();
    case 0xb9e42: return move(0,load(indexed(0),1),8);
    case 0xb9e46: case 0xb9e56: case 0xb9e5c: return branch(true);
    case 0xb9e4c: return adjust(field(),r.d[1]);
    case 0xb9e58: return move(0,literal(),8);

    // Normally one high/low pair sets pitch. The special third FM
    // channel can tune each of its four operators separately.
    case 0xb9e5e: return track_flag();
    case 0xb9e64: case 0xb9e86: return relative(!zero);
    case 0xb9e68: return move(1,r.d[4]);
    case 0xb9e6a: case 0xb9ea0: return shift(1,8,true);
    case 0xb9e6c: case 0xb9e76: return move(0,literal(),8);
    case 0xb9e70: case 0xb9e7a: case 0xb9ea4: case 0xb9eac: return call();
    case 0xb9e74: return move(1,r.d[4],8);
    case 0xb9e80: {
        B channel=literal();
        return compare(load(field(),1),channel);
    }
    case 0xb9e8a: return move(6,literal());
    case 0xb9e8e: return point(5);
    case 0xb9e94: return point(0);
    case 0xb9e9a: return move(3,r.d[4]);
    case 0xb9e9c: return add(3,take(5,2));
    case 0xb9e9e: return move(1,r.d[3]);
    case 0xb9ea2: return move(0,take(0),8);
    case 0xb9ea8: return move(1,r.d[3],8);
    case 0xb9eaa: return change(0,4,true);
    case 0xb9eb0: return repeat(6);
    case 0xb9e7e: case 0xb9eb4: return finish();
    default: throw std::logic_error("Unknown pitch continuation");
    }
}
} // namespace psii::timing
