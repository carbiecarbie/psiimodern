// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/music.h"

namespace psii::timing {
Step Music::instruments() {
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // An effect borrowed a channel. Reload the underlying music voice
    // through the same single-channel entry as the command reader.
    case 0xba776: return cursor(6,r.a[3]);
    case 0xba778: return advance(3,-immediate());
    case 0xba77e: return track_flag(Bit::Clear);
    case 0xba784: return move(0,load(field(),1),8);
    case 0xba788: return keep(0,16);
    case 0xba78c: return point(0);
    case 0xba792: case 0xba796: return call();
    case 0xba79a: return cursor(3,r.a[6]);
    case 0xba79c: return finish();

    // Set release rates, key off channels, attenuate both FM banks and
    // silence the four PSG voices. The PSG values come from the ROM.
    case 0xba79e: case 0xba7cc: return move(0,literal());
    case 0xba7a2: case 0xba7d0: return move(1,literal());
    case 0xba7a6: return move(7,3,32);
    case 0xba7a8: case 0xba7c2: case 0xba7dc: case 0xba7e0: return call();
    case 0xba7ac: case 0xba7e4: return add(0,4);
    case 0xba7ae: case 0xba7ee: return repeat(7);
    case 0xba7b4: case 0xba7d4: return move(7,literal());
    case 0xba7b8: return move(6,6,32);
    case 0xba7ba: return move(0,literal(),8);
    case 0xba7be: return move(1,literal(),8);
    case 0xba7c6: return change(1,1);
    case 0xba7c8: case 0xba7e6: return repeat(6);
    case 0xba7d8: return move(6,literal());
    case 0xba7ea: return change(0,literal(),true,16);
    case 0xba7f4: return point(0);
    case 0xba7fa: case 0xba800: case 0xba806: case 0xba80c: return copy_absolute(take(0));
    case 0xba7b2: case 0xba7f2: case 0xba812: return finish();

    // Hold the bus for a whole instrument. Read register numbers from
    // one table and settings from another. Remember the algorithm, stereo
    // and levels even when the current sound effect suppresses a write.
    case 0xba832: return move(6,25,32);
    case 0xba834: return point(1);
    case 0xba83a: return call();
    case 0xba83e: return move(0,take(1),8);
    case 0xba840: return move(1,take(0),8);
    case 0xba842: case 0xba848: case 0xba84e: case 0xba854: case 0xba85a: case 0xba860:
        return compare(r.d[0],literal());
    case 0xba846: case 0xba84c: case 0xba852: case 0xba858: case 0xba85e: case 0xba864:
        return branch(zero);
    case 0xba866: return track_flag();
    case 0xba86c: return branch(!zero);
    case 0xba86e: return call();
    case 0xba872: return repeat(6);
    case 0xba876: return send(literal(),2);
    case 0xba87e: return move(3,load(field(),1),8);
    case 0xba882: return branch(zero);
    case 0xba884: return relative();
    case 0xba888: return finish();
    case 0xba88a: case 0xba890: case 0xba896: case 0xba89c: case 0xba8a2: case 0xba8a8:
        return write_field(r.d[1]);
    case 0xba88e: case 0xba894: case 0xba89a: case 0xba8a0: case 0xba8a6: case 0xba8ac:
        return branch(true);

    // The algorithm chooses which operators contribute directly to the
    // output. The volume adjustment affects only those operators.
    case 0xba8ae: return move(5,load(field(),1),8);
    case 0xba8b2: return keep(5,16);
    case 0xba8b6: return shift(5,2);
    case 0xba8b8: return select(W(r.d[5]),0xba8bc,8,false);
    case 0xba8bc: case 0xba8c0: case 0xba8c4: case 0xba8c8:
    case 0xba8cc: case 0xba8d0: case 0xba8d4: case 0xba8d8: return relative();
    case 0xba8dc: case 0xba8ea: case 0xba8f8: case 0xba906: return move(0,literal(),8);
    case 0xba8e0: case 0xba8ee: case 0xba8fc: case 0xba90a: return move(1,r.d[3],8);
    case 0xba8e2: case 0xba8f0: case 0xba8fe: case 0xba90c: return change(1,load(field(),1));
    case 0xba8e6: case 0xba8f4: case 0xba902: case 0xba910: return call();
    case 0xba914: return finish();

    // Key-on sets all four operator bits. Key-off sends the channel alone.
    case 0xba916: case 0xba954: return track_flag();
    case 0xba91c: case 0xba95a: return relative(!zero);
    case 0xba920: case 0xba95e: return move(6,literal());
    case 0xba924: case 0xba962: return move(6,load(field(),1),8);
    case 0xba928: case 0xba966: return relative(zero);
    case 0xba92c: case 0xba96a: return change(6,1,true);
    case 0xba92e: case 0xba96c: return cursor(5,r.a[3]);
    case 0xba930: case 0xba94c: case 0xba96e: case 0xba986: return call();
    case 0xba934: case 0xba972: return offset(3,literal());
    case 0xba938: case 0xba976: return repeat(6);
    case 0xba93c: case 0xba97a: return cursor(3,r.a[5]);
    case 0xba940: case 0xba97e: return move(0,literal(),8);
    case 0xba944: case 0xba982: return move(1,load(field(),1),8);
    case 0xba948: return combine(1,r.d[1]|literal());
    case 0xba93e: case 0xba950: case 0xba952: case 0xba97c: case 0xba98a: return finish();
    default: throw std::logic_error("Unknown instrument continuation");
    }
}

Step Music::output() {
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // The instrument writer already holds the bus. Ordinary writes must
    // first check channel ownership and acquire it. The second bank tests
    // status before selecting the register but does not branch on it.
    case 0xba98c: case 0xba9ec: case 0xba9f6: case 0xbaa04: return track_flag();
    case 0xba992: return branch(!zero);
    case 0xba9f2: case 0xba9fc: case 0xbaa0a: return relative(!zero);
    case 0xba994: case 0xbaa00: return change(0,load(field(),1));
    case 0xba9be: case 0xbaa4c: return move(2,load(field(),1),8);
    case 0xba9c2: case 0xbaa50: return register_flag(2,true);
    case 0xba9c6: case 0xbaa54: return change(0,r.d[2]);
    case 0xbaa0e: case 0xbaa56: return call();

    // Poll the FM chip at the actual strobe. Z80 progress and busy
    // status are determined by this machine's bus on every retry.
    case 0xba998: case 0xba9aa: case 0xba9c8: case 0xba9d8: case 0xbaa12:
    case 0xbaa24: case 0xbaa36: case 0xbaa5a: case 0xbaa6a: case 0xbaa7c:
        return move(2,load(absolute(),1),8);
    case 0xba99e: case 0xba9b0: case 0xba9ce: case 0xba9de: case 0xbaa18:
    case 0xbaa2a: case 0xbaa3c: case 0xbaa60: case 0xbaa70: case 0xbaa82:
        return register_flag(2);
    case 0xba9a2: case 0xba9b4: case 0xba9e2: case 0xbaa1c: case 0xbaa2e:
    case 0xbaa40: case 0xbaa74: case 0xbaa86: return branch(!zero);
    case 0xba9a4: case 0xba9d2: case 0xbaa1e: case 0xbaa64: return send(r.d[0]);
    case 0xba9b6: case 0xba9e4: case 0xbaa30: case 0xbaa76: return send(r.d[1]);
    case 0xbaa42: case 0xbaa88: return send(literal(),2);
    case 0xba9bc: case 0xba9ea: case 0xbaa4a: case 0xbaa90: return finish();

    // A grant alone is insufficient. If the drum player is between
    // writes, release the bus, wait five short delays and try again.
    case 0xbaa92: case 0xbaab0: return send(literal(),2);
    case 0xbaa9a: case 0xbaaa4: return system_flag();
    case 0xbaaa2: return branch(!zero);
    case 0xbaaac: return relative(zero);
    case 0xbaab8: case 0xbaaba: case 0xbaabc: case 0xbaabe: case 0xbaac0: return next();
    case 0xbaac2: return branch(true);
    case 0xbaac4: return finish();
    default: throw std::logic_error("Unknown sound port continuation");
    }
}
} // namespace psii::timing
