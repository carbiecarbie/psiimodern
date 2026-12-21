// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/battle.h"

namespace psii::timing {
Step Battle::turns() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero,negative=r.sr&Negative,carry=r.sr&Carry;
    switch(r.pc) {
    // Each update: wait while a window, layout, message or fighter's action is pending. Step
    // zero restarts the phase at step one. $CC00 selects commands, fighting or escape.
    case 0xeada: case 0xeae0: case 0xeae6: case 0xeaec: return test(load(address(),2));
    case 0xeade: case 0xeae4: case 0xeaea: case 0xeaf0: case 0xeaf6: return branch(!zero);
    case 0xeaf2: return move(1,load(address(),2));
    case 0xeaf8: case 0xeafe: case 0xeb04: return publish(literal(),2);
    case 0xeb0c: return move(0,0,32);
    case 0xeb0e: return move(0,load(address(),1),8);
    case 0xeb12: return logical_shift(0,2);
    case 0xeb14: return filter(0);

    // Command menus: the step in $DE58 selects one of five handlers.
    case 0xeb28: return logical_shift(1,2);
    case 0xeb2a: return filter(1);

    // Open the main battle menu (layout $660) and advance.
    case 0xeb46: return publish(literal(),2);
    case 0xeb4c: return increment(1);

    // The first choice fights with the stored commands (phase one, $CC02 set). Any other
    // choice opens the second menu (layout $661).
    case 0xeb52: return move(0,load(address(),2));
    case 0xeb56: return branch(!zero);
    case 0xeb58: case 0xeb64: case 0xeb6c: return publish(literal(),2);
    case 0xeb5e: return publish(literal(),1);
    case 0xeb72: return increment(1);

    // A later choice in the second menu starts an escape (phase two). The first places the
    // cursor object (type 5) beside the party to choose a member.
    case 0xeb78: return move(0,load(address(),2));
    case 0xeb7c: return branch(zero);
    case 0xeb7e: return publish(literal(),2);
    case 0xeb84: return publish(literal(),1);
    case 0xeb8c: return local_point(0);
    case 0xeb90: return move(3,load(address(),2));
    case 0xeb94: return change(3,1,false,16);
    case 0xeb96: return logical_shift(3,6);
    case 0xeb98: return offset(0,d[3]);
    case 0xeb9a: return write_word(0,literal());
    case 0xeb9e: case 0xebaa: case 0xebb0: return field_literal(2);
    case 0xeba4: return write_field(load(address(),2),0,true,2);
    case 0xebb6: return increment(1);

    // Wait for B or C at the member cursor. B reopens the second menu and removes the
    // cursor. After a refusal message, close it and wait again.
    case 0xebbc: return test(load(address(),2));
    case 0xebc0: case 0xebd0: return branch(!zero);
    case 0xebc2: return move(0,load(address(),1),8);
    case 0xebc6: case 0xebcc: return keep(0);
    case 0xebca: return branch(zero);
    case 0xebd2: return increment(-2);
    case 0xebd6: return local_point(1);
    case 0xebda: return move(0,load(address(),2));
    case 0xebde: return change(0,1,false,16);
    case 0xebe0: return logical_shift(0,6);
    case 0xebe2: return offset(1,d[0]);
    case 0xebe4: return write_word(1,literal());
    case 0xebea: case 0xebf0: return publish(literal(),2);

    // C picks the member at the cursor row through the table at $EC58, shifted by one for
    // one or two members. A member without life is refused (message 6).
    case 0xebf8: case 0xec1a: case 0xec26: return local_point(0);
    case 0xebfc: case 0xec16: return move(1,0,32);
    case 0xebfe: return move(1,load(address(),1),8);
    case 0xec02: return write_word(0,d[1]);
    case 0xec04: return point(0);
    case 0xec0a: return compare_local();
    case 0xec10: return branch(!carry);
    case 0xec12: return quick_advance(0,1);
    case 0xec14: case 0xec1e: return offset(0,d[1]);
    case 0xec18: return move(1,load(r.a[0],1),8);
    case 0xec20: return move(0,load(r.a[0],2));
    case 0xec22: return publish(d[0],2);
    case 0xec2a: return logical_shift(0,6);
    case 0xec2c: return offset(0,d[0]);
    case 0xec2e: return test(load(r.a[0],2));
    case 0xec30: return branch(!zero);
    case 0xec32: case 0xec38: case 0xec4c: return publish(literal(),2);
    case 0xec3e: case 0xec52: return increment(1);
    case 0xec44: return notice();

    // After a refusal, close the windows and reopen the command list. Otherwise the answer
    // selects attack, technique, item or defense. Defense needs no further choice.
    case 0xec5c: return test(load(address(),2));
    case 0xec60: return branch(!zero);
    case 0xec62: return move(1,0,32);
    case 0xec64: return move(2,0,32);
    case 0xec66: return move(0,load(address(),2));
    case 0xec6a: return logical_shift(0,2);
    case 0xec6c: return filter(0);
    case 0xec74: case 0xec7a: case 0xec80: case 0xec86: return publish(literal(),2);

    // Attack: refuse a member with both weapon slots empty. With two enemy groups present ask
    // which one. The second group stores the number of its first enemy ($CB02).
    case 0xec9e: return move(1,load(address(),2));
    case 0xeca2: case 0xecb2: case 0xecb6: return branch(!zero);
    case 0xeca4: return local_point(0);
    case 0xeca8: return move(0,load(address(),2));
    case 0xecac: return logical_shift(0,6);
    case 0xecae: return offset(0,d[0]);
    case 0xecb0: return test(take(0,1),8);
    case 0xecb4: return test(load(r.a[0],1),8);
    case 0xecb8: case 0xecbe: case 0xecd6: case 0xecdc: case 0xecfa: return publish(literal(),2);
    case 0xecc4: case 0xece2: case 0xed00: return increment(1);
    case 0xecca: case 0xecd0: case 0xecee: case 0xecf4: return test(load(address(),2));
    case 0xecce: case 0xecd4: case 0xecf2: case 0xecf8: return branch(negative);
    case 0xece8: return change(1,1,true,16);
    case 0xecea: return relative(!zero);
    case 0xed06: return move(1,0,32);
    case 0xed08: case 0xed0e: return move(2,load(address(),2));
    case 0xed0c: return branch(zero);

    // Technique: refuse a member who knows none ($C025). Otherwise open the technique list
    // (window 102).
    case 0xed16: return move(1,load(address(),2));
    case 0xed1a: case 0xed2a: return branch(!zero);
    case 0xed1c: return local_point(0);
    case 0xed20: return move(0,load(address(),2));
    case 0xed24: return logical_shift(0,6);
    case 0xed26: return offset(0,d[0]);
    case 0xed28: return test(load(r.a[0],1),8);
    case 0xed2c: case 0xed32: case 0xed3e: case 0xed44: return publish(literal(),2);
    case 0xed38: case 0xed4a: return increment(1);

    // Read the cost from the eight-byte row at $1356D and refuse when points run short. The
    // next byte decides the target: none, an enemy group or a member chosen by cursor.
    case 0xed50: return change(1,1,true,16);
    case 0xed52: return relative(!zero);
    case 0xed56: return local_point(2);
    case 0xed5a: return move(0,load(address(),2));
    case 0xed5e: return logical_shift(0,6);
    case 0xed60: return offset(2,d[0]);
    case 0xed62: return move(2,load(r.a[2],2));
    case 0xed64: return point(3);
    case 0xed6a: return move(0,load(address(),1),8);
    case 0xed6e: case 0xed9a: return filter(0);
    case 0xed72: return logical_shift(0,3);
    case 0xed74: return offset(3,d[0]);
    case 0xed76: return move(0,0,32);
    case 0xed78: return move(0,take(3),8);
    case 0xed7a: return change(2,d[0],true,16);
    case 0xed7c: return branch(!carry);
    case 0xed7e: case 0xed84: case 0xed8a: case 0xedb2: case 0xedb8: case 0xedc4:
        return publish(literal(),2);
    case 0xed90: case 0xedfa: return increment(1);
    case 0xed96: return move(2,0,32);
    case 0xed98: return move(0,load(r.a[3],1),8);
    case 0xed9e: return relative(zero);
    case 0xeda2: return test(load(r.a[3],1),8);
    case 0xeda4: return branch(!negative);
    case 0xeda6: case 0xedac: return test(load(address(),2));
    case 0xedaa: case 0xedb0: return branch(negative);
    case 0xedbe: return increment(2);
    case 0xedca: return increment(3);
    case 0xedd0: return local_point(0);
    case 0xedd4: return move(3,load(address(),2));
    case 0xedd8: return change(3,1,false,16);
    case 0xedda: return logical_shift(3,6);
    case 0xeddc: return offset(0,d[3]);
    case 0xedde: return write_word(0,literal());
    case 0xede2: case 0xedee: case 0xedf4: return field_literal(2);
    case 0xede8: return write_field(load(address(),2),0,true,2);

    // Wait for B or C at the member cursor. B reopens the technique list. C stores the member
    // at that row as the target, then the windows close and the command is stored.
    case 0xee00: case 0xee60: return change(1,1,true,16);
    case 0xee02: case 0xee12: case 0xee62: return branch(!zero);
    case 0xee04: case 0xee6a: return move(0,load(address(),1),8);
    case 0xee08: case 0xee0e: return keep(0);
    case 0xee0c: return branch(zero);
    case 0xee14: case 0xee76: case 0xee80: return publish(literal(),2);
    case 0xee1a: return increment(-1);
    case 0xee20: case 0xee38: return move(1,0,32);
    case 0xee22: case 0xee8c: return move(1,load(address(),1),8);
    case 0xee26: return point(0);
    case 0xee2c: return compare_local();
    case 0xee32: return branch(!carry);
    case 0xee34: return quick_advance(0,1);
    case 0xee36: case 0xee40: return offset(0,d[1]);
    case 0xee3a: return move(1,load(r.a[0],1),8);
    case 0xee3c: return local_point(0);
    case 0xee42: return move(0,load(r.a[0],2));
    case 0xee44: return publish(d[0],2);
    case 0xee48: case 0xee86: return increment(1);
    case 0xee4c: return local_point(1);
    case 0xee50: return move(0,load(address(),2));
    case 0xee54: return change(0,1,false,16);
    case 0xee56: return logical_shift(0,6);
    case 0xee58: return offset(1,d[0]);
    case 0xee5a: return write_word(1,literal());
    case 0xee64: return point(3);
    case 0xee6e: return filter(0);
    case 0xee72: return logical_shift(0,3);
    case 0xee74: return offset(3,d[0]);
    case 0xee7c: return test(load(r.a[3],1),8);
    case 0xee7e: return branch(!negative);
    case 0xee90: return filter(1);
    case 0xee94: return move(2,load(address(),2));

    // Item: refuse an empty bag. Otherwise open the item list (window 103). Items 17 to 20
    // and 22 need a member as target. The others are stored at once.
    case 0xee9c: return move(1,load(address(),2));
    case 0xeea0: case 0xeeb0: return branch(!zero);
    case 0xeea2: case 0xef02: return local_point(0);
    case 0xeea6: return move(0,load(address(),2));
    case 0xeeaa: return logical_shift(0,6);
    case 0xeeac: return offset(0,d[0]);
    case 0xeeae: return test(load(r.a[0],1),8);
    case 0xeeb2: case 0xeeb8: case 0xeec4: case 0xeeca: case 0xeef6: return publish(literal(),2);
    case 0xeebe: case 0xeed0: case 0xef2c: return increment(1);
    case 0xeed6: return change(1,1,true,16);
    case 0xeed8: return relative(!zero);
    case 0xeedc: return move(0,load(address(),1),8);
    case 0xeee0: return filter(0);
    case 0xeee4: case 0xeeea: case 0xeef0: return compare(d[0],literal(),16);
    case 0xeee8: return branch(carry);
    case 0xeeee: return branch(carry || zero);
    case 0xeef4: return branch(zero);
    case 0xeefc: return increment(2);
    case 0xef06: return move(3,load(address(),2));
    case 0xef0a: return change(3,1,false,16);
    case 0xef0c: return logical_shift(3,6);
    case 0xef0e: return offset(0,d[3]);
    case 0xef10: return write_word(0,literal());
    case 0xef14: case 0xef20: case 0xef26: return field_literal(2);
    case 0xef1a: return write_field(load(address(),2),0,true,2);

    // Wait for B or C at the member cursor. B reopens the item list. C stores the member at
    // that row as the target and closes the list.
    case 0xef32: return change(1,1,true,16);
    case 0xef34: case 0xef44: return branch(!zero);
    case 0xef36: return move(0,load(address(),1),8);
    case 0xef3a: case 0xef40: return keep(0);
    case 0xef3e: return branch(zero);
    case 0xef46: case 0xef7a: return publish(literal(),2);
    case 0xef4c: return increment(-1);
    case 0xef52: case 0xef6a: return move(1,0,32);
    case 0xef54: case 0xef98: return move(1,load(address(),1),8);
    case 0xef58: return point(0);
    case 0xef5e: return compare_local();
    case 0xef64: return branch(!carry);
    case 0xef66: return quick_advance(0,1);
    case 0xef68: case 0xef72: return offset(0,d[1]);
    case 0xef6c: return move(1,load(r.a[0],1),8);
    case 0xef6e: return local_point(0);
    case 0xef74: return move(0,load(r.a[0],2));
    case 0xef76: return publish(d[0],2);
    case 0xef80: return increment(1);
    case 0xef84: return local_point(1);
    case 0xef88: return move(0,load(address(),2));
    case 0xef8c: return change(0,1,false,16);
    case 0xef8e: return logical_shift(0,6);
    case 0xef90: return offset(1,d[0]);
    case 0xef92: return write_word(1,literal());
    case 0xef9c: return filter(1);
    case 0xefa0: return move(2,load(address(),2));

    // Store command, value and target in the member's 16-byte record at $CC10. Refresh the
    // status windows and go back to the main menu.
    case 0xefa4: case 0xefb8: return local_point(0);
    case 0xefa8: case 0xefc0: return move(0,load(address(),2));
    case 0xefac: return logical_shift(0,4);
    case 0xefae: return offset(0,d[0]);
    case 0xefb0: return append(0,load(address(),2),2);
    case 0xefb4: case 0xefc4: return append(0,d[1],2);
    case 0xefb6: return write_word(0,d[2]);
    case 0xefbc: return move(1,literal());
    case 0xefc6: return change(1,1,false,16);
    case 0xefc8: return repeat(0);
    case 0xefcc: return write_word(0,literal());
    case 0xefd0: return increment(-4);

    // Fighting: the step in $DE58 selects order, checks, next fighter, end of round, defeat,
    // experience, money, levels or the return to the map.
    case 0xefd6: return logical_shift(1,2);
    case 0xefd8: return filter(1);

    // Build the turn order at $CCA0. Unless the enemies have a free round, each able member
    // gets agility plus a draw from 0 to 15. An attacker gets a second place.
    case 0xf004: case 0xf014: return local_point(0);
    case 0xf008: return move(3,15,32);
    case 0xf00a: return append(0,immediate(),4);
    case 0xf010: case 0xf05c: return repeat(3);
    case 0xf018: return test(load(address(),2));
    case 0xf01c: case 0xf056: return branch(!zero);
    case 0xf01e: return local_point(1);
    case 0xf022: return move(3,load(address(),2));
    case 0xf026: return local_point(2);
    case 0xf02a: return move(1,take(1,2));
    case 0xf02c: return move(2,d[1]);
    case 0xf02e: return logical_shift(1,6);
    case 0xf030: return offset(2,d[1]);
    case 0xf032: return test(load(field(2),2));
    case 0xf036: return branch(zero);
    case 0xf038: return local_point(5);
    case 0xf03c: return move(1,d[2]);
    case 0xf03e: return logical_shift(1,4);
    case 0xf040: return offset(5,d[1]);
    case 0xf048: return filter(0);
    case 0xf04c: return add(0,load(field(2),2));
    case 0xf050: case 0xf058: return append(0,d[2],2);
    case 0xf052: case 0xf05a: return append(0,d[0],2);
    case 0xf054: return test(load(r.a[5],2));
    case 0xf060: return publish(literal(),2);

    // Each of the twelve enemy records at $C200 with life left gets a place by the same
    // rule. Enemies are fighters 8 to 19.
    case 0xf066: return local_point(2);
    case 0xf06a: return move(4,8,32);
    case 0xf06c: return move(3,11,32);
    case 0xf06e: return test(load(field(2),2));
    case 0xf072: return branch(zero);
    case 0xf074: return append(0,d[4],2);
    case 0xf07c: return filter(0);
    case 0xf080: return add(0,load(field(2),2));
    case 0xf084: return append(0,d[0],2);
    case 0xf086: return offset(2,literal());
    case 0xf08a: return change(4,1,false,16);
    case 0xf08c: return repeat(3);

    // Sort the first fifteen places by speed, fastest first. On a tie the later place moves
    // ahead. The round starts at place zero.
    case 0xf090: return local_point(0);
    case 0xf094: return move(3,13,32);
    case 0xf096: return cursor(1,r.a[0]);
    case 0xf098: case 0xf0a8: return quick_advance(1,4);
    case 0xf09a: return move(2,d[3]);
    case 0xf09c: return move(0,load(r.a[0],4),32);
    case 0xf09e: return move(1,load(r.a[1],4),32);
    case 0xf0a0: return compare(d[1],d[0],16);
    case 0xf0a2: return branch(carry);
    case 0xf0a4: return port_address(d[0],1);
    case 0xf0a6: return port_address(d[1],0);
    case 0xf0aa: return repeat(2);
    case 0xf0ae: return quick_advance(0,4);
    case 0xf0b0: return repeat(3);
    case 0xf0b4: return publish(literal(),2);
    case 0xf0ba: return increment(1);

    // Wait for the effect objects at $EC00. Refresh the status windows and clear the damage
    // figures. A member without life or with status bit 14 is out. Nobody left: defeat.
    case 0xf0c0: case 0xf108: return local_point(0);
    case 0xf0c4: return move(1,15,32);
    case 0xf0c6: case 0xf11a: return test(load(r.a[0],2));
    case 0xf0c8: return relative(!zero);
    case 0xf0cc: return offset(0,literal());
    case 0xf0d0: case 0xf11e: return repeat(1);
    case 0xf0d4: case 0xf100: return local_point(1);
    case 0xf0d8: return append(1,literal(),2);
    case 0xf0dc: case 0xf0e2: case 0xf0f0: return append(1,immediate(),4);
    case 0xf0e8: return compare_local();
    case 0xf0ee: return branch(!carry);
    case 0xf0f6: return move(0,0,32);
    case 0xf0f8: case 0xf0fc: return publish(d[0],2);
    case 0xf104: return move(1,load(address(),2));
    case 0xf10c: return move(0,take(1,2));
    case 0xf10e: return logical_shift(0,6);
    case 0xf110: return offset(0,d[0]);
    case 0xf112: return move(0,take(0,2));
    case 0xf114: return register_bit(0,Bit::Test);
    case 0xf118: case 0xf11c: return branch(!zero);
    case 0xf122: case 0xf128: return publish(literal(),2);
    case 0xf12e: return increment(3);

    // No enemy object left at $E800 means victory: set the reward wait ($CC94 = 30) and go
    // to experience. Otherwise clear every fighter's go flag and take the next turn.
    case 0xf134: case 0xf16e: return local_point(0);
    case 0xf138: return move(1,literal());
    case 0xf13c: return move(0,7,32);
    case 0xf13e: return test(load(r.a[0],2));
    case 0xf140: case 0xf164: return branch(!zero);
    case 0xf142: return offset(0,d[1]);
    case 0xf144: case 0xf17e: return repeat(0);
    case 0xf148: case 0xf14e: case 0xf158: return publish(literal(),2);
    case 0xf154: return increment(4);
    case 0xf15e: return compare_local();
    case 0xf166: return publish(literal(),1);
    case 0xf172: return move(0,15,32);
    case 0xf174: return field_literal(1);
    case 0xf17a: return offset(0,literal());
    case 0xf182: return increment(1);

    // Take the next place. A zero place ends the round. Skip a fighter whose object is gone
    // or in state 3. Otherwise set its go flag and hold the turns until it has acted.
    case 0xf188: case 0xf1a0: return local_point(0);
    case 0xf18c: return move(0,load(address(),2));
    case 0xf190: return logical_shift(0,2);
    case 0xf192: case 0xf1a6: return offset(0,d[0]);
    case 0xf194: return move(0,load(r.a[0],4),32);
    case 0xf196: return branch(!zero);
    case 0xf198: case 0xf1a8: return increment(1);
    case 0xf19e: return swap(0);
    case 0xf1a4: return logical_shift(0,7);
    case 0xf1ac: return mask_word(true);
    case 0xf1b2: return test(load(r.a[0],2));
    case 0xf1b4: case 0xf1bc: return branch(zero);
    case 0xf1b6: return compare_field();
    case 0xf1be: return object_flag(Bit::Set);
    case 0xf1c4: return publish(literal(),2);
    case 0xf1ca: return increment(-1);

    // End of a round. A press during the round ($CC04) returns to the command menus.
    // Otherwise build a new order and keep fighting.
    case 0xf1d0: return test(load(address(),2));
    case 0xf1d4: return branch(zero);
    case 0xf1d6: case 0xf1dc: case 0xf1e8: return publish(literal(),2);
    case 0xf1e2: return publish(literal(),1);
    case 0xf1f0: return increment(-3);

    // Defeat: show the message, with a second one when nobody has life. The single fight
    // ($CB00 = $100) restores the saved party, and with a survivor returns to the map.
    case 0xf1f6: return test(load(address(),2));
    case 0xf1fa: case 0xf208: case 0xf240: case 0xf254: return branch(!zero);
    case 0xf1fc: case 0xf21c: case 0xf222: case 0xf246: return publish(literal(),2);
    case 0xf202: case 0xf24e: return compare_local();
    case 0xf20a: case 0xf210: return publish(load(address(),4),4);
    case 0xf216: return copy_local();
    case 0xf228: return increment(1);
    case 0xf22c: return local_point(1);
    case 0xf230: return move(1,load(address(),2));
    case 0xf234: return local_point(0);
    case 0xf238: return move(0,take(1,2));
    case 0xf23a: return logical_shift(0,6);
    case 0xf23c: return offset(0,d[0]);
    case 0xf23e: return test(load(r.a[0],2));
    case 0xf242: return repeat(1);
    case 0xf256: case 0xf25c: case 0xf266: return publish(literal(),1);
    default: throw std::logic_error("Unknown turns continuation");
    }
}
} // namespace psii::timing
