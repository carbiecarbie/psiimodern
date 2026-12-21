// SPDX-License-Identifier: GPL-3.0-or-later
#include "host.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#define EXPECT(x) do { if(!(x)) {fprintf(stderr,"Failed at %d: %s\n",__LINE__,#x);exit(1);} } while(0)

static void control(vdp_context *v,unsigned data) {
    vdp_control_port_write(v,data,v->cycles);
}
static void reg(vdp_context *v,int number,unsigned data) {
    control(v,0x8000+(number<<8)+(data&255));
}
static void locate(vdp_context *v,unsigned type,unsigned a) {
    control(v,((type&3)<<14)|(a&0x3fff));
    control(v,((type&0x3c)<<2)|(a>>14));
}
static void start(video_host *h,int wide,int active,int tag) {
    video_init(h);
    h->open=tag;
    for(unsigned i=0;i<512;i++) h->data[i]=tag+i;
    vdp_context *v=h->v;
    reg(v,1,0x14);
    reg(v,12,wide?0x81:0);
    reg(v,15,2);
    reg(v,5,0x60);
    reg(v,1,active?0x54:0x14);
    while(v->vcounter!=5 || v->hslot!=0) {
        EXPECT(v->cycles<896040);
        vdp_run_context_full(v,v->cycles+1);
    }
}
static void slots(int wide,int active) {
    video_host host;
    start(&host,wide,active,0xa000);
    vdp_context *v=host.v;
    locate(v,3,0);
    for(int i=0;i<4;i++) vdp_data_port_write(v,2*i);
    // Start counting once the input pipeline has filled.
    do {
        int before=v->fifo_read;
        vdp_run_context_full(v,v->cycles+1);
        if(v->fifo_read!=before) vdp_data_port_write(v,2);
    } while(v->hslot!=0);
    unsigned begin=v->cycles,count=0;
    printf("H%d display %d, %s",wide?40:32,active,active?"available":"unavailable");
    int refresh[256]={0};
    do {
        int before=v->fifo_read,slot=v->hslot;
        vdp_run_context_full(v,v->cycles+1);
        if(v->fifo_read!=before) {
            if(active) printf(" %d",slot);
            vdp_data_port_write(v,count++&14);
        } else if(!active) {
            printf(" %d",slot);
            refresh[slot]=1;
        }
    } while(v->hslot!=0);
    printf(", used %u in %u master ticks\n",count,v->cycles-begin);
    EXPECT(v->cycles-begin==3420);
    EXPECT(count==(active ? (wide?18:16) : (wide?204:166)));
    // This is a rejection test for this pinned version. A whole line's
    // capacity conceals the misplaced refresh. See the separate RAS/CAS test.
    if(!active && wide) EXPECT(refresh[59] && !refresh[58]);
    if(!active && !wide) EXPECT(refresh[243] && !refresh[250]);
    vdp_free(v);
}

static void interleave(void) {
    video_host a,b,c,d;
    start(&a,1,1,0x8442);
    start(&b,1,1,0x4a44);
    video_init(&c);
    video_init(&d);
    EXPECT((vdp_control_port_read(a.v)&0xfc00)==(a.open&0xfc00));
    EXPECT((vdp_control_port_read(b.v)&0xfc00)==(b.open&0xfc00));
    for(int h=0;h<2;h++) {
        vdp_context *v=h?b.v:a.v;
        locate(v,1,0x8200);
        for(unsigned i=0;i<4;i++) vdp_data_port_write(v,0x1357+h+i);
        EXPECT(v->fifo_read==v->fifo_write);
    }
    video_copy(&c,&a);
    unsigned t=a.v->cycles;
    vdp_data_port_write(a.v,0x7812);
    EXPECT(a.v->cycles>t && b.v->cycles==t);
    vdp_data_port_write(c.v,0x7812);
    EXPECT(video_equal(&a,&c));
    for(int h=0;h<2;h++) {
        vdp_context *v=h?b.v:a.v;
        vdp_run_context_full(v,t+6840);
        locate(v,0,0x8200);
        video_copy(&c,h?&b:&a);
        uint32_t aclock=v->cycles,bclock=c.v->cycles;
        EXPECT(vdp_data_port_read(v,&aclock,7)==0x1357+h);
        EXPECT(vdp_data_port_read(c.v,&bclock,7)==0x1357+h);
        EXPECT(aclock==bclock && video_equal(&c,h?&b:&a));
        reg(v,19,64);reg(v,20,0);reg(v,21,0);reg(v,22,0);reg(v,23,0x7f);
        locate(v,0x23,0);
    }
    for(unsigned i=0;i<60;i++) {
        vdp_run_context_full(a.v,a.v->cycles+1);
        vdp_run_context_full(b.v,b.v->cycles+1);
    }
    EXPECT(a.count>0 && b.count>0 && a.count<64);
    video_copy(&c,&a);
    video_copy(&d,&b);
    for(unsigned i=0;i<1050;i++) {
        vdp_run_context_full(a.v,a.v->cycles+1);
        vdp_run_context_full(b.v,b.v->cycles+1);
    }
    vdp_run_context_full(c.v,a.v->cycles);
    vdp_run_context_full(d.v,b.v->cycles);
    EXPECT(a.starts==1 && b.starts==1 && a.count==64 && b.count==64);
    EXPECT(a.v->cram[0]!=b.v->cram[0]);
    EXPECT(video_equal(&a,&c) && video_equal(&b,&d));
    vdp_free(a.v);vdp_free(b.v);vdp_free(c.v);vdp_free(d.v);
}
int main(void) {
    for(int i=0;i<2;i++) for(int j=0;j<2;j++) slots(i,j);
    interleave();
    return 0;
}
