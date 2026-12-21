// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/exploration.h"

namespace psii::timing {
Step Exploration::terrain() {
    if(r.pc<0x8e00) return scroll_view();
    if(r.pc<0x8f70) return redraw_strips();
    if(r.pc<0x9064) return block_location();
    if(r.pc<0x920c) return load_area();
    return change_landscape();
}

Step Exploration::scroll_view() {
    auto& d=r.d;
    const bool zero=r.sr&Zero,negative=r.sr&Negative,borrow=r.sr&Carry;
    // Both axes follow the same rules. The actual coordinate, visible
    // extent, wrap mask and update bit come from the respective operands.
    const auto stage=r.pc>=0x8d14 ? r.pc-0xec : r.pc;
    switch(stage) {
    case 0x8bba: return test(load(address(),2));
    case 0x8bbe: case 0x8bcc: case 0x8be0: return branch(zero);
    case 0x8bc0: case 0x8c26: return finish();
    case 0x8bc2: case 0x8bda: return move(4,0,32);
    case 0x8bc4: return local_point(1);
    case 0x8bc8: case 0x8bdc: return move(0,load(address(),2));
    case 0x8bce: case 0x8be2: return branch(!negative);
    case 0x8bd0: case 0x8bd6: case 0x8be4: case 0x8bea: return call();
    case 0x8bd4: case 0x8be8: return branch(true);
    // A plane with a separate scrolling effect keeps its own offsets.
    case 0x8bee: return local_flag();
    case 0x8bf4: return branch(!zero);
    case 0x8bf6: case 0x8c02: case 0x8c0e: case 0x8c1a: return move(0,load(address(),2));
    case 0x8bfa: case 0x8c06: case 0x8c12: case 0x8c1e: return filter(0);
    case 0x8bfe: case 0x8c0a: case 0x8c16: case 0x8c22: return publish(d[0],2);

    // Move toward either edge. The world wraps. A bounded map stops
    // at the edge of the view. D4 remembers a limit on the other plane.
    case 0x8c28: case 0x8c94: return move(2,load(address(),2));
    case 0x8c2c: case 0x8c5c: case 0x8ca0: case 0x8cd4: return move(1,load(address(),2));
    case 0x8c30: case 0x8c60: case 0x8ca4: case 0x8cd8: return move(3,d[1]);
    case 0x8c32: case 0x8c62: case 0x8ca6: case 0x8cda: return add(1,d[0]);
    case 0x8c34: case 0x8c64: return branch(borrow);
    case 0x8c36: case 0x8c3e: case 0x8c4c: case 0x8c58: case 0x8c6e: case 0x8c78:
    case 0x8c8a: case 0x8c9a: case 0x8cb0: case 0x8cb6: case 0x8cc4: case 0x8cd0:
    case 0x8cea: case 0x8cf8: case 0x8d0a: return branch(zero);
    case 0x8c38: case 0x8cb2: return move(4,1,32);
    case 0x8c3a: case 0x8c6a: case 0x8cac: case 0x8ce4: return add(1,d[2]);
    case 0x8c3c: case 0x8c66: case 0x8c6c: case 0x8c72: case 0x8c98: case 0x8cb4:
    case 0x8cdc: case 0x8ce8: case 0x8cf2: return test(load(r.a[1],2));
    case 0x8c40: case 0x8c70: return move(1,0,32);
    case 0x8c42: case 0x8c80: case 0x8cba: case 0x8d00: return publish(d[1],2);
    case 0x8c54: case 0x8ccc: return test(load(address(),2));
    case 0x8c5a: case 0x8cd2: return add(0,d[0]);
    case 0x8c68: case 0x8cde: return branch(negative);
    case 0x8c74: case 0x8cf4: return branch(!negative);
    case 0x8c76: case 0x8cf6: return test(d[4]);
    case 0x8c7a: case 0x8cfa: return move(1,d[3]);
    case 0x8c9c: return change(2,literal(),true,16);
    case 0x8ca8: case 0x8ce0: return change(1,d[2],true,16);
    case 0x8caa: case 0x8ce2: return branch(!borrow);
    case 0x8cae: case 0x8ce6: return branch(true);
    case 0x8cb8: case 0x8cec: return move(1,d[2]);
    case 0x8cee: return publish(d[2],2);

    // Crossing a 32-pixel boundary requests a new strip for that plane.
    case 0x8c46: case 0x8c84: case 0x8cbe: case 0x8d04: return combine(1,d[1]^d[3],16);
    case 0x8c48: case 0x8c7c: case 0x8c86: case 0x8cc0: case 0x8cfc: case 0x8d06: return filter(1);
    case 0x8c4e: case 0x8c8c: case 0x8cc6: case 0x8d0c: return local_flag(Bit::Set);
    case 0x8c92: case 0x8d12: return finish();
    default: throw std::logic_error("Unknown map scroll step");
    }
}

// Keep the strip's working position across block lookup, or the full
// set of counters while drawing a page. Restoration reads one word ahead.
Step Exploration::preserve_coordinates(bool all,bool restore) {
    literal();
    U sp=r.ssp;
    const unsigned first=all?0:4,count=all?8:2;
    for(unsigned i=0;i<count;++i) {
        auto& value=r.d[first+(restore?i:count-1-i)];
        if(restore) {
            value=(load(sp,2)<<16)|W(value);
            value=(value&0xffff0000)|load(sp+2,2);
            sp+=4;
        } else {
            sp-=4;
            store(sp,value,4,true);
        }
    }
    if(restore) load(sp,2);
    r.ssp=sp;
    return next();
}

Step Exploration::redraw_strips() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // The vertical service consumes each direction bit before sending
    // the strip. One update may need both a row and a column.
    case 0x8e00: return test(load(address(),2));
    case 0x8e04: return branch(r.sr&Negative);
    case 0x8e06: case 0x8e20: return local_point(6);
    case 0x8e0a: case 0x8e24: return local_point(5);
    case 0x8e0e: case 0x8e28: return local_point(4);
    case 0x8e12: case 0x8e2c: return move(2,literal());
    case 0x8e16: return local_call();
    case 0x8e18: return local_flag();
    case 0x8e1e: return branch(!zero);
    case 0x8e30: case 0x8e3a: case 0x8e44: case 0x8e4e: return flag(r.a[6],literal(),Bit::Clear);
    case 0x8e34: case 0x8e3e: case 0x8e48: case 0x8e52: return branch(zero);
    case 0x8e36: case 0x8e40: case 0x8e4a: case 0x8e54: case 0x8e5e: case 0x8e66:
    case 0x8e70: case 0x8e7a: case 0x8e84: case 0x8e8c: case 0x8e98: case 0x8ea2: return call();
    case 0x8e58: case 0x8e6a: case 0x8e7e: case 0x8e90: case 0x8ea6: return finish();
    case 0x8e5a: case 0x8e62: case 0x8e80: case 0x8e88: case 0x8e92: case 0x8e9c: return move(4,0,32);
    case 0x8e5c: case 0x8e64: case 0x8e6e: case 0x8e78: case 0x8e82: case 0x8e8a: return move(5,0,32);
    case 0x8e6c: return move(4,U(-32),32);
    case 0x8e74: return move(4,literal());
    case 0x8e94: case 0x8e9e: return move(5,literal());

    // Sixteen blocks across or eight down. Advance the video address
    // and the source coordinates separately so either side can wrap.
    case 0x8ea8: case 0x8eea: return point(2);
    case 0x8eae: case 0x8ef0: return point(3);
    case 0x8eb4: case 0x8ef6: return move(7,literal());
    case 0x8eb8: case 0x8efa: return move(1,d[0]);
    case 0x8eba: return move(6,15,32);
    case 0x8efc: return move(6,7,32);
    case 0x8ebc: case 0x8efe: return preserve_coordinates(false,false);
    case 0x8ec0: case 0x8ed2: case 0x8f02: case 0x8f14: return call();
    case 0x8ec4: case 0x8f06: return move(0,0,32);
    case 0x8ec6: case 0x8f08: return move(0,load(r.a[0],1),8);
    case 0x8ec8: case 0x8f0a: return logical_shift(0,5);
    case 0x8eca: case 0x8f0c: return cursor(1,load(address(),4));
    case 0x8ece: case 0x8f10: return offset(1,d[0]);
    case 0x8ed0: case 0x8f12: return move(0,d[1]);
    case 0x8ed6: return change(1,8);
    case 0x8ed8: return keep(1);
    case 0x8edc: case 0x8f20: return preserve_coordinates(false,true);
    case 0x8ee0: return change(5,literal(),false,16);
    case 0x8ee4: case 0x8f28: return repeat(6);
    case 0x8ee8: case 0x8f2c: return finish();
    case 0x8f18: return change(1,literal(),false,16);
    case 0x8f1c: return filter(1);
    case 0x8f24: return change(4,literal(),false,16);

    // A terrain block is four rows of four tile references.
    case 0x8f2e: return combine(0,d[0]|d[2],16);
    case 0x8f30: case 0x8f40: case 0x8f50: case 0x8f60: return write_word(2,d[0]);
    case 0x8f32: case 0x8f42: case 0x8f52: case 0x8f62: return write_word(2,literal());
    case 0x8f36: case 0x8f38: case 0x8f3a: case 0x8f3c:
    case 0x8f46: case 0x8f48: case 0x8f4a: case 0x8f4c:
    case 0x8f56: case 0x8f58: case 0x8f5a: case 0x8f5c:
    case 0x8f66: case 0x8f68: case 0x8f6a: case 0x8f6c: return write_word(3,take(1,2));
    case 0x8f3e: case 0x8f4e: case 0x8f5e: return add(0,d[7],32);
    case 0x8f6e: return finish();
    default: throw std::logic_error("Unknown map strip step");
    }
}

Step Exploration::block_location() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,negative=r.sr&Negative,borrow=r.sr&Carry;
    switch(r.pc) {
    // Wrap coordinates into the source map before finding the block.
    // The alternate planes can use a fixed extent on either axis.
    case 0x8f70: case 0x8fa0: return move(3,load(address(),2));
    case 0x8f74: case 0x8fa4: return register_flag(2);
    case 0x8f78: case 0x8fa8: return branch(!zero);
    case 0x8f7a: case 0x8faa: return test(load(address(),2));
    case 0x8f7e: case 0x8f94: case 0x8fae: case 0x8fc6: return branch(!negative);
    case 0x8f80: case 0x8f8e: case 0x8fb0: case 0x8fbe: return move(3,literal());
    case 0x8f84: case 0x8f98: case 0x8fb4: case 0x8fca: return branch(true);
    case 0x8f86: case 0x8fb6: case 0x9014: return local_flag();
    case 0x8f8c: case 0x8fbc: case 0x901a: return branch(zero);
    case 0x8f92: case 0x8fea: return add(4,load(r.a[5],2));
    case 0x8f96: return add(4,d[3]);
    case 0x8f9a: return compare(d[4],d[3],16);
    case 0x8f9c: case 0x8fce: return branch(borrow);
    case 0x8f9e: return change(4,d[3],true,16);
    case 0x8fc2: case 0x8fec: return add(5,load(field(5),2));
    case 0x8fc8: return add(5,d[3]);
    case 0x8fcc: return compare(d[5],d[3],16);
    case 0x8fd0: return change(5,d[3],true,16);
    case 0x8fd2: case 0x8ff0: return filter(4);
    case 0x8fd6: case 0x8ff4: return filter(5);
    case 0x8fda: return logical_shift(4,5,true);
    case 0x8fdc: return logical_shift(5,5,true);
    case 0x8fde: return logical_shift(3,5,true);
    case 0x8fe0: return product(4,d[3]);
    case 0x8fe2: return add(4,d[5],32);
    case 0x8fe4: return cursor(0,r.a[4]);
    case 0x8fe6: return offset(0,d[4]);
    case 0x8fe8: case 0x9000: return finish();

    // The video address instead wraps within one plane of tile memory.
    case 0x8ff8: return logical_shift(4,4);
    case 0x8ffa: return logical_shift(5,2,true);
    case 0x8ffc: return add(4,d[5]);
    case 0x8ffe: return move(0,d[4]);

    // The first picture needs all eight strips. Mask interrupts for
    // the individual writes and allow service between strips.
    case 0x9002: case 0x9010: return local_point(5);
    case 0x9006: case 0x9022: return local_point(4);
    case 0x900a: case 0x9026: return move(2,literal());
    case 0x900e: return local_call();
    case 0x901c: return point(5);
    case 0x902a: return move(4,0,32);
    case 0x902c: return move(6,7,32);
    case 0x902e: return preserve_coordinates(true,false);
    case 0x9032: case 0x903c: return move(5,0,32);
    case 0x9034: return move(1,d[4]);
    case 0x9036: case 0x9042: return call();
    case 0x903a: return move(4,d[1]);
    case 0x903e: case 0x9046: return interrupt_mask();
    case 0x904a: return preserve_coordinates(true,true);
    case 0x904e: return change(0,literal(),false,16);
    case 0x9052: return filter(0);
    case 0x9056: return change(4,literal(),false,16);
    case 0x905a: return repeat(6);
    case 0x905e: return finish();
    default: throw std::logic_error("Unknown terrain block step");
    }
}

Step Exploration::raise_bit(unsigned reg) {
    U bit=1u<<(literal()&31);
    next(true);
    r.sr=(r.sr&~Zero)|((r.d[reg]&bit)?0:Zero);
    clocks(2);
    r.d[reg]|=bit;
    return {};
}

Step Exploration::load_area() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,borrow=r.sr&Carry;
    switch(r.pc) {
    // Each 20-byte area record selects the pattern set, both plane
    // layouts and their encounter groups. A pointer's high byte can
    // carry a second value because the address bus uses only 24 bits.
    case 0x9064: case 0x914e: return point(1);
    case 0x906a: case 0x9182: case 0x91b2: return move(0,load(address(),2));
    case 0x906e: return product(0,literal());
    case 0x9072: return offset(1,d[0]);
    case 0x9074: case 0x90ac: return point(4);
    case 0x907a: case 0x90ce: case 0x90e0: case 0x9140: case 0x9160:
    case 0x9198: case 0x91c8: case 0x91e2: case 0x91f6: return move(0,0,32);
    case 0x907c: case 0x90b6: return move(0,take(1),8);
    case 0x907e: case 0x9164: return move(1,d[0]);
    case 0x9080: return logical_shift(1,7,true);
    case 0x9082: case 0x90ca: return publish(d[1],2);
    case 0x9086: case 0x90bc: case 0x90f6: return filter(0);
    case 0x908a: case 0x90c0: case 0x90d2: case 0x90e4: case 0x910e: case 0x9120:
    case 0x914a: return publish(d[0],2);
    case 0x908e: return logical_shift(0,3);
    case 0x9090: return offset(4,d[0]);
    case 0x9092: case 0x90aa: return cursor(0,take(4,4));
    case 0x9094: return send(immediate(),4);
    case 0x909e: case 0x90b2: case 0x90dc: case 0x90ee: return call();
    case 0x90a2: return publish(immediate(),4);
    case 0x90b8: case 0x90f4: return move(1,d[0],8);
    case 0x90ba: return logical_shift(0,4);
    case 0x90c4: return logical_shift(1,8);
    case 0x90c6: case 0x9166: return filter(1);
    case 0x90d0: case 0x90e2: case 0x90f2: case 0x9134: return move(0,load(r.a[1],1),8);
    case 0x90d6: case 0x90e8: case 0x915e: return cursor(0,take(1,4));
    case 0x90d8: case 0x90ea: return local_point(4);

    // Separate the layer flags from the terrain mask. Music and
    // palette requests use the same services as the opening scenes.
    case 0x90fa: case 0x9104: return register_flag(0,true);
    case 0x90fe: case 0x9108: case 0x911a: case 0x9146: return branch(zero);
    case 0x9100: case 0x910a: return raise_bit(0);
    case 0x9112: case 0x911c: case 0x9204: return move(0,literal());
    case 0x9116: return keep(1);
    case 0x9124: case 0x912c: return publish(take(1,4),4);
    case 0x9128: return move(1,0,32);
    case 0x912a: return move(1,load(r.a[1],1),8);
    case 0x9130: return move(2,0,32);
    case 0x9132: return move(2,take(1),8);
    case 0x9136: case 0x913c: case 0x917a: case 0x91f2: case 0x9208: return call();
    case 0x913a: case 0x9170: case 0x91a8: case 0x91d8: return move(0,d[1]);
    case 0x9142: return register_flag(2,true);
    case 0x9148: return move(0,1,32);
    case 0x9154: return cursor(2,r.a[1]);
    case 0x9156: return logical_shift(2,1);
    case 0x9158: return offset(2,d[2]);
    case 0x915a: return offset(1,load(r.a[2],2));
    case 0x915c: return move(6,take(1,2));
    case 0x9162: return move(0,take(1,2));
    case 0x916a: return logical_shift(0,2,false,32);
    case 0x916c: return combine(1,d[1]|literal(),16);
    case 0x9172: return swap(0);
    case 0x9174: return send(d[0],4);
    case 0x917e: return repeat(6);

    // Place the view around the arrival point and clear pending strips.
    case 0x9186: case 0x91b6: return move(1,load(address(),2));
    case 0x918a: case 0x91ba: return change(0,literal(),true,16);
    case 0x918e: case 0x91be: return branch(!borrow);
    case 0x9190: case 0x91c0: return add(0,d[1]);
    case 0x9192: case 0x91a2: case 0x91c2: case 0x91d2: case 0x91e4: return test(load(address(),2));
    case 0x9196: case 0x91a6: case 0x91c6: case 0x91d6: return branch(zero);
    case 0x919a: case 0x91ca: return change(1,literal(),true,16);
    case 0x919e: case 0x91ce: return compare(d[0],d[1],16);
    case 0x91a0: case 0x91d0: return branch(borrow);
    case 0x91aa: case 0x91ae: case 0x91da: case 0x91de: case 0x91ea: case 0x91ee:
    case 0x91f8: case 0x91fc: return publish(d[0],2);
    case 0x91e8: return branch(!(r.sr&Negative));
    case 0x9200: return publish(d[0],4);
    default: throw std::logic_error("Unknown map loading step");
    }
}

Step Exploration::change_landscape() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Some tile sets add a shared pattern. A later group replaces
    // another patch before any changes to the terrain itself.
    case 0x920c: case 0x9258: return move(0,load(address(),2));
    case 0x9210: case 0x9216: case 0x921c: case 0x92cc: case 0x92ee: return compare(d[0],literal(),16);
    case 0x9214: case 0x921a: case 0x9262: case 0x9296: case 0x92a4: case 0x92b2:
    case 0x92c0: case 0x92f8: return branch(zero);
    case 0x9220: case 0x925c: case 0x9274: case 0x92d0: case 0x92d8: case 0x92f2: return branch(!zero);
    case 0x9222: return publish(literal(),2);
    case 0x9228: case 0x9244: return send(immediate(),4);
    case 0x9232: case 0x924e: return point(0);
    case 0x9238: case 0x9254: case 0x92d4: return call();
    case 0x923c: return compare_local();
    case 0x9242: return branch(r.sr&Carry);

    // Persistent events can replace blocks over the whole world,
    // patch individual places or enable one of four line lists.
    case 0x925e: case 0x9292: case 0x92a0: case 0x92ae: case 0x92bc: case 0x92f4: return test(load(address(),1),8);
    case 0x9264: case 0x928e: return local_point(1);
    case 0x9268: return move(1,literal());
    case 0x926c: return move(0,literal());
    case 0x9270: return compare_byte_at(1);
    case 0x9276: return store_byte(r.a[1],d[0]);
    case 0x9278: return quick_advance(1,1);
    case 0x927a: return repeat(1);
    case 0x927e: case 0x9282: case 0x9286: case 0x928a: return publish(d[0],1);
    case 0x9298: case 0x92a6: case 0x92b4: case 0x92c2: return point(2);
    case 0x929e: case 0x92ac: case 0x92ba: case 0x92c8: return local_call();
    case 0x92ca: case 0x92ec: case 0x9300: case 0x9340: return finish();
    case 0x92d2: return move(2,13,32);
    case 0x92da: return move(1,99,32);
    case 0x92dc: case 0x92e0: case 0x92e4: case 0x92e8: return publish(d[1],1);
    case 0x92fa: return publish(literal(),1);

    // A negative length encodes a single replacement. Otherwise the
    // direction bit picks consecutive cells or a stride of 96.
    case 0x9302: return move(0,0,32);
    case 0x9304: case 0x9312: case 0x9316: return move(0,take(2),8);
    case 0x9306: return compare(d[0],literal());
    case 0x930a: case 0x932e: return branch(zero);
    case 0x930c: return move(1,d[0]);
    case 0x930e: return product(1,literal());
    case 0x9314: return add(1,d[0]);
    case 0x9318: return branch(r.sr&Negative);
    case 0x931a: return move(2,d[0]);
    case 0x931c: return filter(2);
    case 0x9320: return change(2,1,true,16);
    case 0x9322: return indexed_byte(1,1,literal());
    case 0x9328: return change(1,1,false,16);
    case 0x932a: return register_flag(0);
    case 0x9330: return change(1,literal(),false,16);
    case 0x9334: return repeat(2);
    case 0x9338: case 0x933e: return branch(true);
    case 0x933a: return indexed_byte(1,1,d[0]);
    default: throw std::logic_error("Unknown terrain change step");
    }
}
} // namespace psii::timing
