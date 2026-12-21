// SPDX-License-Identifier: GPL-3.0-or-later
// A block always ends at the caller's exact half-clock. Preserve the T1
// cancellation guard even on phases using the reference fallback.
#include "z80_fast.c"
#include "phases.h"
static __attribute__((noinline)) int contact(PhaseBlock* ctx,unsigned kind,uint64_t value){
    const uint64_t now=ctx->first+(ctx->total-ctx->left)*ctx->spacing;
    return ctx->bus(ctx->user,now,kind,Z80_GET_ADDR(value),Z80_GET_DATA(value));
}
#define ZF_BOUNDARY(cpu) (0)
#define ZF_BUS(word_) do {                                                  \
    PhaseBlock* j=(PhaseBlock*)f;                                           \
    const uint64_t raw=(word_);                                            \
    const bool sel=(raw & Z80_MREQ) && c->pins.ctl_drive && c->pins.addr_drive; \
    bool rd=sel && (raw&Z80_RD);                                           \
    const bool wr=sel && (raw&Z80_WR);                                     \
    if(rd && c->res2){ZF_SYNC_STATE(); if(c->phi==1 && c->t_state==1)rd=false;} \
    const bool ack=(raw&Z80_BUSACK)!=0;                                    \
    uint64_t prior=j->previous;                                            \
    if(rd){                                                                \
        int received=j->read ? (int)Z80_GET_DATA(prior) : contact(j,0,raw);  \
        if(received<0)j->bad=true;                                         \
        Z80_SET_DATA(word_,received);Z80_SET_DATA(prior,received);           \
    }                                                                      \
    if(wr && !j->write && contact(j,1,raw)<0)j->bad=true;                   \
    if(j->grant!=ack && contact(j,ack?3:2,raw)<0)j->bad=true;               \
    j->read=rd;j->write=wr;j->grant=ack;                                   \
    if((raw&Z80_IORQ) && !(raw&Z80_M1))j->bad=true;                        \
    j->previous=(word_);                                                   \
    if(--j->left==0 || j->bad){j->rawOut=raw;j->intervalIn=prior;zf_exit=1;}\
} while(0)
#include "z80_fast_run.h"
uint64_t run_phases(PhaseBlock* j){
    return z80f_run(&j->frame,j->previous);
}
