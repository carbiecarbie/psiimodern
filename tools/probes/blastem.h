/* Compiled into genesis.c, only for the pinned NEW_CORE headless build. */
#include "trace.h"

static genesis_context *machine;
static FILE *events, *inputs, *snapshots;
static unsigned total, started, last_op;
static int crossed_top;

static void store_bytes(FILE *file, const void *p, size_t size)
{
    if (fwrite(p,1,size,file) != size) abort();
}

static void emit(Record r) { store_bytes(events,&r,sizeof r); }

static unsigned flags68(m68k_context *m)
{
    return (m->status << 8) | (!!m->xflag << 4) | (!!m->nflag << 3) |
           (!!m->zflag << 2) | (!!m->vflag << 1) | !!m->cflag;
}

static unsigned pair(const uint8_t *p) { return p[0]*256+p[1]; }

static void observe_state(int start)
{
    genesis_context *g = machine;
    vdp_context *v = g->vdp;
    m68k_context *m = g->m68k;
    z80_context *z = g->z80;
    unsigned f = (z->last_flag_result & 0xa8) | (!!z->zflag << 6) |
                 ((z->chflags & 8) << 1) | (!!z->pvflag << 2) |
                 (!!z->nflag << 1) | (z->chflags >> 7);
    uint32_t s[64] = {0};
    memcpy(s, m->dregs, 32);
    memcpy(s+8, m->aregs, 32);
    s[16] = m->pc-2;
    s[17] = flags68(m);
    s[18] = m->status & 32 ? m->other_sp : m->aregs[7];
    s[19] = m->status & 32 ? m->aregs[7] : m->other_sp;
    uint32_t regs[] = {z->pc,z->sp,z->main[7]*256+f,pair(z->main),pair(z->main+2),
        pair(z->main+4),z->ix,z->iy,z->wz,z->alt[7]*256+z->alt[6],
        pair(z->alt),pair(z->alt+2),pair(z->alt+4),z->i,(z->r&127)|(z->rhigh&128),
        z->imode,z->iff1,z->iff2,0};
    memcpy(s+20,regs,sizeof regs);
    s[39]=g->z80_bank_reg;
    s[40]=m->cycles;
    s[41]=z->cycles;
    s[42]=v->vcounter;
    s[43]=v->hslot;
    s[44]=z->reset;
    s[45]=z->busreq;
    s[46]=z->busack;
    s[47]=g->version_reg;
    s[48]=g->tmss_buffer != NULL;
    s[49]=g->ym->status_address_mask;
    s[50]=g->ym->zero_offset;
    s[51]=g->io.ports[0].device_type;
    s[52]=g->io.ports[1].device_type;
    s[53]=!!(v->flags2 & FLAG2_REGION_PAL);
    s[54]=g->save_size;
    s[55]=g->save_type;
    s[56]=v->flags2;
    s[57]=v->flags;
    s[58]=v->cycles;
    s[59]=m->int_cycle;
    s[60]=m->int_pending;
    s[61]=m->prefetch;
    s[62]=g->bus_busy;
    s[63]=m->stopped;
    unsigned width = start ? 0 : (v->regs[12]&1) ? 320 : 256;
    unsigned height = start ? 0 : v->inactive_start;
    uint64_t t = base_tick + v->cycles;
    uint8_t *p = (uint8_t *)v->fb + v->output_pitch * (v->border_top+v->top_offset)
                 + BORDER_LEFT * 4;
    state_at(t,start,s,g->work_ram,g->zram,v->vdpmem,v->cram,v->vsram,v->regs,
             g->save_storage,p,v->output_pitch,width,height);
    uint32_t device[] = {v->fifo_read,v->fifo_write,v->address,v->cd,v->read_latency,
        v->prefetch,v->pending_vint_start,v->pending_hint_start,g->ym->current_cycle,
        g->ym->busy_start,g->ym->write_cycle,g->ym->status,g->psg->cycles,g->refresh_counter,
        m->int_priority,m->int_ack,z->int_cycle,z->int_end_cycle,z->nmi_cycle};
    fingerprint(t,9,mix(mix(0,device,sizeof device),v->fifo,sizeof v->fifo));
    fingerprint(t,10,mix(0,v->sat_cache,sizeof v->sat_cache));
    fingerprint(t,11,mix(0,g->io.ports[0].input,3));
    if (start) {
        for (unsigned i=0; i<24; i+=4)
            emit((Record){t,'v',i,v->regs[i],v->regs[i+1],v->regs[i+2],v->regs[i+3]});
    } else if (full) {
        store_bytes(snapshots,s,256);
        store_bytes(snapshots,device,sizeof device);
        store_bytes(snapshots,v->fifo,sizeof v->fifo);
        store_bytes(snapshots,v->sat_cache,sizeof v->sat_cache);
        store_bytes(snapshots,g->work_ram,65536);
        store_bytes(snapshots,g->zram,8192);
        store_bytes(snapshots,v->vdpmem,65536);
        store_bytes(snapshots,v->cram,128);
        store_bytes(snapshots,v->vsram,80);
        store_bytes(snapshots,v->regs,24);
        store_bytes(snapshots,g->save_storage,8192);
        for (unsigned y=0;y<height;y++) store_bytes(snapshots,p+y*v->output_pitch,width*4);
    }
}

/* Use the same physical pad API as the frontend. */
static void next_pad(void)
{
    int next = fgetc(inputs);
    if (next < 0) abort();
    for (unsigned i=0; i<8; ++i) {
        if (!((buttons ^ next) & (1<<i))) continue;
        if (next & (1<<i)) io_port_gamepad_down(machine->io.ports,DPAD_UP+i);
        else io_port_gamepad_up(machine->io.ports,DPAD_UP+i);
    }
    vdp_context *v = machine->vdp;
    if ((unsigned)next != buttons)
        event_at(base_tick+v->cycles,'B',0,buttons,next,v->vcounter,v->hslot);
    buttons=next;
}

static void power_on(genesis_context *g)
{
    machine=g;
    vdp_context *v=g->vdp;
    events=fopen("events.raw","wb");
    inputs=fopen("pad.raw","rb");
    full=getenv("M1_FULL") != NULL;
    if (full) snapshots=fopen("frames.raw","wb");
    if (!inputs || !events || (full && !snapshots) || g->save_size!=8192) {
        fprintf(stderr,"Invalid observer setup or SRAM size %u\n",g->save_size);
        abort();
    }
    /* Avoid a host filesystem crossing for every scanline. */
    static char frame_buffer[8<<20], event_buffer[1<<20];
    if (setvbuf(events,event_buffer,_IOFBF,sizeof event_buffer) ||
        (full && setvbuf(snapshots,frame_buffer,_IOFBF,sizeof frame_buffer))) abort();
    fseek(inputs,0,SEEK_END);
    total=ftell(inputs);
    rewind(inputs);
    if (!total) abort();
    /* Both cores start at the first dispatch after vector fetch. */
    g->m68k->cycles=0;
    g->m68k->zflag=g->z80->zflag=1;
    v->vcounter=192;
    v->hslot=133;
    memset(v->fb,0,512*v->output_pitch);
    fprintf(stderr,"Observer layout %zu %zu %zu, pad %u/%u, base %u/%u\n",
        19*sizeof(uint32_t),sizeof v->fifo,sizeof v->sat_cache,
        g->io.ports[0].device_type,g->io.ports[1].device_type,v->vcounter,v->hslot);
    next_pad();
}

void observe_step(m68k_context *m)
{
    if (!started) {
        observe_state(1);
        started=1;
    }
    if (!full) return;
    if (last_op == 0x4e73)
        event_at(base_tick+m->cycles,'T',pc68,m->pc-2,flags68(m),m->aregs[7],0);
    last_op=m->prefetch;
    instruction(base_tick+m->cycles,m->pc-2,m->aregs[7],flags68(m),
                m->dregs[0],m->aregs[0],m->aregs[1],(uint8_t *)machine->work_ram);
}

void observe_ack(m68k_context *m)
{
    event_at(base_tick+m->cycles,'A',pc68,m->int_ack,m->pc-2,m->aregs[7],m->ccr);
}

static unsigned beam(vdp_context *v)
{
    return (v->vcounter<<16) | (v->regs[1]<<8) | v->hslot;
}

void observe_68k(m68k_context *m,unsigned addr,unsigned data,unsigned n,unsigned wr)
{
    if (!full) return;
    access68(base_tick+m->cycles,addr,data,n,wr,beam(machine->vdp));
}

void observe_z(z80_context *z,unsigned addr,unsigned data,unsigned wr)
{
    if (full) access_z(base_tick+z->cycles,z->pc,addr,data,wr);
}

void observe_grant(z80_context *z)
{
    event_at(base_tick+z->cycles,'G',z->pc,z->busreq,z->reset,z->busack,pc68);
}

void video_event(vdp_context *v, unsigned kind)
{
    if (!machine || v != machine->vdp) return;
    uint64_t now=base_tick+v->cycles;
    if (kind=='L') {
        if (v->vcounter==0) crossed_top=1;
        if (v->vcounter!=v->inactive_start || !crossed_top) return;
        crossed_top=0;
        observe_state(0);
        if (++frame_id==total) {
            if (fclose(events) || (full && fclose(snapshots))) abort();
            exit(0);
        }
        next_pad();
    } else if (kind=='D' || kind=='d') {
        unsigned src=v->regs[REG_DMASRC_L] | (v->regs[REG_DMASRC_M]<<8)
                     | (v->regs[REG_DMASRC_H]<<16);
        unsigned len=v->regs[REG_DMALEN_L] | (v->regs[REG_DMALEN_H]<<8);
        event_at(now,kind,pc68,src,v->address,len | (v->cd<<16),beam(v));
    } else {
        event_at(now,kind,pc68,v->flags2,flags68(machine->m68k),v->flags,beam(v));
    }
}
