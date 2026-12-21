// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/town.h"

namespace psii::timing {
Step Town::interaction() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // An open panel or a transition can veto a new conversation.
    // A conversation already in progress keeps its object and phase.
    case 0xd7be: case 0xd7c4: case 0xd7ca: case 0xd7d0:
    case 0xd7de: case 0xd7e4: case 0xd886: return pending();
    case 0xd7c2: case 0xd7c8: case 0xd7ce: case 0xd7d4: case 0xd7e2:
    case 0xd7e8: case 0xd7ee: case 0xd7f8: return branch(!zero);
    case 0xd7d6: return word_to(2);
    case 0xd7da: case 0xd88a: return relative(!zero);
    case 0xd7ea: return test(load(address(),1),8);
    case 0xd7f0: case 0xd864: case 0xd890: return byte_to(0);
    case 0xd7f4: return register_flag(0);
    case 0xd7fc: return record_byte();

    // Check the square in front of the leader. A person may turn to
    // face the speaker. A missed search has its own interaction number.
    case 0xd802: case 0xd896: return local_point(0);
    case 0xd806: return move(6,load(field(0),2));
    case 0xd80a: case 0xd816: return branch(zero);
    case 0xd80c: return contact_direction();
    case 0xd810: return move(0,d[6]);
    case 0xd818: return point(2);
    case 0xd81e: return offset(2,d[0]);
    case 0xd820: case 0xd826: return test(load(field(1),2));
    case 0xd824: case 0xd82a: case 0xd832: return branch(!zero);
    case 0xd82c: return compare_field(1,1);
    case 0xd834: case 0xd862: case 0xd88e: return move(0,0,32);
    case 0xd836: return move(0,load(r.a[2],1),8);
    case 0xd838: case 0xd83c: return write_field(d[0],1,false,2);
    case 0xd840: return write_field(literal(),1);
    case 0xd846: return move(4,load(field(1),2));
    case 0xd84a: case 0xd850: case 0xd856: return request();
    case 0xd85c: return publish(d[4],2);
    case 0xd860: return move(2,0,32);
    case 0xd894: return move(1,d[0]);
    case 0xd89a: return offset(0,d[0]);

    // The empty square can also be a way off the vehicle. Look up
    // the offset for this facing, test the terrain and then finish
    // the separation by parking the vehicle on its tile.
    case 0xd9aa: return test(d[2]);
    case 0xd9ac: case 0xd9b2: case 0xd9b8: case 0xda00: return branch(!zero);
    case 0xd9ae: case 0xd9b4: return pending();
    case 0xd9ba: case 0xda02: case 0xda1a: case 0xda3e: case 0xda60: return request();
    case 0xd9c0: case 0xda20: case 0xda66: return increment(1);
    case 0xd9c6: return local_point(0);
    case 0xd9ca: case 0xd9f2: case 0xda10: return point(1);
    case 0xd9d0: return move(0,load(field(0),2));
    case 0xd9d4: return branch(zero);
    case 0xd9d6: return contact_direction(0);
    case 0xd9da: return add(0,d[0]);
    case 0xd9dc: return move(4,load(indexed(1,0),1),8);
    case 0xd9e0: return move(4,std::int8_t(d[4]));
    case 0xd9e2: return add_to_word(address(),d[4]);
    case 0xd9e6: return change(0,1,false,16);
    case 0xd9e8: return move(5,load(indexed(1,0),1),8);
    case 0xd9ec: return move(5,std::int8_t(d[5]));
    case 0xd9ee: return add_to_word(address(),d[5]);
    case 0xd9f8: case 0xda16: return publish(r.a[1],4);
    case 0xda08: return record_byte();
    case 0xda26: case 0xda32: case 0xda48: return word_to(0);
    case 0xda2a: case 0xda36: return filter(0);
    case 0xda2e: case 0xda3a: return publish(d[0],2);
    case 0xda44: return local_point(1);
    case 0xda4c: return write_field(literal(),1,false,2);
    case 0xda52: return write_field(load(address(),2),1,true,2);
    case 0xda58: return offset(1,literal());
    case 0xda5c: return repeat(0);

    // Scenery, boarding and a return to the previous location. The
    // return waits for acknowledgement from the sound driver.
    case 0xda74: case 0xda80: case 0xda8c: case 0xda98: case 0xdaba:
    case 0xdac8: case 0xdad8: case 0xdae4: case 0xdb08: case 0xdb84: return request();
    case 0xda7a: case 0xda86: case 0xda92: case 0xda9e: case 0xdace: case 0xdaea:
    case 0xdb1c: case 0xdb2a: case 0xdb38: case 0xdb46: case 0xdb54: case 0xdb62:
    case 0xdb70: case 0xdb7e: case 0xdb8a: return increment(1);
    case 0xdaa4: case 0xdad4: return test(d[2]);
    case 0xdaa6: case 0xdaac: case 0xdad6: case 0xdae2: case 0xdaf4: case 0xdb1a: return branch(!zero);
    case 0xdaa8: return compare_byte_at(0);
    case 0xdaae: return adjust(r.a[0],1,false,true);
    case 0xdab0: case 0xdb22: case 0xdb30: case 0xdb3e: case 0xdb4c:
    case 0xdb5a: case 0xdb68: case 0xdb76: return notice();
    case 0xdac2: case 0xdaf6: case 0xdafc: case 0xdb02: return copy_local();
    case 0xdae0: return change(2,1,true,16);
    case 0xdaf0: return pending();
    case 0xdb0e: return record_byte();
    case 0xdb14: return compare_panel_key();

    // Some objects share the chest handout. Its return determines
    // whether to advance, offer a second item or retry this one.
    case 0xdb90: case 0xdbb2: case 0xdc36: return test(d[2]);
    case 0xdb92: case 0xdb96: case 0xdbb4: case 0xdbd6: case 0xdbe8: case 0xdbfa:
    case 0xdc02: case 0xdc0a: case 0xdc20: case 0xdc38: case 0xdc42: case 0xdc4e: return branch(!zero);
    case 0xdb94: case 0xdbf8: case 0xdc1e: case 0xdc40: return test(load(r.a[0],1),8);
    case 0xdb98: case 0xdba0: case 0xdbc8: case 0xdbea: case 0xdc12: case 0xdc2a:
    case 0xdc3a: case 0xdc50: case 0xdc58: case 0xdc84: case 0xdc90: case 0xdc9c: return request();
    case 0xdba6: case 0xdbce: case 0xdbd8: case 0xdc0c: case 0xdc18: case 0xdc30:
    case 0xdc5e: case 0xdc7e: case 0xdc8a: case 0xdc96: case 0xdca2: return increment(1);
    case 0xdbac: return move(0,11,32);
    case 0xdbb6: return move(0,load(r.a[0],1),8);
    case 0xdbb8: return compare(d[0],literal(),8);
    case 0xdbbc: case 0xdbe0: return branch(zero);
    case 0xdbbe: return notice();
    case 0xdbd4: return change(2,1,true,16);
    case 0xdbdc: return compare_byte_at(0);
    case 0xdbe2: return move(0,1,32);
    case 0xdbf2: return move(0,9,32);
    case 0xdbfc: return move(0,10,32);
    case 0xdc04: return compare_local();
    case 0xdc22: return change(0,literal(),true,16);
    case 0xdc44: return move(2,9,32);
    case 0xdc46: return publish(d[2],1);
    case 0xdc64: return adjust(r.a[0],1,false,true);
    case 0xdc6a: case 0xdc78: return record_byte();
    case 0xdc70: return word_to(1);

    // A separate fight temporarily replaces the active lineup. Keep
    // the old order and size until it is time to rejoin the party.
    case 0xdca8: case 0xdd52: return test(d[2]);
    case 0xdcaa: case 0xdcbe: case 0xdcc4: case 0xdce2: case 0xdcf2:
    case 0xdd54: case 0xdd5a: case 0xdd6c: case 0xdd7e: return branch(!zero);
    case 0xdcac: case 0xdcc6: case 0xdce4: case 0xdcfa: case 0xdd06: case 0xdd16:
    case 0xdd22: case 0xdd4a: case 0xdd5c: case 0xdd62: case 0xdd6e:
    case 0xdd92: case 0xdda8: return request();
    case 0xdcb2: case 0xdcd2: case 0xdd34: case 0xdd3c: return notice();
    case 0xdcbc: case 0xdce0: case 0xdcf0: case 0xdd58: return change(2,1,true,16);
    case 0xdcc0: case 0xdcf4: case 0xdd68: case 0xdd7a: case 0xdda2: return pending();
    case 0xdccc: case 0xdcda: case 0xdcea: case 0xdd00: case 0xdd0c:
    case 0xdd12: case 0xdd74: return increment(1);
    case 0xdcf8: case 0xdda6: return branch(zero);
    case 0xdd1c: case 0xdd9a: return record_byte();
    case 0xdd28: case 0xdd2e: case 0xdd80: case 0xdd86: return copy_local(4);
    case 0xdd44: case 0xdd8c: return copy_local();
    default: throw std::logic_error("Unknown interaction step");
    }
}
} // namespace psii::timing
