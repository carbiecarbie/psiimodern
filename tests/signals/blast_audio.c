// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone, unmodified BlastEm 1.0.0 chip sources with a stereo sample sink.
#include <stdio.h>
#include <stdlib.h>
#include "ym2612.h"
#include "psg.h"
#include "event_log.h"
#include "render_audio.h"
#include "wave.h"
static int l,r;
static unsigned count;

audio_source *render_audio_source(const char *n,uint64_t hz,uint64_t d,uint8_t channels) {
    if(channels!=2) abort();
    return NULL;
}
void render_put_stereo_sample(audio_source *s,int16_t a,int16_t b) {l=a;r=b;count++;}
void render_free_source(audio_source *s) {}
void render_audio_adjust_clock(audio_source *s,uint64_t hz,uint64_t d) {abort();}
void event_log(uint8_t type,uint32_t cycle,uint8_t size,uint8_t *payload) {}

// The probe never enables recording, serialization or file output.
int wave_init(FILE *f,uint32_t hz,uint16_t bits,uint16_t channels) {abort();}
int wave_finalize(FILE *f) {abort();}
void vgm_ym2612_init(vgm_writer *w,uint32_t hz) {abort();}
void vgm_ym2612_part1_write(vgm_writer *w,uint32_t cycle,uint8_t reg,uint8_t val) {abort();}
void vgm_ym2612_part2_write(vgm_writer *w,uint32_t cycle,uint8_t reg,uint8_t val) {abort();}
void vgm_sn76489_init(vgm_writer *w,uint32_t hz,uint16_t f,uint8_t size,uint8_t flags) {abort();}
void vgm_sn76489_write(vgm_writer *w,uint32_t cycle,uint8_t val) {abort();}
void vgm_gg_pan_write(vgm_writer *w,uint32_t cycle,uint8_t val) {abort();}
#define NO_ARCHIVE(bits) \
    void save_int##bits(serialize_buffer *b, uint##bits##_t v) {abort();} \
    uint##bits##_t load_int##bits(deserialize_buffer *b) {abort();}
NO_ARCHIVE(8)
NO_ARCHIVE(16)
NO_ARCHIVE(32)
void save_buffer8(serialize_buffer *b, void *p, size_t n) {abort();}
void save_buffer16(serialize_buffer *b, uint16_t *p, size_t n) {abort();}
void load_buffer8(deserialize_buffer *b, void *p, size_t n) {abort();}
void load_buffer16(deserialize_buffer *b, uint16_t *p, size_t n) {abort();}

#ifdef PSII_PSG_SINK
static psg_context psg;
void noise_init(void) { psg_init(&psg,53693175,240); }
void noise_strobe(unsigned char byte) { psg_write(&psg,byte); }
int noise_step(void) {
    unsigned prev=count;
    // Rebase the unused host counter after every complete step.
    psg.cycles=0;
    psg_run(&psg,240);
    if(prev+1!=count || l!=r) abort();
    return l;
}
#else
int main(void) {
    ym2612_context ym;
    psg_context psg;
    ym_init(&ym,53693175,7,0);
    psg_init(&psg,53693175,240);
    // Each record is a master tick, a command (0..3 FM, 4 PSG, 5 status,
    // 6 sample deadline) and a value. Report actual outputs only.
    unsigned cycle,cmd,val;
    while(scanf("%u %u %u",&cycle,&cmd,&val)==3) {
        if(cmd>6) return 2;
        while(ym.current_cycle<cycle) {
            unsigned prev=count;
            ym_run(&ym,ym.current_cycle+42);
            if(prev!=count) printf("fm %u %d %d\n",ym.current_cycle,l,r);
        }
        while(psg.cycles<cycle) {
            unsigned prev=count;
            psg_run(&psg,psg.cycles+240);
            if(prev!=count) printf("psg %u %d %d\n",psg.cycles,l,r);
        }
        if (cmd==0) ym_address_write_part1(&ym,val);
        if (cmd==2) ym_address_write_part2(&ym,val);
        if ((cmd==1)||(cmd==3)) ym_data_write(&ym,val);
        if (cmd==4) psg_write(&psg,val);
        if (cmd==5) printf("status %u %u\n",cycle,ym_read_status(&ym,cycle,val));
    }
    return count==0;
}
#endif
