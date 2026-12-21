// SPDX-License-Identifier: GPL-3.0-or-later
// Independent NMOS pin experiment, linked ONLY with the external 68k model.
// Feed synthetic memory and inspect the external pins, never internal registers.
#include "68k.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define CHECK(x) do {if (!(x)) {fprintf(stderr,"Pin check failed at %d: %s\n",__LINE__,#x);exit(1);}}while (0)
static uint16_t ram[32768];
static int reads[32], read_count, extra, status_tick;
static void drive(const uint16_t *program, size_t size, int irq) {
    m68k_t cpu={0};
    for(unsigned k=0;k<32768;k++) ram[k]=0x4e71;
    // Separate reset, address-fault and autovector entries.
    ram[0]=ram[2]=ram[6]=ram[60]=0;
    ram[1]=0x3000; ram[3]=0x200; ram[7]=0x400; ram[61]=0x600;
    memcpy(&ram[0x100],program,size);
    // The fault handler observes A0 by storing it to scratch memory.
    ram[0x200]=0x21c8; ram[0x201]=0x0700; ram[0x202]=0x60fe;
    read_count=0;
    status_tick=-1;
    int active=0;
    for (int half=0;half<425;half++) {
        int fc=cpu.o_fc0 | cpu.o_fc1<<1 | cpu.o_fc2<<2;
        int addr=cpu.o_address&32767;
        int selected=cpu.o_as==0 && !cpu.o_address_z;
        int strobe=selected && (!cpu.o_uds || !cpu.o_lds);
        uint16_t data=cpu.o_rw ? ram[addr] : cpu.o_data;
        if (strobe && !active && half>=40) {
            CHECK(!cpu.o_uds && !cpu.o_lds);
            if (!cpu.o_rw) {
                ram[addr]=data;
                if (addr==0x17fd) status_tick=half;
            }
            if (cpu.o_rw && addr>=0x400 && addr<0x420) {
                CHECK(read_count<32);
                reads[read_count++]=2*addr;
            }
        }
        active=strobe;
        cpu.input.i_reset=cpu.input.i_halt=half>=40;
        cpu.input.i_br=cpu.input.i_bgack=cpu.input.i_berr=cpu.input.i_ipl0=1;
        cpu.input.i_ipl1=cpu.input.i_ipl2=half<irq;
        cpu.input.i_data=data;
        cpu.input.i_dtack=!selected || fc==7 || (half>=146 && half<147+extra*2);
        cpu.input.i_vpa=!(fc==7 && selected);
        M68K_Clock2(&cpu,!(half&1),half&1);
    }
}

#define DRIVE(at,...) do { const uint16_t words[]={__VA_ARGS__}; drive(words,sizeof words,at); } while(0)
int main(void) {
    DRIVE(999,0x207c,0,0x801,0x3018);
    CHECK(ram[0x381]==0x801 && ram[0x17ff]==0x208);
    DRIVE(999,0x207c,0,0x801,0x227c,0,0x800,0xb348);
    CHECK(ram[0x381]==0x801 && ram[0x17ff]==0x210);
    DRIVE(999,0x7004,0x51c8,1);
    CHECK(ram[0x17ff]==0x204);
    DRIVE(999,0x207c,0,0x800,0x4ea8,1);
    CHECK(ram[0x17ff]==0x208);
    DRIVE(999,0x7000,0x207c,0,0x801,0x4eb0,0);
    CHECK(ram[0x17ff]==0x20a);
    for(int size=0; size<2; ++size) {
        DRIVE(999,0x7000,0x207c,0,0x801,0x4cb0+size*64,1,0);
        CHECK(ram[0x17ff]==0x20c);
    }
    DRIVE(220,0x4e72,0x2000);
    CHECK(ram[0x17ff]==0x204);
    for (int mode=0;mode<2;mode++) {
        DRIVE(999,0x207c,0,0x800,0x4cd0+mode*8,3);
        CHECK(read_count==5);
        for(int i=0;i<5;i++) CHECK(reads[i]==0x800+2*i);
    }
    // Reset releases on half-cycle 40. Vary IPL around the final bus
    // cycle of the mask change and following NOPs. The stacked PC is
    // observed via the low-word write to the supervisor stack.
    // S0 of the first instruction starts at half-clock 119. The write
    // strobe is visible one half-clock after the adapter's midpoint.
    for (extra=0;extra<10;extra++) {
      for (int edge=119;edge<=170;edge++) {
        DRIVE(edge,0x46fc,0x2500,0x4e71);
        int delay=edge-140-2*extra;
        int pc=edge<140 ? 0x204 : 0x206+2*(delay>0 ? delay/8 : 0);
        CHECK(ram[0x17ff]==pc);
        int offset=extra+2*(pc-0x204);
        CHECK(status_tick==204+20*((offset+9)/10));
      }
    }
    puts("Independent NMOS bus sequences and interrupt sampling passed");
    return 0;
}
