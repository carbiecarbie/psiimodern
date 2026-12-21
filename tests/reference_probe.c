/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Synthetic memory only. Call the frozen shared observer with independently
 * placed bytes and compare its emitted records, including little-endian
 * containers, bus filtering and pitch. Never use the probe as the oracle. */
#include <stdio.h>
#include <stdlib.h>
#include "../tools/probes/trace.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Probe fixture line %d\n",__LINE__); exit(1); } } while (0)
static Record rows[64];
static unsigned used;
static unsigned char ram[65536], blank[65536], image[32];
static uint32_t cpu[64];

static void emit(Record row) {
    CHECK(used < 64);
    rows[used++] = row;
}

static void expect(unsigned index, uint64_t t, unsigned kind, unsigned p,
                   unsigned a, unsigned b, unsigned c, unsigned d) {
    CHECK(index<used);
    Record row=rows[index];
    CHECK(row.tick==t && row.kind==kind && row.pc==p);
    CHECK(row.a==a && row.b==b && row.c==c && row.d==d);
}

int main(void) {
    base_tick=UINT64_C(0x100000000);
    const uint64_t time=base_tick+4;
    const uint8_t raw[32]={4,0,0,0,1,0,0,0,'H',0,0,0,0x90,0x5a,0,0,
                            0x78,0x56,0x34,0x12,0x5a,0x25,0,0,0x24,0,0,0,4,3,2,1};
    CHECK(sizeof(Record)==32);
    full=1;
    ram[0xfffd]=0x25; ram[0xfffc]=0x5a;
    ram[0xffff]=0x12; ram[0xfffe]=0x34;
    ram[1]=0x56; ram[0]=0x78;
    ram[0xf62b]=0x24;
    ram[0xf637]=1; ram[0xf636]=2; ram[0xf639]=3; ram[0xf638]=4;
    ram[0xf601]=0x14; ram[0xf63b]=5; ram[0xf63a]=6;
    instruction(time,0xff005a90,0xfffffc,0x2601,0,0,0,ram);
    CHECK(used==2 && !memcmp(rows,raw,sizeof raw));
    expect(1,time,'K',0x5a90,0xfffffc,0x2601,0x14,0x506);
    instruction(time+1,0x38fc,0xfffe,1,2,3,4,ram);
    expect(2,time+1,'I',0x38fc,2,3,4,0x12345678);
    access68(time+2,0xe0f5fc,1,1,1,0);
    access68(time+2,0xe0f5fd,0xabcd,1,1,7);
    access68(time+2,0xf2f63b,0x345678,2,1,8);
    access68(time+2,0xe0f63c,1,1,1,0);
    access68(time+2,0xfff636,1,1,0,0);
    access68(time+2,0xa00000+6829,1,1,0,0);
    access68(time+2,0xa00000+6829,0x4567,2,0,9);
    access68(time+2,0x200001,0xfa,1,0,11);
    access68(time+2,0x100,0,2,0,0);
    access68(time+2,0xfe,2,2,0,0);
    access_z(time+3,7,6829,1,0);
    access_z(time+3,8,6830,0x987,1);
    CHECK(used==9);
    expect(3,time+2,'W',0x38fc,0xfff5fd,1,0xcd,7);
    expect(4,time+2,'W',0x38fc,0xfff63b,2,0x5678,8);
    expect(5,time+2,'R',0x38fc,0xa00000+6829,2,0x4567,9);
    expect(6,time+2,'R',0x38fc,0x200001,1,0xfa,11);
    expect(7,time+2,'R',0x38fc,0xfe,2,2,0);
    expect(8,time+3,'Z',8,6830,1,0x87,0);

    for(unsigned i=0;i<sizeof image;++i) image[i]=(uint8_t)i;
    CHECK(mix(0,image,13)==UINT64_C(0x6759dce933fbb839));
    ram[0xc641]=9; ram[0xc640]=10;
    ram[0xe40b]=11; ram[0xe40a]=12; ram[0xe40f]=13; ram[0xe40e]=14;
    ram[0xcd01]=15; ram[0xcd00]=16; ram[0xcd03]=17; ram[0xcd02]=18;
    ram[0xf603]=19; ram[0xf602]=20; ram[0xc711]=21; ram[0xde05]=22;
    used=0;
    buttons=0x81; frame_id=5; cpu[16]=0x400;
    state_at(time,0,cpu,ram,blank,blank,blank,blank,blank,blank,image,16,2,2);
    CHECK(used==31);
    expect(0,time,'L',5,0x14,0x90a,0xb0c,0xd0e);
    expect(1,time,'M',5,0,0,0x0f101112,0);
    expect(2,time,'N',5,0x1314,0,0,0);
    expect(3,time,'X',5,0,0,0,21);
    expect(4,time,'Y',5,0,0x1600,0,0);
    expect(5,time,'F',5,2,2,0x81,0x400);
    expect(10,time,'C',16,0x400,0,0,0);
    expect(30,time,'#',8,0x93420915,0x95b20865,5,0);
    used=0;
    full=0;
    instruction(1,0x5a90,0,0,0,0,0,ram);
    access_z(2,1,6830,0,0);
    access68(3,0x200001,0,1,0,0);
    CHECK(!used);
    state_at(time,0,cpu,ram,blank,blank,blank,blank,blank,blank,image,16,2,2);
    CHECK(used==10);
    expect(0,time,'F',5,2,2,0x81,0x400);
    expect(9,time,'#',8,0x93420915,0x95b20865,5,0);
    return 0;
}
