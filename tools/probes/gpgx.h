/* Included in cinterface.c after its host declarations. No device reads. */
#include "trace.h"
extern unsigned obs_chip(void);
static uint32_t *mail;
static uint8_t logical[8192];
static unsigned entered, previous, was_rte;
#define CAPACITY 0xe0000

static void emit(Record r)
{
    if (mail[1] + sizeof r > CAPACITY - 16) {
        mail[2] = 1;
        return;
    }
    memcpy((char *)(mail + 4) + mail[1], &r, sizeof r);
    mail[1] += sizeof r;
}

static unsigned beam(void)
{
    return (v_counter << 16) | (reg[1] << 8) | reg[12];
}

static void observe_state(int start)
{
    uint32_t s[64] = {0};
    for (int i = 0; i < 16; i++) s[i] = m68k_get_reg(M68K_REG_D0 + i);
    s[16] = m68k_get_reg(M68K_REG_PC);
    s[17] = m68k_get_reg(M68K_REG_SR);
    s[18] = m68k_get_reg(M68K_REG_USP);
    s[19] = m68k_get_reg(M68K_REG_ISP);
    uint32_t z[] = {Z80.pc.d,Z80.sp.d,Z80.af.d,Z80.bc.d,Z80.de.d,Z80.hl.d,
        Z80.ix.d,Z80.iy.d,Z80.wz.d,Z80.af2.d,Z80.bc2.d,Z80.de2.d,Z80.hl2.d,
        Z80.i, (Z80.r & 127) | (Z80.r2 & 128), Z80.im, Z80.iff1,Z80.iff2,Z80.halt};
    memcpy(s+20, z, sizeof z);
    s[39] = zbank;
    s[40] = m68k.cycles;
    s[41] = Z80.cycles;
    s[42] = start ? v_counter : bitmap.viewport.h;
    s[43] = hctab[0];
    s[44] = !(zstate & 1);
    s[45] = !!(zstate & 2);
    s[46] = (zstate & 3) == 3;
    s[47] = io_reg[0];
    s[48] = config.bios;
    s[49] = config.ym3438;
    s[50] = obs_chip();
    s[51] = input.dev[0];
    s[52] = input.dev[4];
    s[53] = vdp_pal;
    s[54] = sram.start;
    s[55] = sram.end;
    s[56] = vint_pending;
    s[57] = hint_pending;
    s[58] = dma_length;
    s[59] = status;
    s[60] = m68k.refresh_cycles;
    s[61] = Z80.irq_state;
    s[62] = zstate;
    s[63] = mcycles_vdp;
    for (int i = 0; i < 8192; i++) logical[i] = sram.sram[2*i+1];
    state_at(base_tick, start, s, work_ram, zram, vram, cram, vsram, reg,
             logical, bitmap.data, bitmap.pitch, start ? 0 : vwidth, start ? 0 : vheight);
    fingerprint(base_tick, 9, mix(0, sram.sram, 16384));
    fingerprint(base_tick, 10, mix(mix(0, vsram, 128), reg, 32));
    fingerprint(base_tick, 11, mix(0, io_reg, 16));
    if (start) {
        for (unsigned i=0; i<24; i+=4)
            emit((Record){base_tick,'v',i,reg[i],reg[i+1],reg[i+2],reg[i+3]});
    }
}

static void begin_observation(void)
{
    full = mail[0] == 1;
    mail[1] = mail[2] = 0;
    mail[3] = frame_id;
    buttons = (input.pad[0] & 0x8f) | ((input.pad[0] & 0x30)<<1) | ((input.pad[0] & 0x40)>>2);
    if (!frame_id) {
        /* Select a common reset release phase. No boot program or game instruction
           has run. Both reset vectors have already been fetched. */
        m68k.cycles = Z80.cycles = 0;
        m68k.refresh_cycles = 128 * 7;
    }
    if (buttons != previous) event_at(base_tick,'B',0,previous,buttons,bitmap.viewport.h,hctab[0]);
    previous = buttons;
}

static void end_observation(void)
{
    base_tick += mcycles_vdp;
    observe_state(0);
    frame_id++;
}

void obs_step(unsigned pc)
{
    if (!entered) {
        observe_state(1);
        entered = 1;
    }
    if (!full) return;
    if (was_rte) event_at(base_tick+m68k.cycles,'T',pc68,pc,m68k_get_reg(M68K_REG_SR),m68k.dar[15],0);
    was_rte = pc == 0x5b1a;
    instruction(base_tick+m68k.cycles, pc, m68k.dar[15], m68k_get_reg(M68K_REG_SR),
                m68k.dar[0],m68k.dar[8],m68k.dar[9],work_ram);
}

void obs_access(unsigned a, unsigned d, unsigned size, unsigned wr)
{
    if (entered) access68(base_tick+m68k.cycles, a, d, size, wr, beam());
}

void obs_z(unsigned addr, unsigned data, unsigned wr)
{
    access_z(base_tick+Z80.cycles, Z80.pc.d, addr, data, wr);
}

void obs_mark(unsigned k, unsigned cycle, unsigned a, unsigned b, unsigned c)
{
    event_at(base_tick+cycle,k,pc68,a,b,c,beam());
}
