// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone external model. Never linked with RZ80 or the console.
#include "z80.h"
#include <stdint.h>
#include <stdio.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif

static void run(int request, int reset, int duration) {
    z80_t z={0};
    uint8_t mem[65536]={0x3e,0x4a,0x32,0x81,0x40,0x3a,0x81,0x40,0x18,0xf6};
    for(int phase=0;phase<156;phase++) {
        int clk=!(phase&1);
        z.input.i_reset=phase<20 || (phase>=reset && phase<reset+9);
        z.input.i_busrq=phase>=request && phase<request+duration;
        // Settle pin changes before clocking and read data after clocking.
        Z80_Clock2(&z,!clk);
        Z80_Clock2(&z,clk);
        int read=z.o_mreq==1 && z.o_rd==1, write=z.o_mreq==1 && z.o_wr==1;
        int address=z.o_addr&65535;
        z.input.ext_data_i=read?mem[address]:255;
        if(write) mem[address]=z.ext_data_o;
        Z80_Clock2(&z,clk);
        if(phase<20) continue;
        putchar(read+2*write+4*z.o_busak);
        putchar(address>>8);
        putchar(address&255);
        putchar(write?z.ext_data_o:z.input.ext_data_i);
    }
}
int main(void) {
#ifdef _WIN32
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    for (int request=20;request<96;request++) {
        run(request,999,21);
        run(request,999,22);
        run(999,request,0);
        run(request,request+5,21);
        run(request,request-3,22);
    }
    return ferror(stdout)!=0;
}
