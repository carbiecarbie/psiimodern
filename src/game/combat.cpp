// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/battle.h"

namespace psii::timing {
// Keep the original bus and interrupt boundaries between tiles. The
// fast entry fills all sixteen words of each tile on the first pass.
Step battle_presentation(Working& state,MainBus& bus,Presentation effect) {
    Display op{{state,bus}};
    switch(effect) {
    case Presentation::RevealTile: {
        const U command=(state.d[4]|0x4000)<<16;
        op.store(state.a[2],command,4);
        for(unsigned i=0;i<32;i+=2)
            op.store(state.a[3],op.load(state.a[0]+i,2),2);
        return op.next();
    }
    case Presentation::ShortHit: return op.write_field(op.literal()/2,2,false,2);
    case Presentation::HoldRound: return op.test(op.load(op.address(),2)|1);
    default: throw std::logic_error("Invalid battle presentation");
    }
}

Step Battle::combat() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,carry=r.sr&Carry;
    switch(r.pc) {
    // Start a battle: blank and clear the display, keep the field position in $C642/$C644,
    // then load the battle graphics, background rows and palette 47 ($103 adds its own rows).
    case 0x84d0: return interrupt_mask();
    case 0x84d4: case 0x8518: case 0x8524: return move(0,load(address(),2));
    case 0x84d8: return keep(0);
    case 0x84dc: return send(d[0],2);
    case 0x84e6: return point(6);
    case 0x84ec: case 0x84f0: case 0x84f4: case 0x84f8: case 0x84fc: case 0x8500: case 0x8514:
        return write_word(6,literal());
    case 0x8504: return send(literal(),2);
    case 0x850c: return move(7,load(r.a[6],2));
    case 0x850e: return filter(7);
    case 0x8512: case 0x8578: return branch(!zero);
    case 0x851c: case 0x8528: return filter(0);
    case 0x8520: case 0x852c: return publish(d[0],2);
    case 0x8530: case 0x8544: return send(immediate(),4);
    case 0x853a: case 0x854e: return point(0);
    case 0x8558: case 0x8580: return point(1);
    case 0x855e: case 0x8586: return move(0,immediate(),32);
    case 0x8564: case 0x858c: return move(1,39,32);
    case 0x8566: return move(2,15,32);
    case 0x856c: return move(0,47,32);
    case 0x8572: return compare_local();
    case 0x857a: return publish(literal(),2);
    case 0x858e: return move(2,13,32);

    // Clear the battle work areas, both reward pools and window state, prepare the roster
    // at $0796 and reset the phase, the fight flags and the effect counters.
    case 0x8594: case 0x85a6: return point(6);
    case 0x859a: case 0x85ac: case 0x85bc: case 0x85d0: return move(7,0,32);
    case 0x859c: case 0x85ae: case 0x85be: case 0x85d2: return move(6,literal());
    case 0x85a0: case 0x85b2: case 0x85c2: case 0x85d6: return append(6,d[7],4);
    case 0x85a2: case 0x85b4: case 0x85c4: case 0x85d8: return repeat(6);
    case 0x85b8: case 0x85cc: return local_point(6);
    case 0x85dc: case 0x85e2: return publish(literal(),2);
    case 0x85e8: return cursor(0,immediate());
    case 0x85ee: return publish(r.a[0],4);
    case 0x85f2: return move(0,0,32);
    case 0x85f4: case 0x85f8: case 0x85fc: case 0x8600: case 0x8604: case 0x8608: case 0x860c:
    case 0x8610: case 0x8614: case 0x8618: case 0x861c: case 0x8620: return publish(d[0],2);

    // One battle in eight (never formation $103) opens with an enemy round ($CC0A). Adjust
    // stored commands, keep the member records at $C900, queue windows and battle music.
    case 0x8624: return compare_local();
    case 0x862a: case 0x8634: case 0x8698: return branch(zero);
    case 0x8630: return filter(0);
    case 0x8636: return move(0,1,32);
    case 0x8638: return register_bit(0,Bit::Toggle);
    case 0x863c: case 0x8644: case 0x8648: case 0x8688: case 0x868c: return publish(d[0],2);
    case 0x8640: return publish(d[0],1);
    case 0x8650: return local_point(0);
    case 0x8654: return local_point(1);
    case 0x8668: case 0x8670: return notice();
    case 0x8678: return publish(literal(),2);
    case 0x867e: return move(0,0,32);
    case 0x8680: case 0x8684: return publish(d[0],4);
    case 0x8690: case 0x869a: return move(0,literal());
    case 0x8694: return test(load(address(),1),8);
    case 0x86aa: return test(load(address(),2));
    case 0x86ae: return branch(!zero);
    case 0x86b0: return move(0,load(address(),2));
    case 0x86b4: return combine(0,d[0]|literal());
    case 0x86b8: return send(d[0],2);
    case 0x86be: return interrupt_mask();

    // Turn the display on, fade in and reveal the scene over 64 updates while objects run.
    // Formation $103 selects effect 2. Formations below $102 queue four more windows.
    case 0x86c6: return point(2);
    case 0x86cc: return point(3);
    case 0x86d2: case 0x86ec: return point(1);
    case 0x86d8: return move(5,63,32);
    case 0x86de: return publish(literal(),1);
    case 0x86e8: return reveal_registers(false);
    case 0x86f2: return move(1,0,32);
    case 0x86f4: return move(0,16,32);
    case 0x86fa: return repeat(0);
    case 0x870a: return reveal_registers(true);
    case 0x870e: return move(0,immediate(),32);
    case 0x8714: return move(7,literal());
    case 0x871c: return quick_advance(1,1);
    case 0x871e: return repeat(5);
    case 0x8722: case 0x8730: return compare_local();
    case 0x8728: return branch(!zero);
    case 0x872a: return publish(literal(),2);
    case 0x8736: return branch(!carry);
    case 0x8738: case 0x8740: return notice();

    // Battle loop: each update runs objects, the turn routine $EADA, windows and colors. A
    // new press other than Start stops automatic fighting after the round.
    case 0x874c: return publish(literal(),1);
    case 0x8756: return point(1);
    case 0x875c: return move(1,0,32);
    case 0x875e: return move(0,16,32);
    case 0x8764: return repeat(0);
    case 0x8784: return move(0,load(address(),1),8);
    case 0x8788: return keep(0);
    case 0x878c: case 0x8792: case 0x87a0: case 0x87a8: return branch(zero);
    case 0x878e: return test(load(address(),2));
    case 0x8794: return publish(literal(),2);
    case 0x879a: case 0x87a2: return compare_panel_key();

    // Defeat screen: defeat music, fade out, then rebuild the picture from the battle
    // graphics with color 11 removed ($88B4), a new background and palette 1.
    case 0x87ac: return publish(literal(),1);
    case 0x87b2: case 0x8838: return move(0,immediate(),32);
    case 0x87b8: return move(7,literal());
    case 0x87c4: case 0x87da: case 0x882e: case 0x8846: return interrupt_mask();
    case 0x87c8: return move(0,load(address(),2));
    case 0x87cc: return keep(0);
    case 0x87d0: return send(d[0],2);
    case 0x87de: return point(4);
    case 0x87e4: case 0x8824: return point(0);
    case 0x87f2: return point(6);
    case 0x87f8: case 0x87fc: case 0x8800: case 0x8804: case 0x8808: case 0x880c:
        return write_word(6,literal());
    case 0x8810: return publish(literal(),2);
    case 0x8816: return write_word(6,load(address(),2));
    case 0x881a: return send(immediate(),4);
    case 0x8832: return point(1);
    case 0x883e: return move(1,39,32);
    case 0x8840: return move(2,27,32);
    case 0x884a: return move(0,1,32);

    // Show the defeat message and wait up to 1,800 updates or for B or C. Then return
    // through the slot the field or the battle inherited, back to mode selection.
    case 0x8850: return move(0,literal());
    case 0x8854: case 0x8858: return publish(d[0],2);
    case 0x885c: case 0x8862: case 0x8868: case 0x886e: case 0x8874: return publish(literal(),2);
    case 0x887a: return move(0,load(address(),2));
    case 0x887e: return combine(0,d[0]|literal());
    case 0x8882: return send(d[0],2);
    case 0x8888: return interrupt_mask();
    case 0x8894: return publish(literal(),1);
    case 0x88a2: return increment(-1);
    case 0x88a6: case 0x88b0: return branch(zero);
    case 0x88a8: return move(0,load(address(),1),8);
    case 0x88ac: return keep(0);

    // Recolor a decompressed picture of $1801 bytes at $FF0000: each pixel of color 11
    // becomes color 0. The ending uses the same pass.
    case 0x88b4: return point(0);
    case 0x88ba: return move(1,literal());
    case 0x88be: case 0x88ce: return move(0,load(r.a[0],1),8);
    case 0x88c0: case 0x88d0: return keep(0);
    case 0x88c4: case 0x88d4: return compare(d[0],literal());
    case 0x88c8: case 0x88d8: return branch(!zero);
    case 0x88ca: case 0x88da: return mask_at(0,false,1,false);
    case 0x88de: return quick_advance(0,1);
    case 0x88e0: return repeat(1);
    default: throw std::logic_error("Unknown combat continuation");
    }
}
} // namespace psii::timing
