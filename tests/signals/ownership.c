// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone NMOS CPU plus the external FC1004 arbiter. Only pins cross
// the boundary between them. Exercise the real control register decoder.
#include "arbiter.h"
#include "z80.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif

static arbiter_t board;
static uint64_t time;
static int bus,address;
// drive() advances one half master tick, not one edge of the main clock.
enum { half_vclk=7, vclk=2*half_vclk };

static void drive(int a,int wr,int upper,int data,int ack) {
    arb_input_t *p=&board.input;
    p->ext_vaddress_in=a>>1;
    p->ext_as_in=p->ext_lds_in=a==0;
    p->ext_uds_in=!upper;
    p->ext_rw_in=!wr;
    p->ext_data_in=data;
    p->ext_sres=time>=280;
    p->ext_vclk=(time/half_vclk)&1;
    p->ext_zbak=!ack;
    ARB_UpdateDelays(&board,time++);
    ARB_Clock2(&board);
    bus=data;
    ARB_UpdateOutputBus(&board);
}

static void run(int delay,int cold) {
    z80_t z={0};
    unsigned char ram[8192]={0x3e,0x61,0x32,0x80,0x01,0x3a,0x80,0x01,0x18,0xf6};
    int clk=0;
    // One master cycle is two units here. An inactive strobe must not
    // change the latched control. Use real /BUSACK for bit 8 and /VZ.
    for(int t=0;t<4200;t++) {
        if(!(t%15)) {
            z.input.i_reset=!board.ext_zres;
            z.input.i_busrq=!board.ext_zbr;
            Z80_Clock2(&z,clk);
            clk=!clk;
            Z80_Clock2(&z,clk);
            int a=z.o_addr&8191;
            int rd=z.o_mreq==1 && z.o_rd==1,wr=z.o_mreq==1 && z.o_wr==1;
            z.input.ext_data_i=rd?ram[a]:255;
            if(wr) ram[a]=z.ext_data_o;
            Z80_Clock2(&z,clk);
        }
        int k=t/half_vclk;
        const int request=cold?48:80+delay*2;
        const int start=cold?80+delay*2:48;
        int a=0,wr=0,high=0,upper=1;
        if(k>=start && k<start+5) {a=0xa11200; wr=high=1;}
        if(k>=request && k<request+5) {a=0xa11100; wr=high=1;}
        if(k>=24 && k<29) {a=0xa11200; wr=high=1; upper=0;}
        int d=k-(80+delay*2);
        if((d>=8 && d<13) || (d>=32 && d<37) || (d>=80 && d<85))
            a=0xa11100;
        if((d>=16 && d<21) || (d>=48 && d<53)) a=0xa00182;
        if(d>=64 && d<69) {a=0xa11100;wr=1;}
        if(k>=560 && k<565) {a=0xa11200;wr=1;}
        drive(a,wr,upper,high<<8,z.o_busak);
        if(t%half_vclk==0 || t%15==0) {
            int poll=a==0xa11100 && !wr;
            int access=a==0xa00182;
            putchar(!board.ext_zres | ((!board.ext_zbr)<<1) | (z.o_busak<<2)
                | (poll<<3) | ((poll && (bus&256))<<4) | (access<<5)
                | ((access && !board.ext_vz)<<6));
        }
    }
    if(!board.ext_zbr || board.ext_zres) abort();
}
static int reset_pulse(const char *origin) {
    // Hold across two samples regardless of the phase left by the bus
    // sweep. Observe another complete period after releasing the button.
    enum { period=65536*vclk, press=1000*vclk, release=press+2*period };
    int state=1,count=0,start=0,end=0;
    for(int t=0;t<release+period;t++) {
        int enable=t<5*half_vclk;
        board.input.ext_wres=!(t>=press && t<release);
        drive(enable?0xa11200:0,enable,enable,256,0);
        if(t==press-1 && (!board.ext_zres || !board.ext_vres)) {
            fprintf(stderr,"CPUs not running before the reset stimulus\n");
            return 0;
        }
        if(state!=board.ext_vres) {
            if(!board.ext_vres) {start=t;count++;}
            else end=t;
            state=board.ext_vres;
        }
        if(count && board.ext_zres) {
            fprintf(stderr,"ZRES released without a software write at half tick %d\n",t);
            return 0;
        }
    }
    fprintf(stderr,"%s: VRES pulses %d, start %d, end %d half ticks, width %d VCLKs\n",
            origin,count,start,end,(end-start)/vclk);
    return count==1 && start>=press && start<press+period && end-start==128*vclk;
}
static void power_on(void) {
    board=(arbiter_t){0};
    time=0;
    bus=address=0;
    ARB_Init(&board);
    board.ext_data_out=&bus;
    board.ext_vaddress_out=&address;
    arb_input_t* p=&board.input;
    p->ext_m3=p->ext_bg=p->ext_bgack_in=p->ext_wait_in=p->ext_m1=p->ext_iorq=1;
    p->ext_zrd_in=p->ext_zwr_in=p->ext_mreq_in=p->ext_wres=p->ext_fc1=p->ext_dtack_in=1;
    for(int t=0;t<196672*half_vclk;t++) drive(0,0,0,0,0);
    if(!board.ext_vres) abort();
}
int main(void) {
#ifdef _WIN32
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    power_on();
    int initial=reset_pulse("After power-on");
    ARB_Destroy(&board);

    power_on();
    for(int cold=0;cold<=1;cold++)
        for(int delay=0;delay<120;delay++) run(delay,cold);
    int swept=reset_pulse("After ownership sweep");
    ARB_Destroy(&board);
    return !initial || !swept || ferror(stdout)!=0;
}
