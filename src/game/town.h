// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/exploration.h"
#include "game/town_paths.h"

namespace psii::timing {
// Room updates and field interactions share party records, text and
// event state. Each step stops at a real interruptible boundary.
struct Town : Exploration {
    Step update(Routine owner);
    Step room();
    Step desk();
    Step party_changes();
    Step saving();
    Step treatment();
    Step equipment_shop();
    Step supply_shop();
    Step storage();
    Step travel();
    Step departures();
    Step transactions();
    Step interaction();
    Step story();
    Step contents();

    Step request() {return publish(literal(),2);}
    Step notice() {return publish(immediate(),4);}
    Step pending() {return test(load(address(),2));}
    Step record_byte() {return publish(B(literal()),1);}
    Step word_to(unsigned index) {return move(index,load(address(),2));}
    Step byte_to(unsigned index) {return move(index,load(address(),1),8);}
    Step check_next_member(unsigned a) {
        W key=literal();
        return compare(take(a,2),key,16);
    }
    Step move_back(unsigned a) {
        // Compact the roster, or copy the maximum into the field
        // directly before it. The fetch precedes the write.
        W value=load(r.a[a],2);
        flags(value,16);
        prepare_write();
        r.output=value;
        r.a[a]-=2;
        r.fc=5;clocks(2);
        r.opcode=r.prefetch;
        r.prefetch=r.data;
        strobe(r.a[a],true,value);
        clocks(2);
        return {};
    }
    B lookup(unsigned reg) {
        // PC-relative tables use a program-space byte cycle.
        U base=r.pc+2+std::int16_t(r.d[reg]);
        clocks(2);
        base+=std::int8_t(operand());
        r.fc=6;clocks(2);
        B value=strobe(base,false,0,true);
        clocks(2);
        return value;
    }
    Step copy_byte(U value) {
        flags(value,8);
        return publish(value,1);
    }
};
} // namespace psii::timing
