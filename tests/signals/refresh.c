// SPDX-License-Identifier: GPL-3.0-or-later
// Independent experiment. Link this executable only to the two external
// chip models. Sample /DTACK, without peeking at refresh counters.
#include "arbiter.h"
#include "vdp.h"
#include <stdio.h>
void VDP_ClockAsync(vdp_t*,int,int);

static void memory_clock(vdp_t *v,int half,int active) {
    v->input.i_cpu_clk1=half&1;
    v->input.i_as=v->input.i_uds=v->input.i_lds=!active;
    for(int settle=0;settle<5;settle++) VDP_ClockAsync(v,0,0);
}
static int work_delay(vdp_t v,int start) {
    for(int k=0;k<16;k++) {
        memory_clock(&v,start+k,1);
        if (!v.o_dtack) return k/2;
    }
    return -1;
}

static int work(void) {
    vdp_t v={0};
    v.input.i_sel0=1;
    v.input.i_intak=v.input.i_bg=v.input.i_bgack=v.input.i_rw=1;
    v.io_address=0x700000;
    // Exercise a free-running interval and a demand refresh at each
    // possible phase. Reset the control copy at every branch.
    for (int slot=0;slot<270;slot++) {
        int age=(slot+21)%133;
        int wait=age<15 ? 3 : age<20 ? 20-age : 0;
        if (work_delay(v,slot*2)!=wait) return 1;
        if(slot>=112 && slot<=126) {
            vdp_t requested=v;
            for (int n=0;n<=232;n++) {
                if(n==230 && work_delay(requested,slot*2+n)!=0) return 2;
                if(n==232 && work_delay(requested,slot*2+n)!=3) return 3;
                memory_clock(&requested,slot*2+n,n<11);
            }
        }
        memory_clock(&v,2*slot,0);
        memory_clock(&v,2*slot+1,0);
    }
    return 0;
}

static int cart(int at,int prev,int address) {
    arbiter_t a={0};
    ARB_Init(&a);
    arb_input_t* p=&a.input;
    p->ext_m3=p->ext_bg=p->ext_bgack_in=p->ext_zbak=p->ext_wait_in=p->ext_m1=p->ext_iorq=1;
    p->ext_zrd_in=p->ext_zwr_in=p->ext_rw_in=p->ext_mreq_in=p->ext_wres=p->ext_fc1=p->ext_dtack_in=1;
    // Two synchronized reset edges. First eligible VCLK is index 21.
    int result=-1;
    for (int n=0;n<2*(at+21)+12;n++) {
        int t=n-42;
        int earlier=prev>=0 && t>=2*prev && t<2*prev+5;
        p->ext_vaddress_in=earlier ? address/2 : 0;
        p->ext_as_in=p->ext_uds_in=p->ext_lds_in=!(earlier || t>=2*at);
        p->ext_sres=n>=40;
        p->ext_vclk=n&1;
        for (int k=0;k<7;k++) {
            ARB_UpdateDelays(&a,n*7+k);
            ARB_Clock2(&a);
        }
        if (t>=2*at && !a.ext_dtack_out) {result=t/2-at;break;}
    }
    ARB_Destroy(&a);
    return result;
}

int main(void) {
    int error=work();
    if (error) {fprintf(stderr,"Work RAM wait mismatch %d\n",error);return 1;}
    for (int n=120;n<281;n++) {
        int phase=n%128;
        int expect=n<128 ? 0 : phase<17 ? 2 : phase==17 ? 1 : 0;
        if (cart(n,-1,0)!=expect) {fprintf(stderr,"Cart phase %d\n",n);return 1;}
    }
    if (cart(135,130,0xc00000)!=0 || cart(135,130,0xe00000)!=0 || cart(135,126,0)!=2) return 1;
    puts("Independent /DTACK windows passed for YM7101 and the integrated arbiter");
}
