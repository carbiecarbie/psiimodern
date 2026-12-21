// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/music.h"

namespace psii::timing {
Step Music::request() {
    // Compare the last selection, queue a different one, then remember it.
    // A vertical interrupt can consume the queue before the second write.
    switch(r.pc) {
    case 0x5e0a: return compare(r.d[0],load(address(),1));
    case 0x5e0e: return branch(r.sr&Zero);
    case 0x5e10: case 0x5e14: return publish(B(r.d[0]),1);
    case 0x5e18: return finish();
    default: throw std::logic_error("Unknown sound request");
    }
}

Step Music::update() {
    if(r.pc>=0xba98c) return output();
    if(r.pc>=0xba776) return instruments();
    if(r.pc>=0xba2fa) return selection();
    if(r.pc>=0xb9eba) return note();
    if(r.pc>=0xb9db2) return pitch();
    if(r.pc>=0xb9c34) return modulation();
    if(r.pc>=0xb9ad2 && r.pc<0xb9b18) return note();
    if(r.pc>=0xb9bce) return note();
    if(r.pc>=0xb9938) return tracks();

    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // The video-standard bit can request two updates on one tick. The
    // supported 60 Hz console takes the single-update path.
    case 0xb9886: return system_flag();
    case 0xb988e: return relative(zero);
    case 0xb9892: case 0xb98b4: return move(0,load(absolute(),1),8);
    case 0xb9898: case 0xb98ba: return relative(!zero);
    case 0xb989c: case 0xb98da: case 0xb9908: return send(literal());
    case 0xb98a4: case 0xb98a8: return call();
    case 0xb98ae: return adjust(absolute(),1,true,true);
    case 0xb98be: return point(3);
    case 0xb98c4: case 0xb98c8: case 0xb98cc: case 0xb98d0: case 0xb98d4: return call();
    case 0xb98ac: case 0xb98d8: return finish();

    // Six music tracks, then four effect tracks. Save the loop counter
    // around each active track. Its restore reads one extra word.
    case 0xb98e2: case 0xb9910: return move(6,literal());
    case 0xb98e6: case 0xb9914: return point(3);
    case 0xb98ec: case 0xb991a:
        literal();
        store(r.ssp-4,r.d[6],4,true);
        r.ssp-=4;
        return next();
    case 0xb98f0: case 0xb991e: return flag(r.a[3],literal());
    case 0xb98f4: case 0xb9922: return relative(zero);
    case 0xb98f8: case 0xb9926: return call();
    case 0xb98fc: case 0xb992a: return offset(3,literal());
    case 0xb9900: case 0xb992e:
        literal();
        r.d[6]=(load(r.ssp,2)<<16)|W(r.d[6]);
        r.d[6]=(r.d[6]&0xffff0000)|load(r.ssp+2,2);
        load(r.ssp+4,2);
        r.ssp+=4;
        return next();
    case 0xb9904: case 0xb9932: return repeat(6);
    case 0xb9936: return finish();
    default: throw std::logic_error("Unknown sound update");
    }
}

Step Music::tracks() {
    const bool zero=r.sr&Zero,negative=r.sr&Negative;
    const auto& token=r.d[5];
    switch(r.pc) {
    // Negative channel numbers select percussion. The other four readers
    // differ in pitch encoding and whether they slide between notes.
    case 0xb9938: case 0xb9988: return move(7,load(field(),1),8);
    case 0xb993c: return relative(negative);
    case 0xb9940: return keep(7);
    case 0xb9944: return relative();
    case 0xb9948: case 0xb99f4: case 0xb9a68: case 0xb9b20: case 0xb9b74:
        return adjust_word(field());
    case 0xb994c: case 0xb99f8: case 0xb9a6c: case 0xb9b24: case 0xb9b78:
        return relative(!zero);

    // Open each stream at its stored cursor. Commands can be chained.
    // A byte below the command range is processed by the calling reader.
    case 0xb9950: case 0xb9a22: case 0xb9a98: case 0xb9b4c: case 0xb9ba4: return call();
    case 0xb9954: case 0xb9a26: case 0xb9a9c: case 0xb9b50: case 0xb9ba8: return move(5,take(),8);
    case 0xb9956: case 0xb9a28: case 0xb9a9e: case 0xb9b52: case 0xb9baa: return compare(token,literal());
    case 0xb995a: case 0xb9a2c: case 0xb9aa2: case 0xb9b56: case 0xb9bae: return relative(r.sr&Carry);
    case 0xb995e: case 0xb9a30: case 0xb9aa6: case 0xb9b5a: case 0xb9bb2: return call();
    case 0xb9962: case 0xb9a34: case 0xb9aaa: case 0xb9b5e: case 0xb9bb6: return branch(true);

    // Duration may be omitted. Read the prospective next note again
    // after moving the stream cursor back.
    case 0xb9964: case 0xb9970: case 0xb9a44: case 0xb9a50: return test(token,8);
    case 0xb9966: case 0xb9972: case 0xb9a46: case 0xb9a52: case 0xb9ac0: return relative(!negative);
    case 0xb996a: return write_field(token);
    case 0xb996e: case 0xb9a4e: case 0xb9abe: case 0xb9b6e: case 0xb9bc8: return move(5,take(),8);
    case 0xb9976: case 0xb9a56: return back();
    case 0xb9978: return relative();
    case 0xb997c: case 0xb9980: return call();

    // Choose the stereo setting, wait for the Z80 to give up its bus,
    // post the drum command, then release. The three delays matter.
    case 0xb9984: return move(0,literal(),8);
    case 0xb998c: case 0xb9994: return compare(r.d[7],literal());
    case 0xb9990: case 0xb9998: return relative(zero);
    case 0xb999c: case 0xb99a8: case 0xb99b4: return move(1,literal(),8);
    case 0xb99a0: case 0xb99ac: case 0xb99b8: return call();
    case 0xb99a4: case 0xb99b0: return relative();
    case 0xb99bc: case 0xb99da: return send(literal(),2);
    case 0xb99c4: return system_flag();
    case 0xb99cc: return branch(!zero);
    case 0xb99ce: return send(r.d[7]);
    case 0xb99d4: case 0xb99d6: case 0xb99d8: return next();
    case 0xb99e2: return finish();

    // Held notes still update modulation and release timing. A slide
    // updates pitch every tick. New notes install the next duration.
    case 0xb99e4: case 0xb99ec: case 0xb9b18: return flag(r.a[3],literal());
    case 0xb99e8: case 0xb99f0: case 0xb9b1c: return relative(!zero);
    case 0xb99fc: case 0xb9a00: case 0xb9a04: case 0xb9a08:
    case 0xb9a70: case 0xb9a74: case 0xb9a78: case 0xb9a7c:
    case 0xb9b28: case 0xb9b2c: case 0xb9b30: case 0xb9b34:
    case 0xb9b7c: case 0xb9b80: case 0xb9b84: case 0xb9b88: return call();
    case 0xb9a0e: case 0xb9a12: case 0xb9a16:
    case 0xb9a82: case 0xb9a86: case 0xb9a8a: case 0xb9a8e:
    case 0xb9b3a: case 0xb9b3e: case 0xb9b42:
    case 0xb9b8e: case 0xb9b92: case 0xb9b96: case 0xb9b9a: return call();
    case 0xb9a1c: return track_flag(Bit::Clear);
    case 0xb9a36: case 0xb9aac: case 0xb9b60: case 0xb9bb8: return track_flag();
    case 0xb9a3c: case 0xb9b66: return relative(!zero);
    case 0xb9ab2: case 0xb9bbe: return branch(zero);
    case 0xb9a40: case 0xb9a4a: case 0xb9a58: case 0xb9a5e: case 0xb9a62:
    case 0xb9a94: case 0xb9ab4: case 0xb9ac8: case 0xb9acc:
    case 0xb9b48: case 0xb9b6a: case 0xb9ba0: case 0xb9bc0: return call();
    case 0xb9ab8: return move(0,take(),8);
    case 0xb9aba: case 0xb9bc4: return write_field(take(),3,true);
    case 0xb9ac4: case 0xb9b70: case 0xb9bca: return relative();
    case 0xb9a0c: case 0xb9a1a: case 0xb9a5c: case 0xb9a66: case 0xb9a80:
    case 0xb9a92: case 0xb9ad0: case 0xb9b38: case 0xb9b46: case 0xb9b8c: case 0xb9b9e:
        return finish();
    default: throw std::logic_error("Unknown track reader");
    }
}

Step Music::note() {
    switch(r.pc) {
    // Signed pitch step. Keep the original comparison after masking,
    // even when the upper threshold is greater than the remaining bits.
    case 0xb9ad2: return move(0,literal());
    case 0xb9ad6: return move(1,load(field(),2));
    case 0xb9ada: return move(0,load(field(),1),8);
    case 0xb9ade: return relative(r.sr&Negative);
    case 0xb9ae2: return add(1,r.d[0]);
    case 0xb9ae4: case 0xb9b00: return move(0,r.d[1]);
    case 0xb9ae6: case 0xb9b02: return keep(0,16);
    case 0xb9aea: case 0xb9b06: return compare(r.d[0],literal(),16);
    case 0xb9aee: return relative(r.sr&Carry);
    case 0xb9b0a: return relative(!(r.sr&Carry));
    case 0xb9af2: return change(1,literal(),false,16);
    case 0xb9af6: case 0xb9b12: return write_field(r.d[1],3,false,2);
    case 0xb9afc: {
        auto value=sum(0,r.d[0],8,true);
        next();assign(0,value,8);
        return {};
    }
    case 0xb9afe: return change(1,r.d[0],true,16);
    case 0xb9b0e: return change(1,literal(),true,16);
    case 0xb9afa: case 0xb9b16: return finish();

    // Scale the duration, reset the countdown and save the cursor
    // as a little-endian offset into the music bank.
    case 0xb9bce: return move(0,literal());
    case 0xb9bd2: return move(0,load(field(),1),8);
    case 0xb9bd6: return keep(5,16);
    case 0xb9bda: return product(5,r.d[0]);
    case 0xb9bdc: return write_field(r.d[5],3,false,2);
    case 0xb9be0: return finish();
    case 0xb9be2: return write_field(load(field(),2),3,true,2);
    case 0xb9be8: return move(5,r.a[4],32);
    case 0xb9bea: {
        const U base=immediate();
        next(true);
        U delta=sum(r.d[5],base,32,true);
        clocks(4);r.d[5]=delta;
        return {};
    }
    case 0xb9bf0: case 0xb9bf6: return write_field(r.d[5]);
    case 0xb9bf4: return shift(5,8,true);
    case 0xb9bfa: return track_flag();
    case 0xb9c00: return relative(!(r.sr&Zero));
    case 0xb9c04: return move(6,load(field(),1),8);
    case 0xb9c08: return relative(r.sr&Zero);
    case 0xb9c0c: return keep(6,16);
    case 0xb9c10: return change(6,1,true,16);
    case 0xb9c12: return cursor(5,r.a[3]);
    case 0xb9c14: return call();
    case 0xb9c18: return advance(3,immediate());
    case 0xb9c1e: return repeat(6);
    case 0xb9c22: return cursor(3,r.a[5]);
    case 0xb9c26: case 0xb9c2c: return write_field(literal());
    case 0xb9c24: case 0xb9c32: return finish();

    // Reconstruct the stream pointer for the next command or note.
    case 0xb9eba: return cursor(4,immediate());
    case 0xb9ec0: return move(0,literal());
    case 0xb9ec4: return move(1,r.d[0]);
    case 0xb9ec6: return move(5,r.d[0],32);
    case 0xb9ec8: return move(0,load(field(),1),8);
    case 0xb9ecc: return move(1,load(field(),1),8);
    case 0xb9ed0: return shift(1,8);
    case 0xb9ed2: return add(1,r.d[0]);
    case 0xb9ed4: return cursor(4,U(std::int16_t(r.d[1])));
    case 0xb9ed6: return advance(4,immediate());
    case 0xb9edc: return finish();
    default: throw std::logic_error("Unknown note continuation");
    }
}
} // namespace psii::timing
