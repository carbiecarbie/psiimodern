// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/display.h"

namespace psii::timing {
// Map updates share the display's transfer and object timing. The cartridge
// supplies all coordinates, patterns, offsets and resource pointers.
struct Exploration : Display {
    Step populate();
    Step party_graphics();
    Step terrain();
    Step scroll_view();
    Step redraw_strips();
    Step block_location();
    Step load_area();
    Step change_landscape();
    Step preserve_coordinates(bool all,bool restore);
    Step raise_bit(unsigned reg);
    Step movement();
    Step contact();
    Step map_exit();
    Step landing();
    Step hazard();
    Step compare_record() {
        sum(r.a[0],std::int16_t(literal()),32,true,true);
        next(true);
        clocks(2);
        return {};
    }
    Step compare_byte_at(unsigned a) {
        const B operand=literal();
        return compare(load(r.a[a],1),operand);
    }
    Step add_to_word(U dest,U amount,bool subtract=false) {
        const W value=sum(load(dest,2),amount,16,subtract);
        prepare_write();
        r.fc=5;clocks(2);
        r.opcode=r.prefetch;
        r.prefetch=r.data;
        strobe(dest,true,value);
        clocks(2);
        return {};
    }
    Step actors();
    Step leader();
    Step followers();
    Step pace(unsigned entry,unsigned direction);
    Step wander();
    Step vehicle();
    Step scenery();
    Step walk_frame(unsigned start);
    Step center_view(unsigned stage);
    Step mask_word(bool local) {
        const W mask=literal();
        const U dest=local?address():field(0);
        const W value=load(dest,2)&mask;
        flags(value,16);
        return write_back(dest,value,false);
    }
    Step copy_object() {
        return write_field(load(field(0),2),0,true,2);
    }
    Step add_object_byte() {
        const B amount=literal();
        const U dest=field(0);
        const U value=sum(load(dest,1),amount,8);
        // Keep the carry in the output latch. The actual byte write
        // is also the interrupt sample for this displacement change.
        r.pc+=2;
        r.input=r.data=fetch();
        r.output=W(value);
        r.fc=5;
        clocks(2);
        r.opcode=r.prefetch;
        r.prefetch=r.data;
        strobe(dest,true,B(value),true,true);
        clocks(2);
        return {};
    }
    Step obstacles();
    Step field_loop();
    Step triggers();

    Step compare_at(U addr) {
        const auto against=literal();
        return compare(load(addr,2),against,16);
    }
    Step copy_local(unsigned size=2) {
        const auto value=load(address(),size);
        flags(value,size*8);
        return publish(value,size);
    }
    Step indexed_byte(unsigned a,unsigned index,B value) {
        r.output=value;
        return store_byte(indexed(a,index),value);
    }
};
} // namespace psii::timing
