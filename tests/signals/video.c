// SPDX-License-Identifier: GPL-3.0-or-later
// Isolated external pin experiment. The upstream VRAM implementation
// expects a global FC1004, confined to this single-process fixture.
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "fc1004.h"
#include "vram.c"
extern int rgb_val_m5[15];

fc1004_t ym;
int save_blob(void *p,size_t n,FILE *f) {abort();}
int load_blob(void *p,size_t n,FILE *f) {abort();}
#define chip (ym.vdp)
static unsigned phase,start,wide,length;
static int capture,previous_we,previous_ras,previous_read,previous_grant;
static int bg=1,bgack=1;
static unsigned source_word;
static int observe_pixels,observe_refresh;
static unsigned initial;

static void event(char code,unsigned a,unsigned b) {
    printf("%c %u %u %u\n",code,phase-start,a,b);
}

static void clock_edge(int port,int write,unsigned data) {
    const unsigned divisor=wide?4:5;
    chip.input.i_cpu_clk1=(phase*divisor/7)&1;
    chip.input.i_reset=phase>=100;
    chip.input.i_as=chip.input.i_uds=chip.input.i_lds=port<0;
    chip.input.i_rw=!write;
    chip.input.i_bg=bg;
    chip.input.i_bgack=bgack;
    if(port>=0) chip.io_address=0x600000|port;
    if(write) chip.io_data=data;
    else if(!bgack) chip.io_data=source_word;

    // Nonoverlapping clocks. Settle both halves of each pulse, including
    // feedback from the external serial and random-access VRAM buses.
    for(unsigned k=0;k<divisor;k++) {
        chip.input.i_csync=chip.o_csync!=0;
        if(!chip.o_vram_rd_z) chip.input.i_vram_rd=chip.o_vram_rd;
        VDP_ClockDCLK2(&chip,k<2 && !(phase&1),k<2 && (phase&1));
        VDP_UpdateBusOutput(&chip);
        update_vram();
    }
    int we=!chip.o_vram_we0 && !chip.o_vram_ras && !chip.o_vram_cas;
    int bus=!chip.o_bgack;
    int read=bus && !chip.o_ras0 && !chip.o_cas0;
    if(capture) {
        if(observe_refresh && previous_ras && !chip.o_vram_ras && !chip.o_vram_cas)
            event('R',chip.l106[1]/2,0);
        if(we && !previous_we) {
            // Undo the external VRAM bank's page and row wiring.
            unsigned physical=bank0.vram_addr;
            unsigned addr=(physical&3)|((physical>>6)&0x3fc)|((physical&0xfc)<<8);
            event('W',addr^1,chip.o_vram_ad&255);
        }
        if(bus!=previous_grant) event(bus?'G':'E',0,0);
        if(read && !previous_read) {
            unsigned word=chip.io_address&0x7fffff;
            source_word=0x202+(word&63)*2;
            event('D',word*2,source_word);
        }
        if(observe_pixels && phase-start>=103 && phase-start<103+(wide?320:256)*4
            && ((phase-start-103)&3)==0) {
            unsigned rgb=0;
            for(unsigned c=0;c<3;c++) {
                int level=chip.rgb_out[c],value=-1;
                for(int j=0;j<=7;j++) if(level==rgb_val_m5[j*2]) value=j;
                if(value<0) abort();
                rgb|=value<<(1+c*4);
            }
            event('X',(phase-start-103)/4,rgb);
        }
    }
    previous_we=we;
    previous_ras=chip.o_vram_ras;
    previous_grant=bus;
    previous_read=read;
    phase++;
}
static void idle(unsigned n) {
    while(n--) clock_edge(-1,0,0);
}
static void select_port(int address,unsigned data) {
    chip.io_address=0x600000|address;
    chip.io_data=data;
    VDP_ClockDCLK(&chip,0,0);
}
static void port(int address,int write,unsigned data) {
    select_port(address,data);
    unsigned entered=phase,seen=0;
    for(int k=0;k<4096;k++) {
        clock_edge(address,write,data);
        if(!chip.o_dtack && ++seen==9) break;
    }
    if(seen!=9) abort();
    if(capture) {
        printf("A %u %u %u\n",entered-start,phase-entered-9,write?data:(unsigned)chip.io_data&65535);
    }
    idle(12);
}
static void control(unsigned data) {port(2,1,data);}
static void data(unsigned word) {port(0,1,word);}

static void init(unsigned h40,unsigned active) {
    memset(&ym,0,sizeof ym);
    memset(&bank0,0,sizeof bank0);
    memset(&bank1,0,sizeof bank1);
    memset(vram_flat,0,sizeof vram_flat);
    capture=observe_pixels=observe_refresh=0;
    bg=bgack=1;
    phase=source_word=0;
    wide=h40;
    length=wide?1680:1368;
    chip.input.i_sel0=chip.input.i_rw=chip.input.i_mreq=1;
    chip.input.i_m1=chip.input.i_iorq=chip.input.i_intak=chip.input.i_dtack=1;
    chip.input.i_as=chip.input.i_uds=chip.input.i_lds=chip.input.i_rd=chip.input.i_wr=1;
    idle(320);
    // Begin in vertical blank and let the counters run through the top.
    chip.l105[0]=chip.l105[1]=480;
    control(0x8004);
    control(0x8114);
    control(wide?0x8c81:0x8c00);
    control(0x8f02);
    control(0x8230);
    control(0x8407);
    control(0x855c);
    control(0x8d3c);
    if(active) control(0x8154);
    if(!chip.reg_m5 || chip.reg_disp!=active || chip.reg_rs1!=wide) abort();
}
static void begin(unsigned id,unsigned active) {
    while(chip.l105[1]!=4 || chip.l106[1]!=0) {
        if(phase>100000) abort();
        idle(1);
    }
    start=phase;
    initial=(phase*(wide?4:5))%14;
    capture=1;
    printf("C %u %u %u\n",id,wide,active);
}

static void queue(unsigned h40,unsigned active) {
    init(h40,active);
    control(0x4000);control(0);
    begin(0,active);
    for(unsigned i=0;i<6;i++) data(0x1122+i);
    idle(200);
    control(0);control(0);
    port(0,0,0);port(0,0,0);
    idle(2*length);
}
static void fill(unsigned h40,unsigned active,unsigned offset) {
    init(h40,active);
    control(0x9328);control(0x9400);control(0x9500);control(0x9600);control(0x9780);
    control(0x7000);control(0x80);
    begin(offset?11:1,active);
    idle(offset);
    data(0x1122);
    // Keep /AS asserted to observe the pin transitions without writing
    // another command. These are pin levels, not independent CPU polls.
    select_port(2,0);
    int last=-1;
    for(unsigned i=0;i<4*length;i++) {
        clock_edge(2,0,0);
        int bits=chip.io_data&0x302;
        if(bits!=last) printf("B %u %d 0\n",phase-1-start,bits);
        last=bits;
    }
    if(chip.reg_lg[1]!=65535 || chip.reg_sa_low[1]!=40) abort();
}
static void line_edges(unsigned h40) {
    init(h40,1);
    control(0x8174);
    while(chip.l105[1]!=223 || chip.l106[1]!=0) {
        if(phase>500000) abort();
        idle(1);
    }
    start=phase;
    printf("C 10 %u 1\n",h40);
    select_port(2,0);
    int last=-1;
    for(unsigned t=0;t<2*length;t++) {
        clock_edge(2,0,0);
        int flags=(chip.io_data&0x8c)|(!chip.o_ipl1<<8)|(!chip.o_ipl2<<9);
        if(flags!=last) printf("V %u %d 0\n",t,flags);
        last=flags;
    }
}
static void dma(unsigned h40,unsigned active,int sprite) {
    init(h40,active);
    control(0x9320);control(0x9400);control(0x9500);control(0x96fc);control(0x977f);
    control(sprite?0x7800:0xc000);
    begin(sprite?3:2,active);
    event('I',initial,0);
    int cmd=sprite?0x82:0x80;
    select_port(2,cmd);
    for(unsigned t=0;t<6*length;t++) {
        if(t>=24) bg=chip.o_br!=0;
        bgack=chip.o_bgack!=0;
        clock_edge(t<9?2:-1,t<9,cmd);
    }
    if(chip.reg_lg[1]!=65535 || chip.reg_sa_low[1]!=0xfc20 || !chip.o_bgack) abort();
    if(!sprite) for(unsigned i=0;i<32;i++) {
        unsigned p=chip.color_ram[i];
        event('P',2*i,((p&7)<<1)|((p&56)<<2)|((p&448)<<3));
    }
}
static void refresh(unsigned h40,unsigned active) {
    init(h40,active);
    begin(4,active);
    observe_refresh=1;
    idle(length);
}
static void picture(unsigned h40,unsigned id) {
    init(h40,1);
    control(0xc000);control(0);
    data(0x000e);data(0x0e00);
    data(0x00e0);data(0x0eee);
    if(id==6 || id==9) {
        control(0x4000);control(0);
        for(int i=0;i<16;i++) data(0x1111);
    }
    if(id==7 || id==8) {
        control(0x4020);control(0);
        for(int k=0;k<16;k++) data(k<8?0x1122:0x2233);
    }
    if(id==7) {
        control(0x4000);control(3);
        for(int k=0;k<64;k++) data(1);
        control(0x7000);control(3);data(3);data(0);
        control(0x4000);control(0x10);data(2);data(0);
    }
    if(id==8) {
        control(0x7800);control(2);
        int count=wide?21:17;
        for(int n=0;n<count;n++) {
            data(128);data(n+1<count?n+1:0);data(1);data(136+n*10);
        }
    }
    begin(id,1);
    observe_pixels=1;
    if(id==5 || id==9) {
        idle(350);
        control(id==5?0x8701:0x8114);
        idle(320);
        control(id==5?0x8700:0x8154);
    }
    idle(length-(phase-start));
    if(id==8) {
        observe_pixels=0;
        port(2,0,0);
    }
}
int main(void) {
    for(unsigned h=0;h<2;h++) {
        for(unsigned on=0;on<2;on++) {
            refresh(h,on);
            queue(h,on);
            fill(h,on,0);
            // The first blanked H40 fill puts data in slot 62, phase 2.
            // The CPU samples status another 28 serial phases later.
            if(h && !on) fill(h,on,62*8+2-9);
            dma(h,on,0);
            dma(h,on,1);
        }
        for(unsigned id=5;id<=9;id++) picture(h,id);
        line_edges(h);
    }
    return ferror(stdout)!=0;
}
