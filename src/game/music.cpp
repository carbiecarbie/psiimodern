// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/music.h"

namespace psii {
Step music_step(Routine owner,Working& state,MainBus& bus) {
    timing::Music sound{{state,bus}};
    if(owner==Routine::Upload) return sound.upload();
    if(owner==Routine::Request) return sound.request();
    if(owner==Routine::Driver) return sound.update();
    if(owner==Routine::Sequence) return sound.sequence();
    if(owner==Routine::Command) return sound.command();
    throw std::logic_error("No registered implementation");
}

namespace timing {
// Keep the bus for the entire upload. A bad read-back retries the write
// with the same byte before either the counter or destination advances.
Step Music::upload() {
    switch(r.pc) {
    case 0x5db8:case 0x5df0:case 0x5df2:case 0x5df4:case 0x5df6: return next();
    case 0x5dba:case 0x5dc2:case 0x5de8:case 0x5df8:case 0x5e00:
        return send(literal(),2);
    case 0x5dca: return point(0);
    case 0x5dd0: return point(1);
    case 0x5dd6: return move(0,literal());
    case 0x5dda: return move(1,take(0),8);
    case 0x5ddc: return store_byte(r.a[1],B(r.d[1]));
    case 0x5dde: return compare(r.d[1],load(r.a[1],1));
    case 0x5de0: return branch(!(r.sr&Zero));
    case 0x5de2:
        next(true);
        clocks(4);
        ++r.a[1];
        return {};
    case 0x5de4: return repeat(0);
    case 0x5e08: return finish();
    default: throw std::logic_error("Invalid upload continuation");
    }
}

Step Music::sequence() {
    // Five readers distinguish notes from commands. Each command calls
    // one of 32 executable slots. An ordinary return consumes one more
    // byte. A stopped track already bypassed that read at $BA1FA.
    switch(r.pc) {
    case 0xb9ede: return change(5,literal(),true);
    case 0xb9ee2: return keep(5,32);
    case 0xb9ee8: return shift(5,2);
    case 0xb9eea: return select(W(r.d[5]),0xb9ef2,32,true);
    case 0xb9eee: return move(5,take(),8);
    case 0xb9ef0: case 0xba1fc: return finish();
    default: throw std::logic_error("Unknown command reader");
    }
}

Step Music::command() {
    if(r.pc>=0xb9ef2 && r.pc<0xb9f72 && (r.pc-0xb9ef2)%4==0)
        return relative();
    if(r.pc>=0xba1fe) return stream_control();
    if(r.pc>=0xba06a) return channel_control();
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Restart the music or clear the active flags. The two paths silence
    // the channels at different times and clear different parts of RAM.
    case 0xb9f72: return move(0,take(),8);
    case 0xb9f74: return relative(zero);
    case 0xb9f78: case 0xb9f82: case 0xb9fbe: case 0xb9fd6: return point(0);
    case 0xb9f7e: case 0xb9fdc: {
        const auto action=r.pc==0xb9f7e?Bit::Clear:Bit::Set;
        B bit=literal();
        return flag(r.a[0],bit,action);
    }
    case 0xb9f88: case 0xb9fc4: return move(0,0,32);
    case 0xb9f8a: case 0xb9fc6: return move(6,literal());
    case 0xb9f8e: return cursor(1,r.a[0]);
    case 0xb9f90: return move(5,literal());
    case 0xb9f94: return append(1,r.d[0],4);
    case 0xb9f96: return repeat(5);
    case 0xb9f9a: case 0xb9fcc: return advance(0,immediate());
    case 0xb9fa0: case 0xb9fd2: return repeat(6);
    case 0xb9fa4: case 0xb9fba: return call();
    case 0xb9fa8: return move(0,load(absolute(),1),8);
    case 0xb9fae: return change(0,literal(),true);
    case 0xb9fb2: return relative(r.sr&Carry);
    case 0xb9fb6: return relative(true,Exit::Tail);
    case 0xb9fca:
        flags(r.d[0],16);r.output=W(r.d[0]);
        store(r.a[0],r.d[0],2);
        return next();

    // A queued request, two track parameters or a shared tempo reload.
    // The tempo reads the same byte twice and advances only once.
    case 0xb9fe2: case 0xb9ffa: return copy_absolute(take());
    case 0xb9fea: case 0xb9fee: return write_field(take(),3,true);
    case 0xb9ff4: return copy_absolute(load(r.a[4],1));

    // Copy the three parameters to the following linked channels.
    case 0xba00e: return move(5,literal());
    case 0xba012: return move(5,take(),8);
    case 0xba014: return write_field(r.d[5]);
    case 0xba018: return relative(zero);
    case 0xba01c: return cursor(6,r.a[3]);
    case 0xba01e: return change(5,2,true,16);
    case 0xba020: return offset(6,literal());
    case 0xba024: case 0xba02a: case 0xba030: return write_field(load(field(),1),6,true);
    case 0xba036: return repeat(5);

    // Look ahead without consuming the byte. One form also keys off.
    case 0xba03c: case 0xba04c: {
        B boundary=literal();
        return compare(load(r.a[4],1),boundary);
    }
    case 0xba040: case 0xba050: return relative(!(r.sr&Carry));
    case 0xba054: return call();
    case 0xba044: case 0xba058: return track_flag(Bit::Set);
    case 0xb9fe0: case 0xb9fe8: case 0xb9ff2: case 0xba000:
    case 0xba03a: case 0xba04a: case 0xba05e: return finish();
    default: throw std::logic_error("Unknown song command");
    }
}

Step Music::channel_control() {
    bool zero=r.sr&Zero;
    switch(r.pc) {
    // Silence and restore. The first inactive channel can switch the
    // longer scan into the shorter scan at its shared increment.
    case 0xba06a: case 0xba114: return copy_absolute(take());
    case 0xba070: case 0xba086: case 0xba0b6: case 0xba0e4: return relative(zero);
    case 0xba074: case 0xba0d2: return cursor(6,r.a[3]);
    case 0xba076: case 0xba0aa: case 0xba0d4: case 0xba104: return point(3);
    case 0xba07c: case 0xba0da: return move(6,literal());
    case 0xba080: case 0xba08a: case 0xba0b0: case 0xba0de: case 0xba0e8: return track_flag();
    case 0xba090: case 0xba0ee: return relative(!zero);
    case 0xba094: case 0xba0c0: return move(3,literal());
    case 0xba098: case 0xba0c4: return change(3,load(field(),1),true);
    case 0xba09c: case 0xba0c8: case 0xba0f6: return call();
    case 0xba0a0: case 0xba0fa: return advance(3,immediate());
    case 0xba0a6: case 0xba100: return repeat(6);
    case 0xba0ba: case 0xba16a: return track_flag(Bit::Set);
    case 0xba0cc: case 0xba110: return cursor(3,r.a[6]);
    case 0xba0ce: return relative();
    case 0xba0f2: return move(3,load(field(),1),8);
    case 0xba10a: case 0xba162: return track_flag(Bit::Clear);

    // Change selected bits of stereo and modulation control.
    case 0xba11c: case 0xba132: return move(1,load(field(),1),8);
    case 0xba120: case 0xba136: return keep(1);
    case 0xba124: case 0xba13a: return combine(1,r.d[1]&take());
    case 0xba126: case 0xba13c: return write_field(r.d[1]);
    case 0xba12a: case 0xba140: return move(0,literal(),8);
    case 0xba12e: case 0xba144: return relative(true,Exit::Tail);
    case 0xba152: return send(literal());
    case 0xba15c: return move(0,take(),8);
    case 0xba15e: return relative(!zero);

    // Look up the voice once. Preserve its start when applying it to
    // several channels. An effect can also re-enter at the single load.
    case 0xba172: return move(0,take(),8);
    case 0xba174: return write_field(r.d[0]);
    case 0xba178: return keep(0,16);
    case 0xba17c: return point(0);
    case 0xba182: case 0xba1a4: return call();
    case 0xba186: return move(7,literal());
    case 0xba18a: return move(7,load(field(),1),8);
    case 0xba18e: return relative(zero);
    case 0xba192: return change(7,1,true);
    case 0xba194: return cursor(5,r.a[3]);
    case 0xba196: return cursor(6,r.a[0]);
    case 0xba198: case 0xba19e: return write_field(load(field(5),1),3,true);
    case 0xba1a8: return offset(3,literal());
    case 0xba1ac: return cursor(0,r.a[6]);
    case 0xba1ae: return repeat(7);
    case 0xba1b2: return cursor(3,r.a[5]);
    case 0xba1b6: case 0xba1c0: return relative(true,Exit::Tail);
    case 0xba1ba: return move(3,take(),8);
    case 0xba1bc: return write_field(r.d[3]);

    // Both stop commands share the second store. Restore a displaced
    // voice for effects, then discard only the command reader's return.
    case 0xba1c6: case 0xba1ce: return send(literal());
    case 0xba1d6: return move(0,0,32);
    case 0xba1d8: return write_field(r.d[0]);
    case 0xba1dc: return send(r.d[0]);
    case 0xba1e2: case 0xba1f6: return call();
    case 0xba1e6: return track_flag(Bit::Set);
    case 0xba1ec: return test(load(absolute(),1),8);
    case 0xba1f2: return relative(zero);
    case 0xba1fa: {
        const U inner=load(r.ssp,4);
        r.ssp+=4;
        move(0,inner,32);
        return {Exit::Discard};
    }
    case 0xba112: case 0xba11a: case 0xba15a: case 0xba168:
    case 0xba170: case 0xba1b4: case 0xba1c4: return finish();
    default: throw std::logic_error("Unknown channel command");
    }
}

Step Music::stream_control() {
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    case 0xba1fe: return move(0,take(),8);
    case 0xba200: return keep(0);
    case 0xba204: return send(r.d[0]);
    case 0xba20c: case 0xba212: case 0xba272: return write_field(take(),3,true);

    // Link and repeat commands use little-endian offsets, relative
    // to the second byte. Repeat counters belong to the track.
    case 0xba218: return move(1,0,32);
    case 0xba21a: case 0xba22a: case 0xba240: case 0xba242: return move(0,take(),8);
    case 0xba21c: return keep(0,16);
    case 0xba220: return move(1,load(r.a[4],1),8);
    case 0xba222: return shift(1,8);
    case 0xba224: return add(1,r.d[0]);
    case 0xba226: return offset(4,r.d[1]);
    case 0xba22c: return move(1,take(),8);
    case 0xba22e: return test(load(indexed(3),1),8);
    case 0xba232: return relative(!zero);
    case 0xba236: {
        B count=r.d[1];
        r.output=count;
        U slot=indexed(3);
        flags(count,8);
        store(slot,count,1);
        return next();
    }
    case 0xba23a: return adjust(indexed(3),1,true,true);
    case 0xba23e: return branch(!zero);

    // A subpattern has its own cursor stack, separate from the CPU's.
    case 0xba246: case 0xba25c: return move(0,load(field(),1),8);
    case 0xba24a: return keep(0,32);
    case 0xba250: return change(0,4,true);
    case 0xba252: {
        U v=r.a[4];
        r.output=v>>16;
        U slot=indexed(3);
        r.sr=(r.sr&~Negative)|((v>>31)?Negative:0);
        if(v>>16) r.sr&=~Zero;
        store(slot,v>>16,2);
        flags(v,16);
        store(slot+2,v,2,false,true);
        flags(v,32);
        return next(false,false);
    }
    case 0xba256: case 0xba26c: return write_field(r.d[0]);
    case 0xba25a: return branch(true);
    case 0xba260: return cursor(4,load(indexed(3),4));
    case 0xba264: return advance(4,immediate());
    case 0xba26a: return change(0,4);

    // Transposition, note flags, relative volume and per-operator pitch.
    case 0xba278: return move(0,take(),8);
    case 0xba27a: return adjust(field(),r.d[0]);
    case 0xba280: case 0xba296: return test(take(),8);
    case 0xba282: case 0xba298: return relative(zero);
    case 0xba286: case 0xba29c: case 0xba2ba: return track_flag(Bit::Set);
    case 0xba28e: case 0xba2a4: return track_flag(Bit::Clear);
    case 0xba2ac: return move(3,take(),8);
    case 0xba2ae: return adjust(field(),r.d[3]);
    case 0xba2b2: return move(3,load(field(),1),8);
    case 0xba2b6: case 0xba2f6: return relative(true,Exit::Tail);
    case 0xba2c0: return point(0);
    case 0xba2c6: return point(1);
    case 0xba2cc: return move(5,3,32);
    case 0xba2ce: return move(0,take(),8);
    case 0xba2d0: return shift(0,1);
    case 0xba2d2: return append(0,load(indexed(1),2),2);
    case 0xba2d6: return repeat(5);
    case 0xba2e4: return move(1,load(field(),1),8);
    case 0xba2e8: return keep(1);
    case 0xba2ec: return combine(1,r.d[1]|take());
    case 0xba2ee: return write_field(r.d[1]);
    case 0xba2f2: return move(0,literal(),8);
    case 0xba20a: case 0xba210: case 0xba216: case 0xba228: case 0xba244:
    case 0xba270: case 0xba276: case 0xba27e: case 0xba28c: case 0xba294:
    case 0xba2a2: case 0xba2aa: case 0xba2da: return finish();
    default: throw std::logic_error("Unknown stream command");
    }
}
} // namespace timing
} // namespace psii
