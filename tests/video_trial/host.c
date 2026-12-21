// SPDX-License-Identifier: GPL-3.0-or-later
// Host bindings for the isolation experiment only. Unexpected dependencies
// abort this test program. No globals, peripherals, debugger or CPU library.
#include "host.h"
#include "event_log.h"
#include "render.h"
#include "terminal.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>

static uint16_t open_bus(system_header *s) {
    return ((video_host *)s)->open;
}
uint16_t psii_dma_read(vdp_context *v,uint32_t word) {
    video_host *h=(video_host *)v->system;
    if(h->count>=512) abort();
    h->read[h->count]=word;
    h->at[h->count++]=v->cycles;
    return h->data[word&511];
}
void psii_dma_start(vdp_context *v) { ((video_host *)v->system)->starts++; }

static const size_t chip_size=sizeof(vdp_context)+VRAM_SIZE;
static const size_t fb_size=512*LINEBUF_SIZE*sizeof(pixel_t);
void video_init(video_host *h) {
    memset(h,0,sizeof *h);
    h->system.get_open_bus_value=open_bus;
    vdp_context *v=h->v=init_vdp_context(0,0,VDP_GENESIS);
    v->system=&h->system;
    v->vcounter=192;
    v->hslot=133;
    memset(v->fb,0,fb_size);
}

static void *relocate(const vdp_context *src,const vdp_context *dst,const void *p) {
    if(!p) return NULL;
    uintptr_t offset=(uintptr_t)p-(uintptr_t)src;
    if(offset<chip_size) return (uint8_t *)dst+offset;
    offset=(uintptr_t)p-(uintptr_t)src->fb;
    if(offset<fb_size) return (uint8_t *)dst->fb+offset;
    abort();
}
void video_copy(video_host *dst,const video_host *src) {
    const vdp_context *from=src->v;
    if(from->renderer || from->enabled_debuggers || from->kmod_msg_buffer || from->s32x_vid) abort();
    vdp_context *to=dst->v;
    pixel_t *local=to->fb;
    *dst=*src;
    dst->v=to;
    memcpy(to,from,chip_size);
    to->system=&dst->system;
    to->fb=local;
    memcpy(local,from->fb,fb_size);
    to->output=relocate(from,to,from->output);
    to->done_composite=relocate(from,to,from->done_composite);
}
int video_equal(const video_host *a,const video_host *b) {
    video_host mapped;
    video_init(&mapped);
    video_copy(&mapped,a);
    vdp_context *v=mapped.v;
    pixel_t *fb=v->fb;
    int equal=!memcmp(fb,b->v->fb,fb_size);
    v->output=relocate(v,b->v,v->output);
    v->done_composite=relocate(v,b->v,v->done_composite);
    v->system=b->v->system;
    v->fb=b->v->fb;
    mapped.v=b->v;
    equal=equal && !memcmp(v,b->v,chip_size) && !memcmp(&mapped,b,sizeof mapped);
    v->fb=fb;
    vdp_free(v);
    return equal;
}

pixel_t render_map_color(uint8_t r,uint8_t g,uint8_t b) {
    return 0xff000000u|((uint32_t)r<<16)|((uint32_t)g<<8)|b;
}
uint32_t render_overscan_top(void) {return 0;}
uint32_t render_overscan_bot(void) {return 0;}
uint8_t is_stdout_enabled(void) {return 0;}
void event_log(uint8_t type,uint32_t cycle,uint8_t size,uint8_t *payload) {}
void event_vram_word(uint32_t cycle,uint32_t address,uint16_t value) {}
void event_vram_byte(uint32_t cycle,uint16_t address,uint8_t byte,uint8_t increment) {}

void init_terminal(void) {abort();}
void warning(char *msg,...) {abort();}
void fatal_error(char *msg,...) {abort();}
uint8_t render_create_window(char *n,uint32_t w,uint32_t h,window_close_handler cb) {abort();}
void render_destroy_window(uint8_t which) {abort();}
void render_framebuffer_updated(uint8_t which,int width) {abort();}
uint8_t render_get_active_framebuffer(void) {abort();}
pixel_t *render_get_framebuffer(uint8_t which,int *pitch) {abort();}
void s32x_video_run(s32x_video *v,uint32_t target) {abort();}
uint8_t s32x_video_composite(s32x_video *v,pixel_t *p,uint8_t *b,uint32_t l,uint8_t h) {abort();}
void s32x_fb_debug(pixel_t *p,uint32_t pitch,s32x_video *v) {abort();}
void reader_ensure_data(event_reader *reader,size_t bytes) {abort();}
#define NO_ARCHIVE(bits) \
    void save_int##bits(serialize_buffer *b,uint##bits##_t v) {abort();} \
    uint##bits##_t load_int##bits(deserialize_buffer *b) {abort();}
NO_ARCHIVE(8)
NO_ARCHIVE(16)
NO_ARCHIVE(32)
void save_buffer8(serialize_buffer *b,void *p,size_t n) {abort();}
void save_buffer16(serialize_buffer *b,uint16_t *p,size_t n) {abort();}
void load_buffer8(deserialize_buffer *b,void *p,size_t n) {abort();}
void load_buffer16(deserialize_buffer *b,uint16_t *p,size_t n) {abort();}
