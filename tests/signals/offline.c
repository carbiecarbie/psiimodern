// SPDX-License-Identifier: GPL-3.0-or-later
// Separate process. No player code or GPGX/OPN2 code is linked here.
// Input is (uint64 half master tick, byte operation, byte argument) LE.
// Output is a stream of pairs. Every step is emitted, including silence.
#include "fm.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include "follow.h"
#ifdef PSII_PSG_SINK
void noise_init(void);
void noise_strobe(unsigned char);
int noise_step(void);
#else
static void noise_init(void) {}
static void noise_strobe(unsigned char v) { abort(); }
static int noise_step(void) { return 0; }
#endif

static fm_t fm;
static int held=1;
static void clock_chip(void) {
    FM_Clock2(&fm,1,0);
    fm.input.cs=fm.input.wr=0;
    FM_Clock2(&fm,0,1);
}
static void initial(void) {
    memset(&fm,0,sizeof fm);
    fm.flags=fm_flags_ym2612;
    // Controlled release at the origin of a new operator scan. Clear
    // the shift registers under IC, then complete the first empty scan.
    for(unsigned i=0;i<160;i++) {
        fm.input.ic=i<136;
        fm.input.i_fsm_reset=i==135;
        clock_chip();
    }
    if(fm.reg_cnt1[1] || fm.reg_cnt2[1] || fm.busy_latch[1]) abort();
}

static int16_t pair_buffer[131072];
static unsigned n;
static void drain(void) {
    if(fwrite(pair_buffer,sizeof(int16_t),n,stdout)!=n) exit(4);
    n=0;
}
static void pair(int a,int b) {
    pair_buffer[n++]=a;
    pair_buffer[n++]=b;
    if(n==131072) drain();
}

// Independent mixer. Integrate FM and PSG separately on an absolute
// rational grid. A sample spans 715909 units, a half tick spans 320.
static int64_t area[3];
static int level[3]={1,1,0};
static uint64_t pos,deadline=715909;
static int pcm(int64_t sum) {
    int64_t v=sum/715909;
    return v>32767 ? 32767 : v< -32768 ? -32768 : (int)v;
}
static inline void integrate(uint64_t until) {
    uint64_t end=until*320;
    if(end<deadline) {
        if(pos<end) {
            int64_t dt=(int64_t)(end-pos);
            area[0]+=dt*level[0];
            area[1]+=dt*level[1];
            area[2]+=dt*level[2];
            pos=end;
        }
        return;
    }
    while(pos<end) {
        uint64_t limit=deadline<end?deadline:end;
        int64_t dt=(int64_t)(limit-pos);
        area[0]+=dt*level[0];
        area[1]+=dt*level[1];
        area[2]+=dt*level[2];
        pos=limit;
        if(pos==deadline) {
            pair(pcm((area[0]-715909)*320+area[2]),pcm((area[1]-715909)*320+area[2]));
            area[0]=area[1]=area[2]=0;
            deadline+=715909;
        }
    }
}

int main(int argc,char **argv) {
#ifdef _WIN32
    _setmode(_fileno(stdout),_O_BINARY);
#endif
    const char *follow=NULL;
    if(argc==4 && strcmp(argv[2],"--follow")==0) follow=argv[3];
    else if(argc!=2) return 2;
    FILE *in=fopen(argv[1],"rb");
    if(!in) return 2;
    static char in_buf[65536];
    setvbuf(in,in_buf,_IOFBF,sizeof in_buf);
    initial();
    noise_init();
    uint64_t ft=84,pt=480,previous=0,t;
    uint8_t rec[10];
    uint64_t consumed=0;
    while(read_record(in,rec,sizeof rec,follow)) {
        consumed+=sizeof rec;
        memcpy(&t,rec,sizeof t);
        int cmd=rec[8],value=rec[9];
        if(t<previous || t>UINT64_MAX/640) return 3;
        previous=t;
        while(ft<=t || pt<=t) {
            if(ft<=pt) {
                integrate(ft);
                if(!held) clock_chip();
                level[0]=held?1:fm.out_l;
                level[1]=held?1:fm.out_r;
                pair(level[0],level[1]+1024*fm.busy_latch[1]);
                ft+=84;
            } else {
                integrate(pt);
                level[2]=noise_step();
                pair(level[2],-3);
                pt+=480;
            }
        }
        integrate(t);
        switch(cmd) {
        case 0: case 1: case 2: case 3:
            if(held || fm.input.wr) return 3;
            fm.input.address=cmd;
            fm.input.data=value;
            fm.input.cs=fm.input.wr=1;
            break;
        case 4: noise_strobe(value); break;
        case 5:
            if(held || value || fm.input.wr) return 3;
            fm.input.address=value;
            fm.input.cs=fm.input.rd=1;
            pair(FM_ReadStatus(&fm),-5);
            fm.input.cs=fm.input.rd=0;
            break;
        case 6:
            drain();
            if(!exact_end(in,follow,consumed)) {
                fprintf(stderr,"Invalid command length after %llu bytes\n",(unsigned long long)consumed);
                return 3;
            }
            return fclose(in) || fflush(stdout);
        case 7: initial(); held=1; break;
        case 8: held=0; break;
        default: return 3;
        }
    }
    fprintf(stderr,"Missing command end after %llu bytes\n",(unsigned long long)consumed);
    return 3;
}
