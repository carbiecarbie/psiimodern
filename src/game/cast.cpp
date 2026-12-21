// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/battle.h"

namespace psii::timing {
Step Battle::cast() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,negative=r.sr&Negative;
    switch(r.pc) {
    // Type 39. No test of byte +3: every update runs the phase in +34 through a four-slot
    // table. The figure only acts on the second visit (visit counter $C743 = 2).
    case 0x4cfc: return move(0,load(field(0),2));
    case 0x4d00: return behavior_index();

    // Phase 0: tiles $245A, picture $5C8A2, wait 576 in +40, step timer +38 = 1. Repeats every
    // update unless $C743 is 2, which selects phase 1.
    case 0x4d18: case 0x4d2c: case 0x4d32: case 0x4d42: return field_literal(2);
    case 0x4d1e: return field_literal(4);
    case 0x4d26: return copy_object();
    case 0x4d38: return move(0,load(address(),1),8);
    case 0x4d3c: return compare(d[0],literal());
    case 0x4d40: return branch(!zero);

    // Phase 1: after 577 updates alternate the X step (+20) between -1 and 0, one pixel left
    // every second update. At X $D0 stop, set waits 120 and 80, then phase 2.
    case 0x4d4a: case 0x4d50: return adjust_word(field(0));
    case 0x4d4e: case 0x4d54: return branch(!negative);
    case 0x4d56: case 0x4d5c: case 0x4d6a: case 0x4d70: case 0x4d76: case 0x4d7c: case 0x4d82:
    case 0x4d8a: return field_literal(2);
    case 0x4d62: return compare_field();
    case 0x4d68: return branch(!zero);

    // Phase 2: wait 121 updates, then add one to the frame (+36) every 8 updates. At frame 2
    // clear the step and go to phase 3.
    case 0x4d92: case 0x4d98: return adjust_word(field(0));
    case 0x4d96: case 0x4d9c: return branch(!negative);
    case 0x4d9e: return adjust_word(field(0),false);
    case 0x4da2: case 0x4db0: case 0x4db6: return field_literal(2);
    case 0x4da8: return compare_field();
    case 0x4dae: return branch(!zero);

    // Phase 3: after 81 more updates ask for mode 16 (rooms, $8266) with service 18 in $F760
    // and input 57 in $F762. The writes repeat until the mode changes.
    case 0x4dbe: return adjust_word(field(0));
    case 0x4dc2: return branch(!negative);
    case 0x4dc4: case 0x4dca: return publish(literal(),2);
    case 0x4dd0: return publish(literal(),1);

    // Type 40. A nonzero byte +3 skips it. The table has a single slot, so phase 0 is the only
    // phase.
    case 0x4dd8: return test(load(field(0),1),8);
    case 0x4ddc: return branch(!zero);
    case 0x4dde: return move(0,load(field(0),2));
    case 0x4de2: return behavior_index();

    // Setup, repeated on every update: tiles $44C, picture $5D986, contact shape 4 (+44). The
    // figure never moves or animates.
    case 0x4dee: case 0x4dfc: return field_literal(2);
    case 0x4df4: return field_literal(4);

    // Type 41, the figure placed at $E840. Byte +3 skips it; otherwise one of five phases.
    // Scene code writes phases 1 ($EA2A) and 2 ($EA40).
    case 0x4e04: return test(load(field(0),1),8);
    case 0x4e08: return branch(!zero);
    case 0x4e0a: return move(0,load(field(0),2));
    case 0x4e0e: return behavior_index();

    // Phase 0, repeated until scene code moves it on: tiles $248A, picture $5B4F4, frame and
    // base 0, shape 8, walk count 39. A set flag $C715 removes it (flag bit 0).
    case 0x4e2a: case 0x4e38: case 0x4e44: case 0x4e4a: return field_literal(2);
    case 0x4e30: return field_literal(4);
    case 0x4e3e: return copy_object();
    case 0x4e50: return test(load(address(),1),8);
    case 0x4e54: return branch(zero);
    case 0x4e56: return field_literal(1);

    // Phase 1: walk right one pixel per update for 39 updates, legs from the pattern at $39E4
    // every 8 updates. Then stand still, holding the next wait at 28.
    case 0x4e5e: case 0x4e78: return adjust_word(field(0));
    case 0x4e62: case 0x4e7c: return branch(!negative);
    case 0x4e64: case 0x4e6a: case 0x4e70: case 0x4e9e: case 0x4ea4: return field_literal(2);
    case 0x4e7e: return move(0,load(field(0),2));
    case 0x4e82: return adjust_word(field(0),false);
    case 0x4e86: return mask_at(0,true,2,false);
    case 0x4e8c: return point(1);
    case 0x4e92: return offset(1,d[0]);
    case 0x4e94: return move(0,load(r.a[1],1),8);
    case 0x4e96: return add(0,load(field(0),2));
    case 0x4e9a: return write_field(d[0],0,false,2);

    // Phase 2 (written by $EA40 once the step at $E854 is zero): stand for 29 updates, then
    // frame 0 and phase 3.
    case 0x4eac: case 0x4eb8: case 0x4ebe: case 0x4ec4: return field_literal(2);
    case 0x4eb2: return adjust_word(field(0));
    case 0x4eb6: return branch(!negative);

    // Phase 3: frames 1 to 5, each held 11 updates. Reaching 6 sets frame 5, phase 4 and adds
    // one to the scene step $DE70.
    case 0x4ecc: return adjust_word(field(0));
    case 0x4ed0: return branch(!negative);
    case 0x4ed2: return adjust_word(field(0),false);
    case 0x4ed6: return compare_field();
    case 0x4edc: return branch(!zero);
    case 0x4ede: case 0x4ee4: case 0x4ef0: return field_literal(2);
    case 0x4eea: return increment(1);

    // Phase 4: remove the figure as soon as the record at $E800 (the type 42 figure) is empty.
    case 0x4efa: return move(0,load(address(),2));
    case 0x4efe: return branch(!zero);
    case 0x4f00: return field_literal(1);

    // Type 42 at $E800, made by scene code at $E9E6 beside the leader with frame 1. Byte +3
    // skips it. Scene code also writes phases 1 ($EA0E) and 6 ($EA6E).
    case 0x4f08: return test(load(field(0),1),8);
    case 0x4f0c: return branch(!zero);
    case 0x4f0e: return move(0,load(field(0),2));
    case 0x4f12: return behavior_index();

    // Phase 0, repeated: tiles $2444, picture $5B524, walk count 55, shape 4. In area 14 it is
    // removed while its frame is 0; elsewhere a set flag $C727 removes it.
    case 0x4f36: case 0x4f44: case 0x4f4a: return field_literal(2);
    case 0x4f3c: return field_literal(4);
    case 0x4f50: return compare_local();
    case 0x4f56: case 0x4f5c: case 0x4f6a: return branch(zero);
    case 0x4f58: return test(load(address(),1),8);
    case 0x4f5e: return field_literal(1);
    case 0x4f66: return test(load(field(0),2));

    // Phase 1: frame and base 1, frame timer 7, step left (-1), then phase 2.
    case 0x4f6e: case 0x4f7a: case 0x4f80: case 0x4f86: return field_literal(2);
    case 0x4f74: return copy_object();

    // Phase 2: walk left one pixel per update until the count of 55 runs out, legs from $39E4
    // every 8 updates. Then stop, add one to $DE70 and go to phase 3.
    case 0x4f8e: case 0x4fa6: return adjust_word(field(0));
    case 0x4f92: case 0x4faa: return branch(!negative);
    case 0x4f94: case 0x4f9e: case 0x4fcc: return field_literal(2);
    case 0x4f9a: return increment(1);
    case 0x4fac: return move(0,load(field(0),2));
    case 0x4fb0: return adjust_word(field(0),false);
    case 0x4fb4: return mask_at(0,true,2,false);
    case 0x4fba: return point(1);
    case 0x4fc0: return offset(1,d[0]);
    case 0x4fc2: return move(0,load(r.a[1],1),8);
    case 0x4fc4: return add(0,load(field(0),2));
    case 0x4fc8: return write_field(d[0],0,false,2);

    // Phase 3: wait until the type 41 figure shows frame 3 (word $E864), then frame 4, timer
    // 11 and phase 4.
    case 0x4fd4: return move(0,load(address(),2));
    case 0x4fd8: return compare(d[0],literal(),16);
    case 0x4fdc: return branch(!zero);
    case 0x4fde: case 0x4fe4: case 0x4fea: return field_literal(2);

    // Phase 4: frames 5 to 9, each held 12 updates. Reaching 10 sets frame 9, a wait of 110 in
    // +52 and phase 5, whose slot at $501C only returns until scene code writes 6.
    case 0x4ff2: return adjust_word(field(0));
    case 0x4ff6: return branch(!negative);
    case 0x4ff8: return adjust_word(field(0),false);
    case 0x4ffc: return compare_field();
    case 0x5002: return branch(!zero);
    case 0x5004: case 0x500a: case 0x5010: case 0x5016: return field_literal(2);

    // Phase 6: after 111 updates put a type 43 burst at $E880, at the type 41 figure's Y and X
    // plus 4, remove this figure and add one to $DE70.
    case 0x501e: return adjust_word(field(0));
    case 0x5022: return branch(!negative);
    case 0x5024: case 0x503a: return publish(literal(),2);
    case 0x502a: return copy_local();
    case 0x5030: return move(0,load(address(),2));
    case 0x5034: return change(0,4,false,16);
    case 0x5036: return publish(d[0],2);
    case 0x5040: return field_literal(1);
    case 0x5046: return increment(1);

    // Type 43, a short burst. No test of byte +3; two phases.
    case 0x504c: return move(0,load(field(0),2));
    case 0x5050: return behavior_index();

    // Phase 0: front-priority flag 32, tiles $400, picture $5B574, frame 0, timer 7, phase 1,
    // and sound $A3 written straight to $D004.
    case 0x5060: return field_literal(1);
    case 0x5066: case 0x5074: case 0x507a: case 0x5080: return field_literal(2);
    case 0x506c: return field_literal(4);
    case 0x5086: return publish(literal(),1);

    // Phase 1: frames 0 to 4, each held 8 updates. Reaching 5 removes the burst.
    case 0x508e: return adjust_word(field(0));
    case 0x5092: return branch(!negative);
    case 0x5094: return field_literal(2);
    case 0x509a: return adjust_word(field(0),false);
    case 0x509e: return compare_field();
    case 0x50a4: return branch(!zero);
    case 0x50a6: return field_literal(1);

    // Type 44, the large figure that $8038 writes to $EC00 on arrival 14. Byte +3 skips it;
    // four phases.
    case 0x50ae: return test(load(field(0),1),8);
    case 0x50b2: return branch(!zero);
    case 0x50b4: return move(0,load(field(0),2));
    case 0x50b8: return behavior_index();

    // Phase 0: place it at X $210, Y $1F0, hidden (flag 2), tiles $400, picture $5CF30, frame
    // and base 3, wait 28, timer 10, phase 1.
    case 0x50d0: case 0x50d6: case 0x50e2: case 0x50f0: case 0x50f6: case 0x50fc: case 0x5102:
    case 0x5108: return field_literal(2);
    case 0x50dc: return field_literal(1);
    case 0x50e8: return field_literal(4);

    // Phase 1: after 29 updates clear the flags to show it and go to phase 2.
    case 0x5110: return adjust_word(field(0));
    case 0x5114: return branch(!negative);
    case 0x5116: return field_literal(1);
    case 0x511c: return field_literal(2);

    // Phase 2: after 11 updates read one byte per update from $51A0 (base 3): frames 3 and 4
    // alternate nine times, then 5 and 6. After 20 bytes set base 7 and phase 3.
    case 0x5124: return adjust_word(field(0));
    case 0x5128: return branch(!negative);
    case 0x512a: return move(0,load(field(0),2));
    case 0x512e: return adjust_word(field(0),false);
    case 0x5132: return point(1);
    case 0x5138: return offset(1,d[0]);
    case 0x513a: return move(0,load(r.a[1],1),8);
    case 0x513c: return add(0,load(field(0),2));
    case 0x5140: return write_field(d[0],0,false,2);
    case 0x5144: return compare_field();
    case 0x514a: return branch(!zero);
    case 0x514c: case 0x5152: case 0x5158: case 0x515e: return field_literal(2);

    // Phase 3: hold Y at $208. Each update the frame is 7 or 8 from the pattern at $454A; once
    // every 40 updates it shows frame 9 instead.
    case 0x5166: case 0x5192: case 0x5198: return field_literal(2);
    case 0x516c: return move(0,load(field(0),2));
    case 0x5170: return adjust_word(field(0),false);
    case 0x5174: return mask_at(0,true,2,false);
    case 0x517a: return point(1);
    case 0x5180: return offset(1,d[0]);
    case 0x5182: return move(0,load(r.a[1],1),8);
    case 0x5184: return add(0,load(field(0),2));
    case 0x5188: return write_field(d[0],0,false,2);
    case 0x518c: return adjust_word(field(0));
    case 0x5190: return branch(!negative);

    // Type 45, one of sixteen bursts that $DE52 writes from $EC00 on. No test of byte +3; two
    // phases.
    case 0x51b6: return move(0,load(field(0),2));
    case 0x51ba: return behavior_index();

    // Phase 0: keep home X and Y in +12 and +16, hide it with screen coordinates (flags 18),
    // burst picture $5B574 with tiles $400, frame -1, phase 1.
    case 0x51ca: case 0x51d0: return copy_object();
    case 0x51d6: return field_literal(1);
    case 0x51dc: case 0x51ea: case 0x51f0: return field_literal(2);
    case 0x51e2: return field_literal(4);

    // Phase 1: after the delay show it (flags 48), frames 0-4 every 8 updates, sound $A3 at 0.
    // Then three draws of $6B98: X, Y within -15..+16 of home and a delay of 0-31; hide.
    case 0x51f8: return adjust_word(field(0));
    case 0x51fc: return relative(!negative);
    case 0x5200: case 0x5258: return field_literal(2);
    case 0x5206: case 0x525e: return field_literal(1);
    case 0x520c: return test(load(field(0),2));
    case 0x5210: return branch(!negative);
    case 0x5212: return publish(literal(),1);
    case 0x5218: return adjust_word(field(0),false);
    case 0x521c: return compare_field();
    case 0x5222: return branch(!zero);
    case 0x5228: case 0x523c: case 0x5250: return filter(0);
    case 0x522c: case 0x5240: return change(0,literal(),true,16);
    case 0x5230: case 0x5244: return add(0,load(field(0),2));
    case 0x5234: case 0x5248: case 0x5254: return write_field(d[0],0,false,2);

    // Type 46. Byte +3 skips it; two phases, the second an idle return.
    case 0x5266: return test(load(field(0),1),8);
    case 0x526a: return branch(!zero);
    case 0x526c: return move(0,load(field(0),2));
    case 0x5270: return behavior_index();

    // Setup: tiles $400, picture $5C806, frame 3, shape 4, then phase 1. On the third visit
    // ($C743 = 3) in area 16 the figure is removed.
    case 0x5280: case 0x5294: case 0x529a: case 0x52b8: return field_literal(2);
    case 0x5286: return field_literal(4);
    case 0x528e: return copy_object();
    case 0x52a0: return move(0,load(address(),1),8);
    case 0x52a4: return compare(d[0],literal());
    case 0x52a8: case 0x52b0: return branch(!zero);
    case 0x52aa: return compare_local();
    case 0x52b2: return field_literal(1);

    // Type 47. Byte +3 skips it; two phases, the second an idle return.
    case 0x52c2: return test(load(field(0),1),8);
    case 0x52c6: return branch(!zero);
    case 0x52c8: return move(0,load(field(0),2));
    case 0x52cc: return behavior_index();

    // Setup: clear the depth word +18, show it (flags 0), tiles $2400, picture $5B5AC, shape
    // 6, then phase 1.
    case 0x52dc: case 0x52e8: case 0x52f6: case 0x52fc: return field_literal(2);
    case 0x52e2: return field_literal(1);
    case 0x52ee: return field_literal(4);

    // Type 48, a pair placed at X $F0 and $110. Byte +3 skips it; five phases, the last an
    // idle return.
    case 0x5306: return test(load(field(0),1),8);
    case 0x530a: return branch(!zero);
    case 0x530c: return move(0,load(field(0),2));
    case 0x5310: return behavior_index();

    // Setup: tiles $400, picture $5C806, frame 3, step count 0, shape 4, phase 1. If $C742 is
    // set already: X $118 frame 6 for the one at $110, else X $E8 frame 9, then phase 4.
    case 0x532c: case 0x533a: case 0x534c: case 0x5352: case 0x535e: case 0x5368: case 0x536e:
    case 0x537a: case 0x5380: return field_literal(2);
    case 0x5332: return field_literal(4);
    case 0x5340: return field_literal(1);
    case 0x5346: return copy_object();
    case 0x5358: return test(load(address(),1),8);
    case 0x535c: case 0x5378: return branch(zero);
    case 0x5364: return move(0,load(field(0),2));
    case 0x5374: return compare(d[0],literal(),16);

    // Phase 1: wait for the flag $C742 (set by $E05A), then phase 2.
    case 0x5388: return test(load(address(),1),8);
    case 0x538c: return branch(zero);
    case 0x538e: return field_literal(2);

    // Phase 2: the one at X $F0 takes base 6 and steps left; the other takes base 9 and steps
    // right. Phase 3 follows.
    case 0x5396: return compare_field();
    case 0x539c: return branch(!zero);
    case 0x539e: case 0x53a4: case 0x53ac: case 0x53b2: case 0x53b8: return field_literal(2);

    // Phase 3: a new leg frame every update from $39E4 for 8 updates (8 pixels), then stop,
    // frame 3 and the idle phase 4. The timer write at $53E0 is never read.
    case 0x53c0: return move(0,load(field(0),2));
    case 0x53c4: return adjust_word(field(0),false);
    case 0x53c8: return mask_at(0,true,2,false);
    case 0x53ce: return point(1);
    case 0x53d4: return offset(1,d[0]);
    case 0x53d6: return move(0,load(r.a[1],1),8);
    case 0x53d8: return add(0,load(field(0),2));
    case 0x53dc: return write_field(d[0],0,false,2);
    case 0x53e0: case 0x53f2: case 0x53f8: case 0x53fe: return field_literal(2);
    case 0x53e6: return adjust(field(0),1,false,true);
    case 0x53ea: return compare_field(0,1);
    case 0x53f0: return branch(!zero);

    // Type 49. Byte +3 skips it; two phases, the second an idle return.
    case 0x5408: return test(load(field(0),1),8);
    case 0x540c: return branch(!zero);
    case 0x540e: return move(0,load(field(0),2));
    case 0x5412: return behavior_index();

    // Setup: clear +18, show it, tiles $6449 (color line 3), picture $5C8E4, shape 12, phase 1.
    case 0x5422: case 0x542e: case 0x543c: case 0x5442: return field_literal(2);
    case 0x5428: return field_literal(1);
    case 0x5434: return field_literal(4);

    // Type 50. Byte +3 skips it; two phases, the second an idle return.
    case 0x544c: return test(load(field(0),1),8);
    case 0x5450: return branch(!zero);
    case 0x5452: return move(0,load(field(0),2));
    case 0x5456: return behavior_index();

    // Setup: show it, tiles $450, picture $5D17A, shape 4, phase 1. Removed when the first
    // party record ($E400) is empty or the flag $C737 is set.
    case 0x5466: case 0x5492: return field_literal(1);
    case 0x546c: case 0x547a: case 0x5480: return field_literal(2);
    case 0x5472: return field_literal(4);
    case 0x5486: return test(load(address(),2));
    case 0x548a: case 0x5490: return branch(zero);
    case 0x548c: return test(load(address(),1),8);

    // Type 51. Byte +3 skips it; two phases, the second an idle return.
    case 0x549a: return test(load(field(0),1),8);
    case 0x549e: return branch(!zero);
    case 0x54a0: return move(0,load(field(0),2));
    case 0x54a4: return behavior_index();

    // Setup: hidden (flag 2), clear +18, tiles $2449, picture $5C8E4, frame 1, shape 12, phase
    // 1. It is shown only on the third visit ($C743 = 3).
    case 0x54b4: case 0x54f0: return field_literal(1);
    case 0x54ba: case 0x54c0: case 0x54ce: case 0x54da: case 0x54e0: return field_literal(2);
    case 0x54c6: return field_literal(4);
    case 0x54d4: return copy_object();
    case 0x54e6: return move(0,load(address(),1),8);
    case 0x54ea: return compare(d[0],literal());
    case 0x54ee: return branch(!zero);

    // Type 52. No test of byte +3; two phases, the second an idle return.
    case 0x54fa: return move(0,load(field(0),2));
    case 0x54fe: return behavior_index();

    // Setup: picture $5D1A0, tiles $2405, shape 4, phase 1. The flags stay as placed.
    case 0x550e: return field_literal(4);
    case 0x5516: case 0x5522: case 0x5528: return field_literal(2);
    case 0x551c: return copy_object();

    // Type 53. No test of byte +3; two phases, the second an idle return.
    case 0x5532: return move(0,load(field(0),2));
    case 0x5536: return behavior_index();

    // Setup: clear +18, show it, tiles $2400, picture $5D182, phase 1. No contact shape is set.
    case 0x5546: case 0x5552: case 0x5560: return field_literal(2);
    case 0x554c: return field_literal(1);
    case 0x5558: return field_literal(4);

    // Type 54. No test of byte +3; two phases, the second an idle return.
    case 0x556a: return move(0,load(field(0),2));
    case 0x556e: return behavior_index();

    // Setup: show it, tiles $2400, the type 53 picture $5D182 with frame 1, phase 1. No
    // contact shape is set.
    case 0x557e: return field_literal(1);
    case 0x5584: case 0x5592: case 0x5598: return field_literal(2);
    case 0x558a: return field_literal(4);
    default: throw std::logic_error("Unknown cast continuation");
    }
}
} // namespace psii::timing
