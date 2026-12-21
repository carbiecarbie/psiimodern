// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/display.h"

namespace psii::timing {
// The renderer consumes the window queue and the layout reader claims
// its front request only once. Phase zero fills the template, phase one
// can install a cursor and subsequent visits continue at phase two.
Step Display::layout() {
    if(r.pc>=0x11010) return panel_exit();
    if(r.pc>=0x10618) return choice_panels();
    if(r.pc>=0xffd8) return detail_panels();
    if(r.pc>=0xf7c2) return party_panels();
    if(r.pc>=0xf5ee) return relative(); // one jump per physical table slot
    const bool zero=r.sr&Zero;
    const W key=r.d[0];
    switch(r.pc) {
    case 0xf5ac: return test(load(address(),2));
    case 0xf5b0: case 0xf5e6: return branch(zero);
    case 0xf5b2: return branch(r.sr&Negative);
    case 0xf5b4: return local_flag(Bit::Set);
    case 0xf5ba: return branch(!zero);
    case 0xf5bc: case 0xf5d2: return move(0,load(address(),2));
    case 0xf5c0:
        // Panel requests name one of 117 templates. The original mask
        // retains the entire low byte, including impossible higher keys.
        if(!valid_layout(key&255)) throw std::logic_error("Invalid claimed layout");
        return filter(0);
    case 0xf5c4:
        if(!valid_layout(key)) throw std::logic_error("Invalid new layout");
        return publish(key,2);
    case 0xf5c8: return publish(literal(),2);
    case 0xf5ce: return move(1,load(address(),2));
    // Check before either the shift or the mask can alias an index.
    // Keep the physical slot even when several share the same handler.
    case 0xf5d6:
        if(!valid_layout(key)) throw std::logic_error("Invalid layout index");
        return logical_shift(0,2);
    case 0xf5d8:
        if(!valid_layout_offset(key)) throw std::logic_error("Invalid scaled layout index");
        return filter(0);
    case 0xf5dc:
        if(!valid_layout_offset(key) || r.prefetch!=16)
            throw std::logic_error("Invalid layout slot");
        return dispatch_offset(key,true);
    case 0xf5e0: return compare_local();
    case 0xf5e8: return increment(1);
    case 0xf5ec: return finish();
    default: throw std::logic_error("Unknown layout phase");
    }
}

// The small confirmation panels accept either action. The selection
// path gives confirm priority, stores the cursor and returns its value.
// Cancelling restores the request key from the exposed window record.
Step Display::panel_exit() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    case 0x11010: case 0x11028: return move(0,load(address(),1),8);
    case 0x11014: case 0x1102c: case 0x11048: return keep(0);
    case 0x11018: case 0x11030: case 0x1104c: return branch(zero);
    case 0x1101a: return publish(literal(),2);
    case 0x11020: case 0x11036: return publish(literal(),1);
    case 0x11026: case 0x11058: case 0x1105e: return finish();
    case 0x11032: case 0x1103e: return publish(d[1],2);
    case 0x1103c: return move(1,0,32);
    case 0x11042: return move(1,load(address(),1),8);
    case 0x11046: return write_word(0,d[1]);
    case 0x1104e: return test(load(address(),2));
    case 0x11052: return branch(!zero);
    case 0x11054: case 0x1105a: return increment(1);

    // Confirm wins when both edges arrive together. The caller can
    // enter at $11064 with its own close count already in D1.
    case 0x11060: return move(1,literal());
    case 0x11064: return move(0,load(address(),1),8);
    case 0x11068: return register_flag(0);
    case 0x1106c: return branch(zero);
    case 0x1106e: return publish(literal(),1);
    case 0x11074: return publish(literal(),2); // Release the active panel.
    case 0x1107a: return move(1,0,32);
    case 0x1107c: return move(1,load(address(),1),8);
    case 0x11080: return write_word(0,d[1]); // Save the row, without its limit.
    case 0x11082: return finish();
    case 0x11084: return register_flag(0); // Cancel, or leave the panel open.
    case 0x11088: return branch(zero);
    case 0x1108a: return publish(literal(),1);

    // Recover the key of the exposed panel. Each record takes 16 bytes.
    // Apply only the low three count bits to the address calculation.
    case 0x11090: return publish(d[1],2);
    case 0x11094: return local_point(1);
    case 0x11098: return filter(1);
    case 0x1109c: return logical_shift(1,4);
    case 0x1109e:
        // Widen before subtraction, including the most negative word.
        next(true);
        clocks(2);clocks(2);
        r.a[1]-=std::int16_t(d[1]);
        return {};
    case 0x110a0: return move(1,load(address(),2));
    case 0x110a4: return logical_shift(1,4);
    case 0x110a6: return offset(1,d[1]);
    case 0x110a8: return publish(load(r.a[1],2),2);

    // Leave the inner question first. A single cancel changes only one level.
    case 0x110ac: return move(1,0,32);
    case 0x110ae: return test(load(address(),2));
    case 0x110b2: return branch(zero);
    case 0x110b4: return increment(-1); // Inner question.
    case 0x110b8: return finish();
    case 0x110ba: return increment(-1); // Main choice.
    case 0x110be: return finish();
    case 0x110c0: return move(1,literal()); // Also called directly to close one panel.
    case 0x110c4: return branch(true);

    // The shared full close clears both levels of menu progress.
    // The request encodes how many actual records must be removed.
    case 0x110c6: return move(0,0,32);
    case 0x110c8: case 0x110cc: case 0x110d0: case 0x110d4:
    case 0x110d8: case 0x110dc: case 0x110e8: return publish(d[0],2);
    case 0x110e0: return move(0,load(address(),2));
    case 0x110e4: return combine(0,d[0]|literal(),16);
    case 0x110ec: return finish();
    default: throw std::logic_error("Unknown panel exit");
    }
}

// Prepare the party roster, item and technique lists and message panels.
// A selection can open another list or turn the page. Acknowledging
// a message depends on its end marker, the timer and the new press.
Step Display::party_panels() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Phase tests, shared continuations and local counted copies
    case 0xf7c2: case 0xf9d4: case 0xfbf2: case 0xfca8: case 0xff9a: return test(load(address(),2));
    case 0xf7d2: case 0xf7f4: case 0xf88a: case 0xf984: case 0xfa12: case 0xfa34:
    case 0xfafa: case 0xfc18: case 0xfc3e: case 0xfc8a: case 0xfccc: case 0xfd78:
    case 0xfdd8: case 0xfe50: case 0xff46: return test(d[1],8);
    case 0xf7d8: case 0xf800: case 0xf8b0: case 0xf996: case 0xfa18: case 0xfa44:
    case 0xfb00: case 0xfc1e: case 0xfc44: case 0xfc90: case 0xfcd2: case 0xfde2:
    case 0xfe7e: case 0xff58: return change(1,1,true,16);
    case 0xf7d4: case 0xf7da: case 0xf7f6: case 0xf802: case 0xf822: case 0xf88c:
    case 0xf8b2: case 0xf8f4: case 0xf8f8: case 0xf986: case 0xf998: case 0xf9d8:
    case 0xfa14: case 0xfa1a: case 0xfa36: case 0xfa46: case 0xfafc: case 0xfb02:
    case 0xfb60: case 0xfb7e: case 0xfb88: case 0xfb96: case 0xfbc6: case 0xfbd2:
    case 0xfbf6: case 0xfc1a: case 0xfc20: case 0xfc40: case 0xfc46: case 0xfc8c:
    case 0xfc92: case 0xfcac: case 0xfcce: case 0xfcd4: case 0xfdda: case 0xfde4:
    case 0xfe52: case 0xfe80: case 0xfec4: case 0xfec8: case 0xff48: case 0xff5a:
    case 0xff9e: return branch(!zero);
    case 0xf7c6: case 0xf8ec: case 0xf952: case 0xf9ca: case 0xf9d0: case 0xfac4:
    case 0xfba6: case 0xfbf0: case 0xfc08: case 0xfc64: case 0xfc82: case 0xfcc2:
    case 0xfd1c: case 0xfd7a: case 0xfebc: case 0xff90: case 0xff96: return branch(zero);
    case 0xfb6a: return relative(zero);
    case 0xfaca: case 0xfb9c: case 0xfd22: case 0xfdbe: case 0xfe38: return branch(r.sr&Negative);
    case 0xf94e: case 0xfbd8: return branch(!(r.sr&Negative));
    case 0xf8a6: case 0xf8ce: case 0xfe74: case 0xfe9e: return branch(r.sr&Carry);
    case 0xf7c8: case 0xf7cc: case 0xf828: case 0xf8e4: case 0xf9c2: case 0xfa3e:
    case 0xfa5c: case 0xfae0: case 0xfaec: case 0xfb32: case 0xfca4: case 0xfd3a:
    case 0xfd5a: case 0xfd62: case 0xfd6c: case 0xfdfe: case 0xfe54: case 0xfeb4:
    case 0xff88: return call();
    case 0xf93a: case 0xf93e: case 0xfb80: case 0xfd0e: case 0xff0a: case 0xff0e: return local_call();
    case 0xf7fe: case 0xf8ae: case 0xfcf2: case 0xfcf8: case 0xfcfe: case 0xfde0:
    case 0xfe7c: return branch(true);
    case 0xf7f0: case 0xf992: case 0xfa30: case 0xfc3a: case 0xfcea: case 0xfd88:
    case 0xff54: return relative();
    case 0xf7e8: case 0xf810: case 0xf8dc: case 0xf9b6: case 0xfa28: case 0xfa54:
    case 0xfc2e: case 0xfc54: case 0xfca0: case 0xfce2: case 0xfd74: case 0xfd94:
    case 0xfdf2: case 0xfeac: case 0xff7c: return relative(true,Exit::Tail);
    case 0xf84a: case 0xf86c: case 0xf942: case 0xfa84: case 0xfdb2: case 0xfdd2:
    case 0xfe20: case 0xfe4a: case 0xff12: return repeat(0);
    case 0xf97e: case 0xff40: return repeat(2);
    case 0xfaf4: return repeat(5);
    case 0xf7d0: case 0xf7d6: case 0xf838: case 0xf888: case 0xf900: case 0xf920:
    case 0xf946: case 0xf982: case 0xf9d2: case 0xf9f0: case 0xfa10: case 0xfa16:
    case 0xfa42: case 0xfa6c: case 0xfaf8: case 0xfafe: case 0xfb54: case 0xfb78:
    case 0xfb82: case 0xfb90: case 0xfbcc: case 0xfbe6: case 0xfbfe: case 0xfc16:
    case 0xfc1c: case 0xfc42: case 0xfc88: case 0xfc8e: case 0xfcca: case 0xfcd0:
    case 0xfd4e: case 0xfdd6: case 0xfe0e: case 0xfe4e: case 0xfed0: case 0xfef0:
    case 0xff16: case 0xff44: case 0xff98: case 0xffb6: case 0xffd6: return finish();
    // Window, message and cursor state. Read request parameters at their original boundaries.
    case 0xf804: case 0xf856: case 0xfa48: case 0xfb08: case 0xfdba: case 0xfde6:
    case 0xfe2e: return move(0,load(address(),2));
    case 0xf898: case 0xf8b8: case 0xf90a: case 0xf922: case 0xf99e: case 0xf9e4:
    case 0xf9fa: case 0xfcee: case 0xfcf4: case 0xfcfa: case 0xfd00: case 0xfe62:
    case 0xfe86: case 0xfeda: case 0xfef2: case 0xff60: case 0xffaa: case 0xffc0:
        return move(1,load(address(),2));
    case 0xfa90: return move(5,load(address(),2));
    case 0xfb62: case 0xfb9e: case 0xfbe8: case 0xfc00: case 0xfc5c:
        return move(0,load(address(),1),8);
    case 0xfc78: case 0xfcb0: return move(1,load(address(),1),8);
    case 0xfd90: return move(0,load(address(),4),32);
    case 0xf7dc: case 0xf844: case 0xf8d0: case 0xf934: case 0xf9a6: case 0xfa1c:
    case 0xfa7e: case 0xfc22: case 0xfc48: case 0xfc94: case 0xfcd6: case 0xfdac:
    case 0xfe1a: case 0xfea0: case 0xff04: case 0xff68: return move(0,literal());
    case 0xf7e0: case 0xf808: case 0xf818: case 0xf824: case 0xf8d8: case 0xf9b2:
    case 0xf9be: case 0xfa20: case 0xfa4c: case 0xfc26: case 0xfc36: case 0xfc4c:
    case 0xfc98: case 0xfcda: case 0xfd80: case 0xfdea: case 0xfdfa: case 0xfea8:
    case 0xff78: case 0xff84: return move(1,literal());
    case 0xf7e4: case 0xf80c: case 0xf8c4: case 0xf8d4: case 0xf968: case 0xf9ae:
    case 0xfa24: case 0xfa50: case 0xfc2a: case 0xfc50: case 0xfc9c: case 0xfcde:
    case 0xfdee: case 0xfe94: case 0xfea4: case 0xff2a: case 0xff74: return move(2,literal());
    case 0xfb2a: case 0xfb2e: return publish(d[0],2);
    case 0xfc74: case 0xfcb4: return publish(d[1],2);
    case 0xf91c: case 0xfa0c: case 0xfeec: case 0xffd2: return publish(d[0],1);
    case 0xf8fa: case 0xf9da: case 0xfa6e: case 0xfb36: case 0xfb3c: case 0xfb42:
    case 0xfb48: case 0xfb4e: case 0xfb8a: case 0xfbae: case 0xfbb4: case 0xfbba:
    case 0xfbda: case 0xfbe0: case 0xfbf8: case 0xfc10: case 0xfc66: case 0xfcb8:
    case 0xfcc4: case 0xfd04: case 0xfd98: case 0xfe28: case 0xfeca: case 0xffa0:
        return publish(literal(),2);
    case 0xfb6e: case 0xfba8: case 0xfc0a: case 0xfc6c: return publish(literal(),1);
    case 0xf834: case 0xfa68: case 0xfe0a: return publish(load(r.a[0],2),2);
    case 0xf9ec: case 0xffb2: return publish(load(r.a[1],2),2);
    case 0xfe46: return increment(1);
    case 0xf902: case 0xfb98: case 0xfbd4: case 0xfed2: return increment(-1);
    case 0xf9f2: case 0xffb8: return increment(7);
    case 0xf81c: return compare_local();
    case 0xf8ee: case 0xfebe: return compare_panel_key();
    // Template and party record pointers. A record uses 64 bytes, a pair of technique lists 32.
    case 0xf7ec: case 0xf814: case 0xf82c: case 0xf84e: case 0xf8e0: case 0xf9ba:
    case 0xfa2c: case 0xfa58: case 0xfa60: case 0xfa88: case 0xfb04: case 0xfc32:
    case 0xfc58: case 0xfce6: case 0xfd7c: case 0xfdb6: case 0xfdf6: case 0xfe02:
    case 0xfe24: case 0xfeb0: case 0xff80: return local_point(0);
    case 0xf852: case 0xf872: case 0xf92a: case 0xf9e0: case 0xfa8c: case 0xfbc0:
    case 0xfd0a: case 0xfd34: case 0xfd48: case 0xfd8c: case 0xfd9e: case 0xfddc:
    case 0xfefa: case 0xffa6: return local_point(1);
    case 0xf840: case 0xf85a: case 0xf894: case 0xf8aa: case 0xf8b4: case 0xf906:
    case 0xf988: case 0xf99a: case 0xf9f6: case 0xfa7a: case 0xfda8: case 0xfdc0:
    case 0xfe16: case 0xfe32: case 0xfe5e: case 0xfe78: case 0xfe82: case 0xfed6:
    case 0xff4a: case 0xff5c: case 0xffbc: return local_point(2);
    case 0xfa94: case 0xfd50: return local_point(3);
    case 0xf83a: case 0xfa74: return point(1);
    case 0xfaba: case 0xfd12: return point(2);
    case 0xf7f8: case 0xf88e: case 0xf960: case 0xf98c: case 0xfa38: case 0xfda2:
    case 0xfe10: case 0xfe58: case 0xff22: case 0xff4e: return point(3);
    case 0xf974: case 0xff36: return point(4);
    case 0xf860: case 0xf89c: case 0xf8bc: case 0xf90e: case 0xf926: case 0xf9a2:
    case 0xf9fe: case 0xfa9a: case 0xfd54: case 0xfdc6: case 0xfe3a: case 0xfe66:
    case 0xfe8a: case 0xff64: return logical_shift(1,6);
    case 0xfede: case 0xfef6: case 0xffc4: return logical_shift(1,5);
    case 0xfb0e: return logical_shift(0,4);
    case 0xf95e: case 0xf9e8: case 0xffae: return logical_shift(1,4);
    case 0xff20: return logical_shift(1,3);
    case 0xfb10: return offset(0,d[0]);
    case 0xf832: case 0xfa66: case 0xfe08: return offset(0,d[1]);
    case 0xf9ea: case 0xffb0: return offset(1,d[1]);
    case 0xf862: case 0xf89e: case 0xf8be: case 0xf910: case 0xf928: case 0xf9a4:
    case 0xfa00: case 0xfdc8: case 0xfe3c: case 0xfe68: case 0xfe8c: case 0xfee0:
    case 0xfef8: case 0xff66: case 0xffc6: return offset(2,d[1]);
    case 0xf966: case 0xfa9c: case 0xfd56: case 0xff28: return offset(3,d[1]);
    case 0xf97a: case 0xff3c: return offset(4,d[1]);
    case 0xf912: case 0xfa02: case 0xfee2: case 0xffc8: return offset(2,load(address(),2));
    case 0xfaa6: case 0xfab2: case 0xfad2: case 0xfae4: case 0xfd2a: case 0xfd66:
        return offset(1,literal());
    case 0xfd40: return offset(3,literal());
    case 0xfab6: return offset(3,-literal());
    case 0xfada: case 0xfaf0: return offset(1,-literal());
    // Fill the two tile rows of a name, a field or a list. The next row can begin at a different stride.
    case 0xf848: case 0xfa82: return copy_pair(1,2);
    case 0xf864: case 0xfdca: case 0xfe3e: return transfer_pair(take(2,4),1,false);
    case 0xf868: case 0xfdce: case 0xfe42: return transfer_pair(load(r.a[2],4),1,false);
    case 0xf876: case 0xf878: case 0xf87a: case 0xf87c: case 0xf880: case 0xf882:
    case 0xf884: case 0xf886: case 0xfa9e: case 0xfaa0: case 0xfaa2: case 0xfaa4:
    case 0xfaaa: case 0xfaac: case 0xfaae: case 0xfab0: return append(1,take(3),1);
    case 0xf92e: case 0xfefe: return copy_pair(3,1);
    case 0xf930: return transfer_pair(load(r.a[3],4),1,true);
    case 0xf97c: case 0xff3e: return append(1,load(r.a[4],1),1);
    case 0xface: case 0xfad0: case 0xfad6: case 0xfad8: case 0xfd26: case 0xfd28:
    case 0xfd2e: case 0xfd30: return append(1,take(2),1);
    case 0xfd44: case 0xfd4c: return transfer_pair(load(r.a[3],4),1,false);
    case 0xfdb0: case 0xfe1e: return copy_pair(3,2);
    case 0xff00: return append(1,load(r.a[3],2),2);
    case 0xf870: return quick_advance(1,U(-1));
    case 0xfd3e: case 0xfd5e: case 0xfd70: case 0xff02: return quick_advance(1,1);
    case 0xf87e: case 0xff18: return quick_advance(1,2);
    case 0xf958: return quick_advance(1,3);
    case 0xf932: return quick_advance(1,5);
    case 0xf866: case 0xf86a: case 0xfdcc: case 0xfdd0: case 0xfe40: case 0xfe44:
        return quick_advance(1,6);
    case 0xf940: case 0xff10: return quick_advance(2,1);
    case 0xfac6: case 0xfacc: case 0xfd1e: case 0xfd24: return quick_advance(2,4);
    case 0xfae8: return quick_advance(3,4);
    case 0xfe76: return quick_advance(3,6);
    case 0xf8a8: case 0xfd32: return quick_advance(3,8);
    case 0xfd46: return quick_advance(3,U(-4));
    case 0xfd10: return quick_advance(3,U(-8));
    // Member, item, technique and value lookups
    case 0xf85e: case 0xfa98: case 0xfdc4: case 0xfe36: return move(1,take(0,2));
    case 0xf8a0: case 0xf8c2: case 0xf916: case 0xf9aa: case 0xfa06: case 0xfe6a:
    case 0xfe8e: case 0xfee6: case 0xff6c: case 0xffcc: return move(0,load(r.a[2],1),8);
    case 0xf94c: case 0xff1a: return move(1,load(r.a[2],1),8);
    case 0xf96e: case 0xff30: return move(1,take(3),8);
    case 0xfac0: case 0xfd18: case 0xfd38: case 0xfd58: case 0xfd60: case 0xfd6a:
        return move(0,take(3,2));
    case 0xfade: case 0xfaea: case 0xfd72: return move(0,load(r.a[3],2));
    case 0xfb12: return move(0,load(r.a[0],2));
    case 0xf948: case 0xf954: return store_byte(r.a[1],literal());
    case 0xfc7c: return write_word(0,d[1]);
    case 0xfc84: return write_word(0,literal());
    case 0xfac2: case 0xfd1a: return test(load(r.a[3],2));
    case 0xfac8: case 0xfd20: return test(d[0]);
    case 0xf8f6: case 0xfec6: return test(d[1]);
    case 0xf950: return test(d[3]);
    case 0xf8a2: case 0xf8ca: case 0xfb5c: case 0xfb7a: case 0xfb84: case 0xfb92:
    case 0xfbce: case 0xfe70: case 0xfe9a: return compare(d[0],literal());
    // High and low glyph passes, positions and limits
    case 0xf8c0: return move(0,0,32);
    case 0xf96c: case 0xfc72: case 0xfcae: case 0xff2e: return move(1,0,32);
    case 0xf938: case 0xff08: return move(3,0,32);
    case 0xf93c: case 0xff0c: return move(3,1,32);
    case 0xf830: case 0xf970: case 0xfa64: case 0xfe06: case 0xff32: return add(1,d[1]);
    case 0xf972: case 0xff34: return add(1,d[3]);
    case 0xfd84: return add(1,load(address(),2));
    case 0xf9ac: case 0xff72: return change(0,8,true);
    case 0xf8c8: case 0xfb0c: case 0xfe98: return change(0,1,true,16);
    case 0xf8e8: case 0xf918: case 0xf9c6: case 0xf9cc: case 0xfa08: case 0xfb1c:
    case 0xfb66: case 0xfba2: case 0xfbec: case 0xfc04: case 0xfc60: case 0xfc7e:
    case 0xfcbe: case 0xfeb8: case 0xfee8: case 0xff8c: case 0xff92: case 0xffce: return keep(0);
    case 0xfb26: case 0xfe6c: case 0xfe90: case 0xff6e: return filter(0);
    case 0xf95a: case 0xff1c: return filter(1);
    case 0xfb14: return move(6,d[0],8);
    case 0xfb16: return keep(6);
    case 0xfb1a: return change(0,2);
    case 0xfb20: return combine(0,d[0]|d[6]);
    case 0xfb22: return change(0,literal(),false,16);
    // Read the current message marker and enqueue a close at the first free request.
    case 0xfb56: return cursor(0,load(address(),4));
    case 0xfb5a: return move(0,take(0),8);
    case 0xfb74: return publish(r.a[0],4);
    case 0xfbc4: return test(take(1,2));
    case 0xfbc8: return queue_close();
    default: throw std::logic_error("Unknown party panels continuation");
    }
}

// Detail panels reuse the numeric fields and the name writers. The
// editor updates both halves of a glyph. The six-entry price panel
// calls the original calculation once per entry before formatting it.
Step Display::detail_panels() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Phase tests, shared continuations and local counted copies
    case 0x10242: case 0x10488: return test(load(address(),2));
    case 0x1004c: case 0x1005c: case 0x10134: case 0x101e6: case 0x10280: case 0x1035e:
    case 0x10370: case 0x103a8: case 0x10476: case 0x104ba: case 0x1053c: case 0x10560:
    case 0x10584: return test(d[1],8);
    case 0x10162: case 0x101fe: case 0x1028c: case 0x10376: case 0x103ae: case 0x104ce:
    case 0x10542: case 0x10566: case 0x10588: return change(1,1,true,16);
    case 0x10136: case 0x10164: case 0x101b8: case 0x101bc: case 0x101e8: case 0x10200:
    case 0x10246: case 0x10282: case 0x1028e: case 0x10372: case 0x10378: case 0x103aa:
    case 0x103b0: case 0x103f6: case 0x10422: case 0x1042e: case 0x1049a: case 0x104a0:
    case 0x104bc: case 0x104d0: case 0x1053e: case 0x10544: case 0x10562: case 0x10568:
    case 0x1058a: return branch(!zero);
    case 0x1004e: case 0x1005e: case 0x1006e: case 0x101a2: case 0x101a8: case 0x10232:
    case 0x10238: case 0x10428: case 0x10436: case 0x10478: case 0x10480: case 0x1048c:
    case 0x104c4: case 0x10586: return branch(zero);
    case 0x10360: return relative(zero);
    case 0x10150: case 0x10180: return branch(r.sr&Carry);
    case 0xffe0: case 0xfff4: case 0x1000a: case 0x10014: case 0x1001e: case 0x10028:
    case 0x10032: case 0x1003e: case 0x10064: case 0x1008e: case 0x10098: case 0x100d8:
    case 0x10104: case 0x1011a: case 0x10126: case 0x1019a: case 0x1022a: case 0x102be:
    case 0x102e8: case 0x1039c: case 0x1050c: case 0x105a2: case 0x105e0: case 0x105ea:
    case 0x105fe: case 0x1060a: return call();
    case 0x10302: case 0x10308: case 0x1031c: case 0x10322: case 0x104fa: case 0x10500:
        return local_call();
    case 0x104cc: return branch(true);
    case 0x10058: case 0x10158: case 0x101f4: case 0x1036c: case 0x10390: case 0x104e8:
    case 0x1055c: case 0x10580: return relative();
    case 0x10048: case 0x100f8: case 0x10130: case 0x1018e: case 0x1021e: case 0x10386:
    case 0x104de: case 0x10552: case 0x10576: case 0x10598: return relative(true,Exit::Tail);
    case 0x100a0: case 0x1030e: case 0x10328: case 0x104a4: return repeat(0);
    case 0x10354: case 0x10536: return repeat(2);
    case 0x10516: case 0x10612: return repeat(5);
    case 0xffea: case 0xfffe: case 0x10074: case 0x100a4: case 0x1010e: case 0x101b0:
    case 0x101c4: case 0x101e4: case 0x10240: case 0x1025e: case 0x1027e: case 0x1028a:
    case 0x102e0: case 0x1032c: case 0x10358: case 0x10374: case 0x103a6: case 0x103ac:
    case 0x103ec: case 0x103f8: case 0x10486: case 0x10492: case 0x104b8: case 0x1051a:
    case 0x1053a: case 0x10540: case 0x10564: case 0x105c4: case 0x10616: return finish();
    // Window, message and cursor state. Read request parameters at their original boundaries.
    case 0x10294: case 0x10404: case 0x1058c: return move(0,load(address(),2));
    case 0xffdc: case 0xfff0: case 0x1007a: case 0x100b0: case 0x100e2: case 0x10100:
    case 0x10142: case 0x1016a: case 0x101ce: case 0x10206: case 0x10252: case 0x10268:
    case 0x102f0: case 0x105ac: case 0x105cc: return move(1,load(address(),2));
    case 0x103b6: return move(3,load(address(),2));
    case 0x103ee: return move(2,load(address(),1),8);
    case 0x10398: return move(0,load(address(),4),32);
    case 0x10086: case 0x10182: case 0x1020e: case 0x102fc: case 0x10316: case 0x1037a:
    case 0x104d2: case 0x10546: case 0x1056a: return move(0,literal());
    case 0x10054: case 0x1018a: case 0x10196: case 0x1021a: case 0x10226: case 0x10368:
    case 0x1037e: case 0x104d6: case 0x1054a: case 0x1056e: case 0x10590: return move(1,literal());
    case 0x10176: case 0x10186: case 0x10216: case 0x1033e: case 0x10382: case 0x104da:
    case 0x1051e: case 0x1054e: case 0x10572: case 0x10594: return move(2,literal());
    case 0x10452: return move(3,literal());
    case 0x102b6: case 0x102ba: return publish(d[0],2);
    case 0x101e0: case 0x1027a: case 0x105c0: return publish(d[0],1);
    case 0xffe4: case 0xfff8: case 0x100a6: case 0x10108: case 0x1015c: case 0x101aa:
    case 0x101be: case 0x101f8: case 0x1023a: case 0x10248: case 0x10284: case 0x102c2:
    case 0x102c8: case 0x102ce: case 0x102d4: case 0x102da: case 0x102e2: case 0x103a0:
    case 0x103d8: case 0x103de: case 0x104ac: case 0x104b2: case 0x104c6: return publish(literal(),2);
    case 0x103fa: return publish(literal(),1);
    case 0x103e4: return publish(immediate(),4);
    case 0x1025a: return publish(load(r.a[1],2),2);
    case 0x10070: case 0x10482: return increment(1);
    case 0x101c6: case 0x1048e: return increment(-1);
    case 0x10260: return increment(7);
    case 0x1047a: return compare_local();
    case 0x101b2: return compare_panel_key();
    case 0x10068: case 0x104be: return local_flag();
    // Template and party record pointers. A record uses 64 bytes, a pair of technique lists 32.
    case 0x10050: case 0x10060: case 0x10192: case 0x10222: case 0x10290: case 0x10364:
    case 0x1038a: case 0x103b2: case 0x10400: case 0x10494: case 0x104e2: case 0x10556:
    case 0x1057a: case 0x1059c: return local_point(0);
    case 0xffd8: case 0xffec: case 0x10082: case 0x100b8: case 0x100fc: case 0x1024e:
    case 0x102f8: case 0x10312: case 0x10394: case 0x104f2: case 0x105d6: return local_point(1);
    case 0x10076: case 0x1013e: case 0x10154: case 0x10166: case 0x101ca: case 0x101ea:
    case 0x10202: case 0x10264: case 0x102ec: case 0x1035a: return local_point(2);
    case 0x10000: case 0x100ac: case 0x10110: return local_point(3);
    case 0x104ec: case 0x105c6: return point(0);
    case 0x10410: return point(1);
    case 0x100dc: case 0x1043a: case 0x105a6: case 0x105f4: case 0x10602: return point(2);
    case 0x10138: case 0x101ee: case 0x10336: case 0x10440: return point(3);
    case 0x1034a: case 0x1044a: case 0x1052c: return point(4);
    case 0x1051c: return cursor(2,r.a[0]);
    case 0x10004: case 0x1007e: case 0x100b4: case 0x10114: case 0x10146: case 0x1016e:
    case 0x101d2: case 0x1020a: case 0x1026c: return logical_shift(1,6);
    case 0x103bc: return logical_shift(3,6);
    case 0x102f4: return logical_shift(1,5);
    case 0x1029a: case 0x105f2: return logical_shift(0,4);
    case 0x10256: return logical_shift(1,4);
    case 0x100e6: case 0x10334: return logical_shift(1,3);
    case 0x10504: return logical_shift(0,8);
    case 0x105b0: case 0x105d0: return product(1,literal());
    case 0x1029c: case 0x10408: return offset(0,d[0]);
    case 0x105d4: return offset(0,d[1]);
    case 0x103be: return offset(0,d[3]);
    case 0x10258: return offset(1,d[1]);
    case 0x105fa: return offset(2,d[0]);
    case 0x10080: case 0x100e8: case 0x10148: case 0x10170: case 0x101d4: case 0x1020c:
    case 0x1026e: case 0x102f6: case 0x105b4: return offset(2,d[1]);
    case 0x10006: case 0x100b6: case 0x10116: case 0x1033c: return offset(3,d[1]);
    case 0x10350: case 0x10532: return offset(4,d[1]);
    case 0x10450: return offset(4,d[2]);
    case 0x101d6: case 0x10270: case 0x105b6: return offset(2,load(address(),2));
    case 0x10416: return offset(1,load(address(),2));
    case 0x103ca: case 0x10512: return offset(0,literal());
    case 0x1000e: case 0x10018: case 0x10022: case 0x1002c: case 0x10036: case 0x10042:
    case 0x100ea: case 0x100f2: case 0x1011e: case 0x1012a: return offset(1,literal());
    case 0x100ce: return offset(3,-literal());
    case 0x100d2: return offset(1,-literal());
    // Fill the two tile rows of a name, a field or a list. The next row can begin at a different stride.
    case 0x100bc: case 0x100be: case 0x100c0: case 0x100c2: case 0x100c6: case 0x100c8:
    case 0x100ca: case 0x100cc: return append(1,take(3),1);
    case 0x10352: case 0x10534: return append(1,load(r.a[4],1),1);
    case 0x100ee: case 0x100f0: return copy_pair(2,1);
    case 0x104a2: return quick_advance(0,U(-1));
    case 0x104a8: case 0x10610: return quick_advance(0,1);
    case 0x1060e: return quick_advance(1,2);
    case 0x10510: return quick_advance(1,3);
    case 0x10092: case 0x1009c: case 0x104fc: return quick_advance(1,5);
    case 0x100c4: case 0x10304: case 0x1030a: case 0x1031e: case 0x10324: return quick_advance(1,6);
    case 0x105e4: return quick_advance(1,8);
    case 0x1009e: case 0x1030c: case 0x10326: return quick_advance(2,1);
    case 0x10506: case 0x1050a: case 0x10526: return quick_advance(2,2);
    case 0x1003a: return quick_advance(3,2);
    case 0x10122: return quick_advance(3,6);
    case 0x10152: return quick_advance(3,8);
    // Member, item, technique and value lookups
    case 0x1014a: case 0x10174: case 0x101da: case 0x10212: case 0x10274: case 0x10502:
    case 0x10508: case 0x105ba: return move(0,load(r.a[2],1),8);
    case 0x1008a: case 0x10094: case 0x1032e: case 0x10524: return move(1,load(r.a[2],1),8);
    case 0x10344: return move(1,take(3),8);
    case 0x10008: case 0x10012: case 0x1001c: case 0x10026: case 0x10030: case 0x1003c:
    case 0x10046: case 0x100d6: case 0x10118: case 0x10124: case 0x1012e: return move(0,take(3,2));
    case 0x1029e: return move(0,load(r.a[0],2));
    case 0x100f6: return move(0,load(r.a[3],4),32);
    case 0x105dc: case 0x105e6: return move(1,load(r.a[0],1),8);
    case 0x105f0: return move(0,load(r.a[0],1),8);
    case 0x105fc: return move(0,load(r.a[2],2));
    case 0x103c0: case 0x103ce: return write_word(0,literal());
    case 0x103c4: case 0x103d2: return field_literal(2);
    case 0x101ba: return test(d[1]);
    case 0x1014c: case 0x1017c: return compare(d[0],literal());
    // High and low glyph passes, positions and limits
    case 0x10172: case 0x105ee: return move(0,0,32);
    case 0x1049c: return move(0,3,32);
    case 0x10342: case 0x1038e: case 0x1041a: case 0x10430: case 0x104e6: case 0x10522:
    case 0x1055a: case 0x1057e: case 0x105a0: return move(1,0,32);
    case 0x10608: return move(1,5,32);
    case 0x1008c: case 0x10300: case 0x1031a: case 0x104f8: case 0x105de: return move(3,0,32);
    case 0x10096: case 0x10306: case 0x10320: case 0x104fe: case 0x105e8: return move(3,1,32);
    case 0x104f6: return move(5,3,32);
    case 0x105da: return move(5,5,32);
    case 0x10446: return move(2,d[1]);
    case 0x10346: case 0x10528: return add(1,d[1]);
    case 0x10348: case 0x1052a: return add(1,d[3]);
    case 0x10214: return change(0,8,true);
    case 0x1017a: case 0x10298: return change(0,1,true,16);
    case 0x103ba: return change(3,1,true,16);
    case 0x1019e: case 0x101a4: case 0x101dc: case 0x1022e: case 0x10234: case 0x10276:
    case 0x102a8: case 0x105bc: return keep(0);
    case 0x102b2: return filter(0);
    case 0x10330: return filter(1);
    case 0x102a0: return move(6,d[0],8);
    case 0x102a2: return keep(6);
    case 0x102a6: return change(0,2);
    case 0x102ac: return combine(0,d[0]|d[6]);
    case 0x102ae: case 0x1040c: case 0x10464: return change(0,literal(),false,16);
    // The four-character editor draws its glyph pair with interrupts masked.
    case 0x103f2: case 0x1041e: return keep(2);
    case 0x1040a: return add(0,d[0]);
    case 0x1041c: return move(1,load(r.a[1],1),8);
    case 0x10424: case 0x1042a: case 0x10432: return compare(d[1],literal());
    case 0x10438: case 0x104aa: return store_byte(r.a[0],d[1]);
    case 0x10448: return add(2,d[2]);
    case 0x10456: case 0x10472: return interrupt_mask();
    case 0x1045a: case 0x10468: return write_word(2,d[0]);
    case 0x1045c: case 0x1046a: return write_word(2,literal());
    case 0x10460: return move(3,take(4),8);
    case 0x10462: case 0x10470: return write_word(3,d[3]);
    case 0x1046e: return move(3,load(r.a[4],1),8);
    case 0x10498: case 0x1049e: return test(load(r.a[0],1),8);
    default: throw std::logic_error("Unknown detail panels continuation");
    }
}

// These service and battle panels supply choices to their callers.
// Shared slots can change the drawing attributes without making a
// cursor. A list can skip the current area and compact its remaining
// entries while retaining the underlying keys for the caller.
Step Display::choice_panels() {
    auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Phase tests, shared continuations and local counted copies
    case 0x10636: case 0x106fe: case 0x10b0e: case 0x10c5e: case 0x10d90: case 0x10f52:
        return test(load(address(),2));
    case 0x10618: case 0x1065c: case 0x106ca: case 0x107c4: case 0x107e4: case 0x10808:
    case 0x10832: case 0x1086e: case 0x108b0: case 0x108f4: case 0x1090e: case 0x109d2:
    case 0x10a28: case 0x10aac: case 0x10aee: case 0x10b4a: case 0x10bac: case 0x10ce8:
    case 0x10e68: case 0x10ec2: case 0x10f06: return test(d[1],8);
    case 0x1061e: case 0x10662: case 0x106d0: case 0x107ca: case 0x107ea: case 0x1080e:
    case 0x1083e: case 0x10886: case 0x108c8: case 0x109d8: case 0x10a2e: case 0x10ab2:
    case 0x10af2: case 0x10b56: case 0x10be0: case 0x10d14: case 0x10f0a: return change(1,1,true,16);
    case 0x1061a: case 0x10620: case 0x1063a: case 0x10640: case 0x1065e: case 0x10664:
    case 0x106cc: case 0x106d2: case 0x10702: case 0x107c6: case 0x107cc: case 0x107e6:
    case 0x107ec: case 0x1080a: case 0x10810: case 0x10834: case 0x10840: case 0x10870:
    case 0x10888: case 0x108b2: case 0x108ca: case 0x108f6: case 0x10910: case 0x10986:
    case 0x1098e: case 0x10992: case 0x109d4: case 0x109da: case 0x10a2a: case 0x10a30:
    case 0x10aae: case 0x10ab4: case 0x10af4: case 0x10b4c: case 0x10b58: case 0x10bae:
    case 0x10be2: case 0x10c62: case 0x10c6a: case 0x10c6e: case 0x10cea: case 0x10d16:
    case 0x10d94: case 0x10d9c: case 0x10da0: case 0x10e6a: case 0x10f0c: return branch(!zero);
    case 0x106f6: case 0x1070c: case 0x10714: case 0x10718: case 0x1071c: case 0x10756:
    case 0x1075a: case 0x1075e: case 0x1085e: case 0x1097a: case 0x10a0e: case 0x10a6c:
    case 0x10a84: case 0x10af0: case 0x10b12: case 0x10b1e: case 0x10c48: case 0x10d7a:
    case 0x10ec4: case 0x10eec: case 0x10efa: case 0x10f08: case 0x10f56: case 0x10f64:
    case 0x10f6c: return branch(zero);
    case 0x10c2e: case 0x10d60: return relative(zero);
    case 0x107a4: case 0x10998: case 0x10ee6: return branch(r.sr&Negative);
    case 0x106ac: case 0x1074c: case 0x10bd0: case 0x10c00: case 0x10d04: case 0x10d32:
        return branch(r.sr&Carry);
    case 0x10950: return branch(r.sr&(Carry|Zero));
    case 0x10c0e: case 0x10d40: return branch(!(r.sr&Carry));
    case 0x10c90: case 0x10dc2: return branch(!(r.sr&(Carry|Zero)));
    case 0x10632: case 0x1067a: case 0x106c4: case 0x106ec: case 0x10856: case 0x1089e:
    case 0x108e2: case 0x109a6: case 0x109b0: case 0x10b18: case 0x10b3a: case 0x10b42:
    case 0x10b88: case 0x10bb0: case 0x10cd6: case 0x10cdc: case 0x10e08: case 0x10e0e:
    case 0x10e2a: case 0x10e48: case 0x10f24: return call();
    case 0x10b32: case 0x10e78: case 0x10e7c: case 0x10f74: case 0x10f7a: case 0x10ff2:
    case 0x10ff6: return local_call();
    case 0x10660: case 0x106ce: case 0x107be: case 0x1092e: case 0x10936: case 0x1093e:
    case 0x10c14: case 0x10d46: case 0x10e62: case 0x10ebc: case 0x10f60: return branch(true);
    case 0x107e0: case 0x10804: case 0x1082e: case 0x10882: case 0x108c4: case 0x10aea:
    case 0x10bdc: case 0x10d10: case 0x10e34: case 0x10e52: case 0x1100c: return relative();
    case 0x1062e: case 0x10672: case 0x106e0: case 0x107d6: case 0x107fa: case 0x1081e:
    case 0x1084e: case 0x10896: case 0x108d8: case 0x10b02: case 0x10c1e: case 0x10d50:
    case 0x10f1a: return relative(true,Exit::Tail);
    case 0x10efc: return relative(!(r.sr&Negative));
    case 0x106a2: case 0x106be: case 0x10738: case 0x10778: case 0x10798: case 0x107b4:
    case 0x10ce2: case 0x10e14: case 0x10f3a: return repeat(0);
    case 0x1071e: return repeat(1);
    case 0x10eb2: case 0x10f80: return repeat(2);
    case 0x10fa6: return repeat(5);
    case 0x1061c: case 0x1064c: case 0x1065a: case 0x10682: case 0x106c2: case 0x106c8:
    case 0x106fc: case 0x10726: case 0x1077c: case 0x107b8: case 0x107c8: case 0x107e8:
    case 0x1080c: case 0x10836: case 0x1086c: case 0x108ae: case 0x108f2: case 0x108fe:
    case 0x1090c: case 0x10918: case 0x10926: case 0x10958: case 0x109d0: case 0x109d6:
    case 0x10a04: case 0x10a26: case 0x10a2c: case 0x10a5a: case 0x10a8e: case 0x10aaa:
    case 0x10ab0: case 0x10ae0: case 0x10b28: case 0x10b48: case 0x10b54: case 0x10baa:
    case 0x10c5c: case 0x10c98: case 0x10cbc: case 0x10ce6: case 0x10d8e: case 0x10dca:
    case 0x10dee: case 0x10e18: case 0x10e5c: case 0x10e7e: case 0x10e8c: case 0x10eb6:
    case 0x10ed2: case 0x10f04: case 0x10f28: case 0x10f84: case 0x10fac: case 0x10ff8:
        return finish();
    // Window, message and cursor state. Read request parameters at their original boundaries.
    case 0x10666: case 0x10688: case 0x106d4: case 0x10746: case 0x107a0: case 0x1088a:
    case 0x108cc: case 0x10b2e: case 0x10b34: case 0x10b5e: case 0x10e5e: case 0x10e64:
    case 0x10eb8: case 0x10ebe: case 0x10f0e: case 0x10fe6: return move(0,load(address(),2));
    case 0x10928: case 0x10930: case 0x10938: case 0x10940: case 0x10a9e: case 0x10b20:
    case 0x10bbe: case 0x10be8: case 0x10c7a: case 0x10ca2: case 0x10cbe: case 0x10cf6:
    case 0x10d1c: case 0x10dac: case 0x10dd4: case 0x10df0: return move(1,load(address(),2));
    case 0x109e0: case 0x10a36: case 0x10aba: return move(3,load(address(),2));
    case 0x10a06: case 0x10a64: case 0x10c26: case 0x10d58: return move(0,load(address(),1),8);
    case 0x10644: case 0x10a20: case 0x10a7a: case 0x10c3e: case 0x10d70: case 0x10e24:
    case 0x10e2e: case 0x10e42: case 0x10e4c: return move(1,load(address(),1),8);
    case 0x10622: case 0x10732: case 0x10792: case 0x107ba: case 0x107c0: case 0x107ee:
    case 0x10812: case 0x10842: case 0x10af6: case 0x10c16: case 0x10cd0: case 0x10d48:
    case 0x10e02: case 0x10f34: return move(0,literal());
    case 0x10626: case 0x1066a: case 0x106d8: case 0x106e8: case 0x107ce: case 0x107f2:
    case 0x10816: case 0x10846: case 0x1088e: case 0x108d0: case 0x10afa: case 0x10c1a:
    case 0x10d4c: case 0x10f12: return move(1,literal());
    case 0x1062a: case 0x1066e: case 0x106dc: case 0x107d2: case 0x107f6: case 0x1081a:
    case 0x1084a: case 0x10892: case 0x108d4: case 0x10a60: case 0x10ae6: case 0x10afe:
    case 0x10b0a: case 0x10bf6: case 0x10c02: case 0x10d28: case 0x10d34: case 0x10e9c:
    case 0x10f16: case 0x11008: return move(2,literal());
    case 0x10722: case 0x10b80: case 0x10b84: return publish(d[0],2);
    case 0x10648: case 0x1067e: case 0x10868: case 0x10a1c: case 0x10a76: case 0x10b24:
    case 0x10c3a: case 0x10d6c: return publish(d[1],2);
    case 0x10a86: return publish(d[2],2);
    case 0x10cb8: case 0x10dea: return publish(d[0],1);
    case 0x1064e: case 0x10654: case 0x1073c: case 0x1077e: case 0x10822: case 0x10838:
    case 0x10860: case 0x108f8: case 0x10900: case 0x10906: case 0x10912: case 0x1091a:
    case 0x10920: case 0x10946: case 0x10a90: case 0x10b4e: case 0x10b8c: case 0x10b92:
    case 0x10b98: case 0x10b9e: case 0x10ba4: case 0x10c4a: case 0x10c50: case 0x10c56:
    case 0x10c70: case 0x10c92: case 0x10d7c: case 0x10d82: case 0x10d88: case 0x10da2:
    case 0x10dc4: case 0x10e1a: case 0x10e38: case 0x10e56: case 0x10e6c: case 0x10e80:
    case 0x10e86: case 0x10ec6: case 0x10ecc: case 0x10ed4: case 0x10f46: case 0x10fe0:
        return publish(literal(),2);
    case 0x10a10: case 0x10a6e: case 0x10c32: case 0x10d64: return publish(literal(),1);
    case 0x108aa: case 0x108ee: return publish(load(r.a[0],2),2);
    case 0x10872: case 0x10878: case 0x108b4: case 0x108ba: return publish(load(address(),4),4);
    case 0x10772: case 0x10f7c: return increment(1);
    case 0x106f8: case 0x10c9a: case 0x10dcc: return increment(-1);
    case 0x10a8a: return increment(-2);
    case 0x10c88: case 0x10dba: return increment(4);
    case 0x1094c: case 0x10c8c: case 0x10dbe: case 0x10f68: return compare(d[0],load(address(),2),16);
    case 0x10952: return add_request();
    case 0x10c64: case 0x10d96: return compare_panel_key();
    case 0x106f0: return local_flag();
    case 0x1063c: case 0x10982: case 0x1098a: return register_flag(0);
    case 0x10ee8: return register_flag(0,true);
    // Template and party record pointers. A record uses 64 bytes, a pair of technique lists 32.
    case 0x10676: case 0x106e4: case 0x1070e: case 0x10750: case 0x1079c: case 0x107da:
    case 0x107fe: case 0x10828: case 0x10852: case 0x1089a: case 0x108a2: case 0x108dc:
    case 0x108e6: case 0x109dc: case 0x10a16: case 0x10a32: case 0x10a5c: case 0x10ab6:
    case 0x10ae2: case 0x10b06: case 0x10b5a: case 0x10c22: case 0x10d54: case 0x10f1e:
        return local_point(0);
    case 0x10684: case 0x10742: case 0x10784: case 0x1087e: case 0x108c0: case 0x1095a:
    case 0x10966: case 0x10a96: case 0x10b2a: case 0x10cc6: case 0x10df8: case 0x10e20:
    case 0x10e3e: case 0x10e72: case 0x10eda: case 0x10f3e: case 0x10fec: return local_point(1);
    case 0x1068e: case 0x1072e: case 0x10760: case 0x1078e: case 0x107a6: case 0x10bba:
    case 0x10bd4: case 0x10be4: case 0x10c76: case 0x10c9e: case 0x10cf2: case 0x10d08:
    case 0x10d18: case 0x10da8: case 0x10dd0: case 0x10f30: case 0x10f4e: case 0x10f58:
        return local_point(2);
    case 0x1096a: case 0x10a9a: case 0x10f42: return local_point(3);
    case 0x10f86: return point(0);
    case 0x10f2a: return point(1);
    case 0x10972: case 0x109b4: return point(2);
    case 0x10728: case 0x10788: case 0x10bb4: case 0x10cec: case 0x10e8e: case 0x10ede:
    case 0x10ef2: case 0x10ffa: return point(3);
    case 0x10ea8: case 0x10f9c: return point(4);
    case 0x107ac: case 0x1096e: case 0x10aa2: case 0x10bc2: case 0x10bec: case 0x10c7e:
    case 0x10cfa: case 0x10d20: case 0x10db0: case 0x10dd8: case 0x10df4: return logical_shift(1,6);
    case 0x10694: case 0x10766: return logical_shift(2,6);
    case 0x109e4: case 0x10a3a: case 0x10ac0: return logical_shift(3,6);
    case 0x10ca6: case 0x10cc2: return logical_shift(1,5);
    case 0x10960: case 0x10b64: return logical_shift(0,4);
    case 0x109ba: return logical_shift(5,2);
    case 0x10fea: return logical_shift(0,1,true);
    case 0x10e96: case 0x10f8c: case 0x11002: return product(1,literal());
    case 0x10b66: return offset(0,d[0]);
    case 0x108a8: case 0x108ec: case 0x10f90: return offset(0,d[1]);
    case 0x109e6: case 0x10a3c: case 0x10ac2: return offset(0,d[3]);
    case 0x10962: return offset(1,d[0]);
    case 0x107ae: case 0x10bc4: case 0x10bee: case 0x10c80: case 0x10ca8: case 0x10cc4:
    case 0x10cfc: case 0x10d22: case 0x10db2: case 0x10dda: case 0x10df6: return offset(2,d[1]);
    case 0x10696: case 0x10768: return offset(2,d[2]);
    case 0x109bc: return offset(2,d[5]);
    case 0x10970: case 0x10aa4: case 0x10e9a: case 0x11006: return offset(3,d[1]);
    case 0x10eae: case 0x10fa2: return offset(4,d[1]);
    case 0x10bd8: case 0x10caa: case 0x10cae: case 0x10d0c: case 0x10ddc: case 0x10de0:
        return offset(2,load(address(),2));
    case 0x109c4: return offset(3,literal());
    // Fill the two tile rows of a name, a field or a list. The next row can begin at a different stride.
    case 0x10f38: return copy_pair(1,2);
    case 0x10698: case 0x1076a: return transfer_pair(take(2,4),1,false);
    case 0x1069c: case 0x1076e: return transfer_pair(load(r.a[2],4),1,false);
    case 0x109ca: case 0x10aa6: case 0x10cca: case 0x10dfc: return copy_pair(3,1);
    case 0x10dfe: case 0x10ef0: case 0x10f02: return transfer_pair(load(r.a[3],4),1,true);
    case 0x10eb0: case 0x10fa4: return append(1,load(r.a[4],1),1);
    case 0x10aa8: return transfer_pair(load(r.a[3],4),1,false);
    case 0x10736: case 0x10796: return copy_pair(3,2);
    case 0x10ccc: return append(1,load(r.a[3],2),2);
    case 0x107b0: return copy_pair(2,1);
    case 0x106ae: case 0x106b6: return port_address(immediate(),1);
    case 0x107b2: return transfer_pair(load(r.a[2],4),1,true);
    case 0x1099c: case 0x109be: return append(1,take(2,2),2);
    case 0x109a0: return write_word(1,take(2,2));
    case 0x109c2: return append(1,load(r.a[2],2),2);
    case 0x109ce: return transfer_pair(take(3,4),1,false);
    case 0x10f6e: return append(3,d[0],1);
    case 0x109a2: return quick_advance(1,U(-3));
    case 0x109c8: return quick_advance(1,U(-6));
    case 0x10cce: return quick_advance(1,1);
    case 0x109cc: case 0x10b3e: case 0x10b46: case 0x10faa: return quick_advance(1,2);
    case 0x109ac: return quick_advance(1,3);
    case 0x1099e: case 0x109c0: return quick_advance(1,4);
    case 0x10e00: return quick_advance(1,5);
    case 0x1069a: case 0x1069e: case 0x106b4: case 0x106bc: case 0x1076c: case 0x10770:
        return quick_advance(1,6);
    case 0x10ce0: case 0x10e12: return quick_advance(2,1);
    case 0x1097c: case 0x10988: case 0x10994: case 0x1099a: return quick_advance(2,4);
    case 0x109aa: case 0x10eee: case 0x10f00: return quick_advance(3,4);
    case 0x10bd2: return quick_advance(3,6);
    case 0x10d06: return quick_advance(3,8);
    case 0x1097e: return quick_advance(3,U(-2));
    // Member, item, technique and value lookups
    case 0x107aa: return move(1,take(0,2));
    case 0x10bc6: case 0x10bf0: case 0x10c82: case 0x10cb2: case 0x10cfe: case 0x10d26:
    case 0x10db4: case 0x10de4: return move(0,load(r.a[2],1),8);
    case 0x10ea2: return move(1,take(3),8);
    case 0x10980: return move(0,take(3,2));
    case 0x109a4: case 0x109ae: return move(0,load(r.a[3],2));
    case 0x10b68: return move(0,load(r.a[0],2));
    case 0x10964: return move(5,load(r.a[1],2));
    case 0x10f62: return move(0,take(2),8);
    case 0x10f96: return move(1,take(0),8);
    case 0x10f66: return move(0,U(std::int8_t(d[0])));
    case 0x10a24: case 0x10a7e: case 0x10c42: case 0x10d74: return write_word(0,d[1]);
    case 0x109e8: case 0x10a3e: case 0x10ac4: return write_word(0,literal());
    case 0x109ec: case 0x109f2: case 0x109f8: case 0x109fe: case 0x10a42: case 0x10a48:
    case 0x10a4e: case 0x10a54: case 0x10ac8: case 0x10ace: case 0x10ad4: case 0x10ada:
        return field_literal(2);
    case 0x10978: return test(load(r.a[3],2));
    case 0x10996: case 0x10ee4: case 0x10ef8: return test(d[0]);
    case 0x10990: return test(d[0],8);
    case 0x10b1c: case 0x10c6c: case 0x10d9e: return test(d[1]);
    case 0x10bcc: case 0x10bfc: case 0x10c0a: case 0x10d00: case 0x10d2e: case 0x10d3c:
        return compare(d[0],literal());
    case 0x10708: return compare(d[0],literal(),16);
    case 0x10712: case 0x10716: case 0x1071a: return compare(d[0],take(0,2),16);
    case 0x10754: case 0x10758: case 0x1075c: return compare(d[1],take(0,2),16);
    // High and low glyph passes, positions and limits
    case 0x1092c: case 0x10d24: return move(0,0,32);
    case 0x10934: return move(0,1,32);
    case 0x1093c: return move(0,2,32);
    case 0x10944: case 0x10f5c: return move(0,3,32);
    case 0x106a6: return move(0,6,32);
    case 0x10704: return move(0,~U{},32);
    case 0x10642: case 0x1068c: case 0x107de: case 0x10802: case 0x1082c: case 0x108e0:
    case 0x10a1a: case 0x10a74: case 0x10b16: case 0x10c38: case 0x10d6a: case 0x10ea0:
    case 0x10f22: case 0x10f94: return move(1,0,32);
    case 0x1074e: return move(1,2,32);
    case 0x10f5e: return move(2,3,32);
    case 0x10f4c: return move(2,5,32);
    case 0x10b38: case 0x10cd4: case 0x10e06: case 0x10e28: case 0x10e46: case 0x10e76:
    case 0x10f72: case 0x10ff0: return move(3,0,32);
    case 0x10b40: case 0x10cda: case 0x10e0c: case 0x10e32: case 0x10e50: case 0x10e7a:
    case 0x10f78: case 0x10ff4: return move(3,1,32);
    case 0x10f92: return move(5,4,32);
    case 0x1095e: return move(0,d[1]);
    case 0x10e94: case 0x10f70: case 0x10f76: case 0x11000: return move(1,d[0]);
    case 0x10692: case 0x10764: return move(2,d[1]);
    case 0x108a6: case 0x108ea: case 0x10ea4: case 0x10f98: return add(1,d[1]);
    case 0x10ea6: case 0x10f9a: return add(1,d[3]);
    case 0x10b62: case 0x10bfa: case 0x10d2c: return change(0,1,true,16);
    case 0x10abe: return change(3,1,true,16);
    case 0x106a0: case 0x10776: return change(1,1,false,16);
    case 0x10706: return change(0,1,false,16);
    case 0x1074a: return change(0,2,true,16);
    case 0x10866: return change(1,2,false,16);
    case 0x10b14: return change(2,1,false,16);
    case 0x106a8: case 0x10c06: case 0x10d38: return change(0,load(address(),2),true,16);
    case 0x1085a: case 0x10a0a: case 0x10a68: case 0x10a80: case 0x10b72: case 0x10c2a:
    case 0x10c44: case 0x10cb4: case 0x10d5c: case 0x10d76: case 0x10de6: return keep(0);
    case 0x10b7c: case 0x10bc8: case 0x10bf2: case 0x10c84: case 0x10db6: return filter(0);
    case 0x10b6a: return move(6,d[0],8);
    case 0x10b6c: return keep(6);
    case 0x10b70: return change(0,2);
    case 0x10b76: return combine(0,d[0]|d[6]);
    case 0x10b78: case 0x10c10: case 0x10d42: return change(0,literal(),false,16);
    default: throw std::logic_error("Unknown choice panels continuation");
    }
}
} // namespace psii::timing
