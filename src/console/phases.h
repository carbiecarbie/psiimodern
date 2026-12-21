// SPDX-License-Identifier: GPL-3.0-or-later
// Block adapter around the already verified cfast sources.
// Each board access is synchronous. No instruction-boundary rounding.
#pragma once
#include <z80_fast.h>

typedef struct PhaseBlock {
    z80f_t frame;
    uint64_t previous,intervalIn,rawOut,first,spacing;
    unsigned left,total;
    bool read,write,grant,bad;
    void* user;
    int (*bus)(void*,uint64_t,unsigned,uint16_t,uint8_t);
} PhaseBlock;
uint64_t run_phases(PhaseBlock*);
