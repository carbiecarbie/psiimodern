// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/processors.h"
#include "check.h"
#include <cstdio>
#include <cstdlib>
#include <iostream>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif
using namespace psii;
namespace {
struct Memory {
    std::array<std::uint8_t,65536> bytes{0x3e,0x4a,0x32,0x81,0x40,0x3a,0x81,0x40,0x18,0xf6};
    unsigned reads{},writes{};
    std::uint8_t sound_read(std::uint16_t a){++reads;return bytes[a];}
    void sound_write(std::uint16_t a,std::uint8_t b){++writes;bytes[a]=b;}
    bool operator==(const Memory&) const = default;
};
unsigned pending{}, held{}, errors{}, edges{}, data_transfers{}, cancelled{};
void run(int request,int reset,int duration) {
    Memory bus,copy;
    SoundCpu z,restored;
    bool saved=false;
    for(int phase=0;phase<156;phase++) {
        std::uint64_t lines{};
        if (phase<20 || (phase>=reset && phase<reset+9)) lines|=Z80_RES;
        if (phase>=request && phase<request+duration) lines|=Z80_BUSREQ;
        z.edge(bus,lines);
        auto& s=z.checkpoint();
        if (saved) {
            restored.edge(copy,lines);
            CHECK(restored.checkpoint().pins==s.pins);
            CHECK(restored.checkpoint().reading==s.reading && restored.checkpoint().writing==s.writing);
        }
        if(phase<20) continue;
        int ref=getchar(),hi=getchar(),lo=getchar(),value=getchar();
        CHECK(value!=EOF);
        int flags=s.reading+2*s.writing+4*bool(s.pins&Z80_BUSACK);
        bool error=ref!=flags || ((ref&3) && ((hi*256+lo)!=Z80_GET_ADDR(s.pins)
                                      || value!=Z80_GET_DATA(s.pins)));
        if ((s.pins&(Z80_RD|Z80_MREQ))==(Z80_RD|Z80_MREQ) && !s.reading && s.core.pins.addr_drive) {
            CHECK(s.core.phi && s.core.res2 && s.core.t_state==1 && !(ref&3));
            ++cancelled;
        }
        if(error && ++errors<=5) {
            std::cerr<<"Request "<<request<<", reset "<<reset<<", phase "<<phase
                     <<": control "<<ref<<"/"<<flags<<" addr "<<(hi*256+lo)
                     <<"/"<<Z80_GET_ADDR(s.pins)<<" data "<<value<<"/"<<int(Z80_GET_DATA(s.pins))
                     <<" pins "<<int(s.core.phi)<<int(s.core.res_s)<<int(s.core.res2)<<int(s.core.sres)
                     <<int(s.core.rst_idle)<<int(s.core.srst_m1)<<int(s.core.rd_hold)
                     <<" state "<<int(s.core.t_state)<<":"<<int(s.core.bus_op)<<"\n";
        }
        ++edges;
        if(flags&3) ++data_transfers;
        if ((lines&Z80_BUSREQ) && (phase==request || ((flags&4) && !(phase%4)))) {
            if(flags&4) ++held; else ++pending;
            copy=bus;
            restored.restore(s);
            saved=true;
        }
    }
    if (saved) CHECK(copy==bus);
}
}
int main() try {
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);
#endif
    for(int request=20;request<96;request++) {
        run(request,999,21);
        run(request,999,22);
        run(999,request,0);
        run(request,request+5,21);
        run(request,request-3,22);
    }
    CHECK(getchar()==EOF && pending && held && data_transfers && cancelled==45);
    std::cout<<edges<<" half-cycles, "<<pending<<" pending and "<<held<<" held transfers, "
             <<cancelled<<" cancelled reset cycles, "<<errors<<" mismatched phases\n";
    return errors!=0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
