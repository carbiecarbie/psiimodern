// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/operations.h"

namespace psii {
Step music_step(Routine,Working&,MainBus&);

namespace timing {
// The sequencer keeps a track in A3 and its stream in A4. Helpers model
// the order in which a command exposes its work to the rest of the console.
// They do not fetch or interpret an instruction to decide what to do.
struct Music : Operations {
    Step upload();
    Step request();
    Step update();
    Step tracks();
    Step note();
    Step modulation();
    Step pitch();
    Step selection();
    Step instruments();
    Step output();
    Step sequence();
    Step command();
    Step channel_control();
    Step stream_control();

    Step push_selection(unsigned size) {
        const auto value=r.d[0];
        flags(value,size*8);
        prepare_write();
        r.output=W(value);
        if(size==2) r.ssp-=2;
        r.fc=5;clocks(2);
        if(size==4) {
            strobe(r.ssp-2,true,W(value));
            clocks(2);
            r.ssp-=4;
            clocks(2);
        }
        r.opcode=r.prefetch;
        r.prefetch=r.data;
        strobe(r.ssp,true,size==4?W(value>>16):W(value));
        clocks(2);
        return {};
    }
    Step pop_selection(unsigned size) {
        U value=load(r.ssp,size);
        r.ssp+=size;
        return move(0,value,size*8);
    }
    Step select(U index,unsigned base,unsigned count,bool save) {
        if(index%4 || index>=count*4) throw std::logic_error("Invalid sound selector");
        U resume=r.pc+4;
        clocks(2);
        r.pc+=2;
        clocks(4);
        r.pc=base+index-2;
        r.prefetch=fetch();
        if(save) {
            r.ssp-=4;
            store(r.ssp,resume,4);
        }
        next();
        return save ? Step{Exit::Call,resume} : Step{};
    }
    Step back() {
        clocks(2);
        --r.a[4];
        return move(5,load(r.a[4],1),8);
    }
    Step track_flag(Bit action=Bit::Test) {
        const B n=literal();
        return flag(field(),n,action);
    }
};
} // namespace timing
} // namespace psii
