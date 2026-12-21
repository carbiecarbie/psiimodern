// SPDX-License-Identifier: GPL-3.0-or-later
#include "game/town.h"

namespace psii::timing {
Step Town::update(Routine owner) {
    const U pc=r.pc;
    const auto site=region(pc);
    if(!site || site->owner!=owner) throw std::logic_error("Invalid town continuation");

    // The same short sequence selects the room, service phase, dialogue
    // or event. First scale the whole word, then apply the cartridge mask.
    // Even the branches to a shared answer have distinct timings and PCs.
    if(pc>=0xaf1e && pc<=0xe998) {
        for(const auto& table:town_tables) {
            if(pc<table.pc-6) break;
            if(pc!=table.pc-6 && pc!=table.pc-4 && pc!=table.pc) continue;
            const auto reg=table.reg();
            const auto choice=W(r.d[reg]);
            if(!table.accepts(pc,choice,r.prefetch)) throw std::logic_error("Invalid town table index");
            if(pc==table.pc-6) return logical_shift(reg,2);
            if(pc==table.pc-4) return filter(reg);
            return dispatch_offset(choice,false);
        }
    }

    // These unconditional links have the same boundaries in every
    // service. The static registry supplies the type and length. Only
    // the cartridge supplies the displacement or the address.
    switch(site->flow) {
    case Flow::Call:
        if(site->size==2) return local_call();
        return site->size==4?call():call_absolute();
    case Flow::Return: return finish();
    case Flow::Jump: return site->size==2?branch(true):relative();
    case Flow::Tail: return relative(true,Exit::Tail);
    default: break;
    }
    if(owner==Routine::Room) return room();
    if(pc<0xb666) return desk();
    if(pc<0xba54) return treatment();
    if(pc<0xbd80) return equipment_shop();
    if(pc<0xc044) return supply_shop();
    if(pc<0xc4ee) return storage();
    if(pc<0xcbce) return travel();
    if(pc<0xd006) return departures();
    if(pc<0xd13a) return transactions();
    if(pc<0xddb0) return interaction();
    if(pc<0xe4f8) return story();
    return contents();
}

Step Town::room() {
    const auto& d=r.d;
    const bool zero=r.sr&Zero;
    switch(r.pc) {
    // Clear the object and panel records after turning off the
    // picture. A new desk starts with an opening request.
    case 0x826a: case 0x8280: case 0x83ca: return interrupt_mask();
    case 0x826e: case 0x83bc: case 0x840e: return word_to(0);
    case 0x8272: return keep(0);
    case 0x8276: case 0x83c4: return send(d[0],2);
    case 0x8284: case 0x8294: return local_point(6);
    case 0x8288: case 0x8298: return move(7,0,32);
    case 0x828a: case 0x829a: return move(6,literal());
    case 0x828e: case 0x829e: return append(6,d[7],4);
    case 0x8290: case 0x82a0: return repeat(6);
    case 0x82a4: case 0x82aa: case 0x82b0: return request();
    case 0x82b6: return cursor(0,immediate());
    case 0x82bc: return publish(r.a[0],4);
    case 0x82c0: return move(0,2,32);
    case 0x82c6: case 0x836a: case 0x8420: return send(immediate(),4);

    // A few locations supply their own scenery. Flight can skip the
    // normal greeting, while a special transition fills video memory.
    case 0x82d0: case 0x82d8: case 0x82e0: case 0x82e8: case 0x8318: return compare_local();
    case 0x82d6: case 0x82de: case 0x82e6: case 0x82ee: return branch(zero);
    case 0x82f0: case 0x8304: case 0x8364: return point(0);
    case 0x82fa: return move(0,17,32);
    case 0x830e: return move(0,43,32);
    case 0x831e: case 0x8352: return branch(!zero);
    case 0x8320: return increment(5);
    case 0x8326: return point(6);
    case 0x832c: case 0x8330: case 0x8334: case 0x8338: case 0x833c: case 0x8340:
    case 0x8354: return write_word(6,literal());
    case 0x8344: return send(literal(),2);
    case 0x834c: return move(7,load(r.a[6],2));
    case 0x834e: return filter(7);
    case 0x8358: case 0x838c: return increment(1);
    case 0x835c: return move(0,1,32);
    case 0x8378: case 0x83ac: case 0x8408: return point(1);
    case 0x837e: return move(0,immediate(),32);
    case 0x8384: return move(1,29,32);
    case 0x8386: return move(2,13,32);
    case 0x8390: return move(0,59,32);

    // Restore the picture and play the service sound. Each update
    // visits objects, the desk, the text layout and the palette in order.
    case 0x839a: case 0x842e: return move(0,0,32);
    case 0x839c: case 0x83a0: case 0x83a4: case 0x83a8: return publish(d[0],4);
    case 0x83b2: return offset(1,load(address(),2));
    case 0x83b6: case 0x8430: return move(0,load(r.a[1],1),8);
    case 0x83c0: return combine(0,d[0]|literal());
    case 0x83d6: return record_byte();
    case 0x83f8: return pending();
    case 0x83fc: return branch(!zero);
    case 0x83fe: return compare_panel_key();
    case 0x8404: case 0x8412: return branch(zero);

    // Portrait zero and numbers from 31 up skip the picture.
    case 0x8414: return compare(d[0],literal(),16);
    case 0x8418: return branch(!(r.sr&Carry));
    case 0x841a: return logical_shift(0,2);
    case 0x841c: return offset(1,d[0]);
    case 0x841e: return cursor(0,load(r.a[1],4));
    case 0x8432: return move(1,d[0]);
    case 0x8438: return move(0,d[1]);
    default: throw std::logic_error("Unknown room update");
    }
}
} // namespace psii::timing
