// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
// The handler has already restored the saved general registers. The
// six-byte hardware frame holds the original status and the actual PC.
Step Display::return_from_interrupt() {
    W status=load(r.ssp,2);
    U resume=load(r.ssp+2,2)<<16;
    r.ssp+=6;
    resume|=load(r.ssp-2,2);
    r.sr=status;
    r.check=true;
    jump(resume);
    return {Exit::InterruptReturn};
}

Step Display::interrupt() {
    if(r.pc>=0x5cc0) return startup_video();
    if(r.pc>=0x5c6c) return pads();
    if(r.pc==0x5c6a || r.pc==0x5b1a) return return_from_interrupt();
    if(r.pc>=0x5b40) return dma();
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    case 0x5a90: return preserve(false,false);
    case 0x5a94: return test(load(address(),1),8);
    case 0x5a98: return branch(zero);
    // Read display status, then update both scroll pairs. Only the
    // horizontal pair has both halves negated.
    case 0x5a9a: return move(0,load(absolute(),2));
    case 0x5aa0: case 0x5af8: return move(0,load(address(),2));
    case 0x5aa4: case 0x5afc: return combine(0,r.d[0]|literal());
    case 0x5aa8: case 0x5b00: return send(r.d[0],2);
    case 0x5aae: case 0x5ac0: return send(immediate(),4);
    case 0x5ab8: {
        // The memory source delays the second address refill until the
        // video port has received both words.
        const U v=load(address(),4);
        U dest=U(operand())<<16;
        dest|=r.prefetch;
        flags(v,16);
        store(dest,v>>16,2);
        flags(v,32);
        store(dest+2,v,2);
        operand();
        return next();
    }
    case 0x5aca: return move(0,load(address(),4),32);
    case 0x5ace: case 0x5ad2: return negate(0);
    case 0x5ad0: case 0x5ad4: return swap(0);
    case 0x5ad6: return send(r.d[0],4);
    // The 50 Hz delay stays reachable in a directed test only.
    case 0x5adc: return local_flag();
    case 0x5ae2: return branch(zero);
    case 0x5ae4: return move(0,literal());
    case 0x5ae8: return repeat(0);
    case 0x5aec: return move(0,load(address(),1),8);
    case 0x5af0: return filter(0);
    case 0x5af4: return dispatch_offset(r.d[0],true);

    // Even a late frame with no queued work still advances the sound
    // driver and draws another number, in that order.
    case 0x5b06: return call_absolute();
    case 0x5b0c: return call();
    case 0x5b10: return publish(literal(),1);
    case 0x5b16: return preserve(false,true);
    case 0x5b1c: case 0x5b20: case 0x5b24: case 0x5b28: case 0x5b2c:
    case 0x5b30: case 0x5b34: case 0x5b38: case 0x5b3c: return relative();
    default: throw std::logic_error("Unknown display interrupt continuation");
    }
}

Step Display::dma() {
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Simple update with a countdown, plain update, and pads-only path.
    case 0x5b40: case 0x5b52: case 0x5b58: return call();
    case 0x5b44: return test(load(address(),2));
    case 0x5b48: return relative(zero);
    case 0x5b4c: return adjust_word(address());
    // Field, window and battle updates. The common service samples
    // input and transfers colors and sprites before extra map work.
    case 0x5b5e: case 0x5ba6: case 0x5bb0: case 0x5c14: return call();
    case 0x5b62: case 0x5b68: case 0x5bdc: return test(load(address(),2));
    case 0x5b66: case 0x5b6c: return branch(!zero);
    case 0x5be0: return branch(zero);
    case 0x5b96: case 0x5ba0: case 0x5baa: case 0x5c0a: case 0x5c0e: return call();
    case 0x5b9a: return call_absolute();

    // Program length, source, and the first destination word. Each
    // group loads the final control word through RAM before triggering
    // the transfer. Do not replace the intervening read with a constant.
    case 0x5b6e: case 0x5bb4: case 0x5be2: case 0x5c18: case 0x5c40: return point(6);
    case 0x5b74: case 0x5b78: case 0x5b7c: case 0x5b80: case 0x5b84: case 0x5b88:
    case 0x5bba: case 0x5bbe: case 0x5bc2: case 0x5bc6: case 0x5bca: case 0x5bce:
    case 0x5be8: case 0x5bec: case 0x5bf0: case 0x5bf4: case 0x5bf8: case 0x5bfc:
    case 0x5c1e: case 0x5c22: case 0x5c26: case 0x5c2a: case 0x5c2e: case 0x5c32:
    case 0x5c46: case 0x5c4a: case 0x5c4e: case 0x5c52: case 0x5c56: case 0x5c5a:
        return write_word(6,literal());
    case 0x5b8c: case 0x5bd2: case 0x5c00: case 0x5c36: case 0x5c5e:
        return publish(literal(),2);
    case 0x5b92: case 0x5bd8: case 0x5c06: case 0x5c3c: case 0x5c64:
        return write_word(6,load(address(),2));
    case 0x5b50: case 0x5b56: case 0x5b5c: case 0x5ba4: case 0x5bae:
    case 0x5c12: case 0x5c68: return finish();
    default: throw std::logic_error("Unknown transfer continuation");
    }
}

Step Display::pads() {
    auto& d=r.d;
    switch(r.pc) {
    case 0x5c6c: return move(0,64,32);
    case 0x5c6e: case 0x5c74: case 0x5c7a: return send(d[0]);
    case 0x5c82: return local_point(0);
    case 0x5c86: return point(1);
    case 0x5c8c: return local_call();
    case 0x5c8e: return quick_advance(1,2);
    // First read with TH low, then high. Delay both reads separately.
    case 0x5c90: case 0x5ca0: return store_byte(r.a[1],B(literal()));
    case 0x5c94: case 0x5c96: case 0x5ca4: case 0x5ca6: return next();
    case 0x5c98: return move(0,load(r.a[1],1),8);
    case 0x5c9a: return shift(0,2,false,8);
    case 0x5c9c: return keep(0);
    case 0x5ca8: return move(1,load(r.a[1],1),8);
    case 0x5caa: return keep(1);
    case 0x5cae: return combine(0,d[0]|d[1]);
    case 0x5cb0: return combine(0,~d[0]);
    // Newly pressed = changed and held. The next port follows the pair.
    case 0x5cb2: return move(1,d[0],8);
    case 0x5cb4: return move(2,load(r.a[0],1),8);
    case 0x5cb6: return combine(0,d[0]^d[2]);
    case 0x5cb8: return append(0,d[1],1);
    case 0x5cba: return combine(0,d[0]&d[1]);
    case 0x5cbc: return append(0,d[0],1);
    case 0x5c80: case 0x5cbe: return finish();
    default: throw std::logic_error("Unknown pad continuation");
    }
}

Step Display::startup_video() {
    switch(r.pc) {
    case 0x5cc0: return point(0);
    case 0x5cc6: return point(1);
    case 0x5ccc: return point(2);
    case 0x5cd2: return move(7,18,32);
    case 0x5cd4: return write_word(0,take(2,2));
    case 0x5cda: return move(0,load(absolute(),2));
    case 0x5ce0: return publish(r.d[0],2);
    case 0x5ce4: case 0x5daa: return move(r.pc==0x5ce4?0:7,0,32);
    case 0x5ce6: return send(immediate(),4);
    case 0x5cf0: return move(7,literal());
    case 0x5cf4: return write_word(1,r.d[0]);
    case 0x5cd6: case 0x5cf6: return repeat(7);
    case 0x5cfa: case 0x5d02: case 0x5d96: case 0x5d9e: return publish(immediate(),4);
    // Cold setup and scene transitions clear different video ranges.
    // Wait for the real busy bit, then restore the normal increment.
    case 0x5d0a: case 0x5d64: return point(6);
    case 0x5d10: case 0x5d14: case 0x5d18: case 0x5d1c: case 0x5d20: case 0x5d24: case 0x5d38:
    case 0x5d6a: case 0x5d6e: case 0x5d72: case 0x5d76: case 0x5d7a: case 0x5d7e: case 0x5d92:
        return write_word(6,literal());
    case 0x5d28: case 0x5d82: return send(literal(),2);
    case 0x5d30: case 0x5d8a: return move(7,load(r.a[6],2));
    case 0x5d32: case 0x5d8c: return filter(7);
    case 0x5d36: case 0x5d90: return branch(!(r.sr&Zero));
    case 0x5da6: return local_point(6);
    case 0x5dac: return move(6,literal());
    case 0x5db0: return append(6,r.d[7],4);
    case 0x5db2: return repeat(6);
    case 0x5d3c: case 0x5db6: return finish();
    default: throw std::logic_error("Unknown video setup continuation");
    }
}

Step Display::pause() {
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    case 0x5e1a: return test(load(address(),2));
    case 0x5e1e: return branch(!zero);
    case 0x5e20: case 0x5e3e: case 0x5e46: case 0x5e4e: return local_flag();
    case 0x5e26: case 0x5e54: return branch(zero);
    case 0x5e28: case 0x5e34: case 0x5e56: case 0x5e62: return publish(literal(),1);
    case 0x5e2e: case 0x5e5c: return publish(literal(),2);
    case 0x5e3a: return call();
    // Two button paths return without clearing the paused state.
    case 0x5e44: case 0x5e4c: return branch(!zero);
    case 0x5e68: return finish();
    default: throw std::logic_error("Unknown pause continuation");
    }
}
} // namespace psii::timing
