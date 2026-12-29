// SPDX-License-Identifier: GPL-3.0-or-later
// A faster way to step the FM chip, working on the library's own state.
// Derived from Nuked-OPN2 1.0.12, Copyright (C) 2017-2022 Alexey Khokholov
// (Nuke.YKT), distributed under the GNU LGPL 2.1 or later WITHOUT ANY WARRANTY,
// without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
// PARTICULAR PURPOSE. Its tables and logic were rearranged here in December
// 2026 to step 24 cycles together. As section 3 of the LGPL 2.1 allows, this
// copy is under the GNU GPL, version 3 or later, like the rest of the player.
// The library itself stays under the LGPL and stays the reference:
// tests/sound.cpp compares every output and every byte of state with it.
// A player built with another copy of the library (PSII_FM_LIBRARY) leaves this
// file empty and uses that copy alone, so that a change made there is heard.
#ifndef PSII_FM_LIBRARY
#include "console/sound.h"
#include <bit>
#include <cstring>
#include <stdexcept>

namespace psii {
namespace {

enum : Bit8u {
    eg_num_attack = 0,
    eg_num_decay = 1,
    eg_num_sustain = 2,
    eg_num_release = 3
};

constexpr Bit16u logsinrom[256] = {
    0x859, 0x6c3, 0x607, 0x58b, 0x52e, 0x4e4, 0x4a6, 0x471,
    0x443, 0x41a, 0x3f5, 0x3d3, 0x3b5, 0x398, 0x37e, 0x365,
    0x34e, 0x339, 0x324, 0x311, 0x2ff, 0x2ed, 0x2dc, 0x2cd,
    0x2bd, 0x2af, 0x2a0, 0x293, 0x286, 0x279, 0x26d, 0x261,
    0x256, 0x24b, 0x240, 0x236, 0x22c, 0x222, 0x218, 0x20f,
    0x206, 0x1fd, 0x1f5, 0x1ec, 0x1e4, 0x1dc, 0x1d4, 0x1cd,
    0x1c5, 0x1be, 0x1b7, 0x1b0, 0x1a9, 0x1a2, 0x19b, 0x195,
    0x18f, 0x188, 0x182, 0x17c, 0x177, 0x171, 0x16b, 0x166,
    0x160, 0x15b, 0x155, 0x150, 0x14b, 0x146, 0x141, 0x13c,
    0x137, 0x133, 0x12e, 0x129, 0x125, 0x121, 0x11c, 0x118,
    0x114, 0x10f, 0x10b, 0x107, 0x103, 0x0ff, 0x0fb, 0x0f8,
    0x0f4, 0x0f0, 0x0ec, 0x0e9, 0x0e5, 0x0e2, 0x0de, 0x0db,
    0x0d7, 0x0d4, 0x0d1, 0x0cd, 0x0ca, 0x0c7, 0x0c4, 0x0c1,
    0x0be, 0x0bb, 0x0b8, 0x0b5, 0x0b2, 0x0af, 0x0ac, 0x0a9,
    0x0a7, 0x0a4, 0x0a1, 0x09f, 0x09c, 0x099, 0x097, 0x094,
    0x092, 0x08f, 0x08d, 0x08a, 0x088, 0x086, 0x083, 0x081,
    0x07f, 0x07d, 0x07a, 0x078, 0x076, 0x074, 0x072, 0x070,
    0x06e, 0x06c, 0x06a, 0x068, 0x066, 0x064, 0x062, 0x060,
    0x05e, 0x05c, 0x05b, 0x059, 0x057, 0x055, 0x053, 0x052,
    0x050, 0x04e, 0x04d, 0x04b, 0x04a, 0x048, 0x046, 0x045,
    0x043, 0x042, 0x040, 0x03f, 0x03e, 0x03c, 0x03b, 0x039,
    0x038, 0x037, 0x035, 0x034, 0x033, 0x031, 0x030, 0x02f,
    0x02e, 0x02d, 0x02b, 0x02a, 0x029, 0x028, 0x027, 0x026,
    0x025, 0x024, 0x023, 0x022, 0x021, 0x020, 0x01f, 0x01e,
    0x01d, 0x01c, 0x01b, 0x01a, 0x019, 0x018, 0x017, 0x017,
    0x016, 0x015, 0x014, 0x014, 0x013, 0x012, 0x011, 0x011,
    0x010, 0x00f, 0x00f, 0x00e, 0x00d, 0x00d, 0x00c, 0x00c,
    0x00b, 0x00a, 0x00a, 0x009, 0x009, 0x008, 0x008, 0x007,
    0x007, 0x007, 0x006, 0x006, 0x005, 0x005, 0x005, 0x004,
    0x004, 0x004, 0x003, 0x003, 0x003, 0x002, 0x002, 0x002,
    0x002, 0x001, 0x001, 0x001, 0x001, 0x001, 0x001, 0x001,
    0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000
};

constexpr Bit16u exprom[256] = {
    0x000, 0x003, 0x006, 0x008, 0x00b, 0x00e, 0x011, 0x014,
    0x016, 0x019, 0x01c, 0x01f, 0x022, 0x025, 0x028, 0x02a,
    0x02d, 0x030, 0x033, 0x036, 0x039, 0x03c, 0x03f, 0x042,
    0x045, 0x048, 0x04b, 0x04e, 0x051, 0x054, 0x057, 0x05a,
    0x05d, 0x060, 0x063, 0x066, 0x069, 0x06c, 0x06f, 0x072,
    0x075, 0x078, 0x07b, 0x07e, 0x082, 0x085, 0x088, 0x08b,
    0x08e, 0x091, 0x094, 0x098, 0x09b, 0x09e, 0x0a1, 0x0a4,
    0x0a8, 0x0ab, 0x0ae, 0x0b1, 0x0b5, 0x0b8, 0x0bb, 0x0be,
    0x0c2, 0x0c5, 0x0c8, 0x0cc, 0x0cf, 0x0d2, 0x0d6, 0x0d9,
    0x0dc, 0x0e0, 0x0e3, 0x0e7, 0x0ea, 0x0ed, 0x0f1, 0x0f4,
    0x0f8, 0x0fb, 0x0ff, 0x102, 0x106, 0x109, 0x10c, 0x110,
    0x114, 0x117, 0x11b, 0x11e, 0x122, 0x125, 0x129, 0x12c,
    0x130, 0x134, 0x137, 0x13b, 0x13e, 0x142, 0x146, 0x149,
    0x14d, 0x151, 0x154, 0x158, 0x15c, 0x160, 0x163, 0x167,
    0x16b, 0x16f, 0x172, 0x176, 0x17a, 0x17e, 0x181, 0x185,
    0x189, 0x18d, 0x191, 0x195, 0x199, 0x19c, 0x1a0, 0x1a4,
    0x1a8, 0x1ac, 0x1b0, 0x1b4, 0x1b8, 0x1bc, 0x1c0, 0x1c4,
    0x1c8, 0x1cc, 0x1d0, 0x1d4, 0x1d8, 0x1dc, 0x1e0, 0x1e4,
    0x1e8, 0x1ec, 0x1f0, 0x1f5, 0x1f9, 0x1fd, 0x201, 0x205,
    0x209, 0x20e, 0x212, 0x216, 0x21a, 0x21e, 0x223, 0x227,
    0x22b, 0x230, 0x234, 0x238, 0x23c, 0x241, 0x245, 0x249,
    0x24e, 0x252, 0x257, 0x25b, 0x25f, 0x264, 0x268, 0x26d,
    0x271, 0x276, 0x27a, 0x27f, 0x283, 0x288, 0x28c, 0x291,
    0x295, 0x29a, 0x29e, 0x2a3, 0x2a8, 0x2ac, 0x2b1, 0x2b5,
    0x2ba, 0x2bf, 0x2c4, 0x2c8, 0x2cd, 0x2d2, 0x2d6, 0x2db,
    0x2e0, 0x2e5, 0x2e9, 0x2ee, 0x2f3, 0x2f8, 0x2fd, 0x302,
    0x306, 0x30b, 0x310, 0x315, 0x31a, 0x31f, 0x324, 0x329,
    0x32e, 0x333, 0x338, 0x33d, 0x342, 0x347, 0x34c, 0x351,
    0x356, 0x35b, 0x360, 0x365, 0x36a, 0x370, 0x375, 0x37a,
    0x37f, 0x384, 0x38a, 0x38f, 0x394, 0x399, 0x39f, 0x3a4,
    0x3a9, 0x3ae, 0x3b4, 0x3b9, 0x3bf, 0x3c4, 0x3c9, 0x3cf,
    0x3d4, 0x3da, 0x3df, 0x3e4, 0x3ea, 0x3ef, 0x3f5, 0x3fa
};

constexpr std::array<Bit16u, 512> logsin512 = [] {
    std::array<Bit16u, 512> t{};
    for (unsigned i = 0; i < 256; ++i) {
        t[i] = logsinrom[i];
        t[256 + i] = logsinrom[255 - i];
    }
    return t;
}();

constexpr std::array<Bit16u, 256> exprom_scaled = [] {
    std::array<Bit16u, 256> t{};
    for (unsigned i = 0; i < 256; ++i)
        t[i] = static_cast<Bit16u>((exprom[i ^ 0xffu] | 0x400u) << 2);
    return t;
}();

constexpr Bit8u fn_note[16] = {
    0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 3, 3, 3, 3, 3, 3
};

constexpr Bit8u eg_stephi[4][4] = {
    { 0, 0, 0, 0 },
    { 1, 0, 0, 0 },
    { 1, 0, 1, 0 },
    { 1, 1, 1, 0 }
};

constexpr Bit8u eg_am_shift[4] = { 7, 3, 1, 0 };
constexpr Bit32u pg_detune[8] = { 16, 17, 19, 20, 22, 24, 27, 29 };

constexpr Bit8u pg_lfo_sh1[8][8] = {
    { 7, 7, 7, 7, 7, 7, 7, 7 },
    { 7, 7, 7, 7, 7, 7, 7, 7 },
    { 7, 7, 7, 7, 7, 7, 1, 1 },
    { 7, 7, 7, 7, 1, 1, 1, 1 },
    { 7, 7, 7, 1, 1, 1, 1, 0 },
    { 7, 7, 1, 1, 0, 0, 0, 0 },
    { 7, 7, 1, 1, 0, 0, 0, 0 },
    { 7, 7, 1, 1, 0, 0, 0, 0 }
};

constexpr Bit8u pg_lfo_sh2[8][8] = {
    { 7, 7, 7, 7, 7, 7, 7, 7 },
    { 7, 7, 7, 7, 2, 2, 2, 2 },
    { 7, 7, 7, 2, 2, 2, 7, 7 },
    { 7, 7, 2, 2, 7, 7, 2, 2 },
    { 7, 7, 2, 7, 7, 7, 2, 7 },
    { 7, 7, 7, 2, 7, 7, 2, 1 },
    { 7, 7, 7, 2, 7, 7, 2, 1 },
    { 7, 7, 7, 2, 7, 7, 2, 1 }
};

constexpr Bit16u op_offset[12] = {
    0x000, 0x001, 0x002, 0x100, 0x101, 0x102,
    0x004, 0x005, 0x006, 0x104, 0x105, 0x106
};

constexpr Bit16u ch_offset[6] = {
    0x000, 0x001, 0x002, 0x100, 0x101, 0x102
};

constexpr Bit32u lfo_cycles[8] = { 108, 77, 71, 67, 62, 44, 8, 5 };

constexpr Bit8u slot_m1[24] = {
    23,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22
};
constexpr Bit8u slot_m2[24] = {
    22,23,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21
};
constexpr Bit8u slot_m4[24] = {
    20,21,22,23,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19
};
constexpr Bit8u slot_m5[24] = {
    19,20,21,22,23,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18
};
constexpr Bit8u slot_m6[24] = {
    18,19,20,21,22,23,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17
};
constexpr Bit8u slot_p6[24] = {
    6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,0,1,2,3,4,5
};
constexpr Bit8u slot_next[24] = {
    1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,0
};
constexpr Bit8u slot_mod12[24] = {
    0,1,2,3,4,5,6,7,8,9,10,11,0,1,2,3,4,5,6,7,8,9,10,11
};
constexpr Bit8u slot_ch[24] = {
    0,1,2,3,4,5,0,1,2,3,4,5,0,1,2,3,4,5,0,1,2,3,4,5
};
constexpr Bit8u slot_op[24] = {
    0,0,0,0,0,0,1,1,1,1,1,1,2,2,2,2,2,2,3,3,3,3,3,3
};
constexpr Bit8u ch_next[6] = { 1, 2, 3, 4, 5, 0 };
constexpr Bit8u ym_out_order[6] = { 1, 5, 3, 0, 4, 2 };

inline bool any_test_mode(const ym3438_t& c) {
    std::uint64_t t21, t2c;
    std::memcpy(&t21, c.mode_test_21, 8);
    std::memcpy(&t2c, c.mode_test_2c, 8);
    return (t21 | t2c | c.pin_test_in) != 0;
}

inline Bit16s clamp_ch(Bit16s sum) {
    if (sum > 255) return 255;
    if (sum < -256) return -256;
    return sum;
}

// Compute one operator's FM output when mode_test_21[4] == 0.
// When eg_out >= 0x340, level >= 0xd00 and (max exprom_scaled >> 13) == 0.
inline Bit16s fm_calc(Bit16u mod, Bit32u pg_phase, Bit16u eg_out) {
    if (eg_out >= 0x340u) return 0;
    const unsigned phase = (mod + (pg_phase >> 10)) & 0x3ffu;
    const unsigned level = logsin512[phase & 0x1ffu] + (unsigned(eg_out) << 2);
    if (level >= 0xd00u) return 0;
    const Bit16s mag = static_cast<Bit16s>(exprom_scaled[level & 0xffu] >> (level >> 8));
    return (phase & 0x200u) ? static_cast<Bit16s>(-mag) : mag;
}

inline Bit32u calc_pg_inc_val(Bit32u fnum, Bit8u pg_block, Bit8u kcode, Bit8u lfo,
                              Bit8u pms, Bit8u dt, Bit8u multi) {
    const Bit32u fnum_h = fnum >> 4;
    fnum <<= 1;
    Bit8u lfo_l = lfo & 0x0f;
    if (lfo_l & 0x08) lfo_l ^= 0x0f;
    Bit32u fm = (fnum_h >> pg_lfo_sh1[pms][lfo_l]) + (fnum_h >> pg_lfo_sh2[pms][lfo_l]);
    if (pms > 5) fm <<= pms - 5;
    fm >>= 2;
    fnum = (lfo & 0x10) ? (fnum - fm) : (fnum + fm);
    fnum &= 0xfff;
    Bit32u basefreq = (fnum << pg_block) >> 2;
    const Bit8u dt_l = dt & 0x03;
    Bit8u detune = 0;
    if (dt_l) {
        if (kcode > 0x1c) kcode = 0x1c;
        const Bit8u block = kcode >> 2;
        const Bit8u note = kcode & 0x03;
        const Bit8u sum = block + 9 + ((dt_l == 3) | (dt_l & 0x02));
        detune = static_cast<Bit8u>(pg_detune[((sum & 1) << 2) | note] >> (9 - (sum >> 1)));
    }
    basefreq = (dt & 0x04) ? (basefreq - detune) : (basefreq + detune);
    basefreq &= 0x1ffff;
    return ((basefreq * multi) >> 1) & 0xfffff;
}

inline void slot_freq(const ym3438_t& chip, unsigned s, Bit16u& fn, Bit8u& blk, Bit8u& kc) {
    if (chip.mode_ch3) {
        if (s == 2) { fn = chip.fnum_3ch[1]; blk = chip.block_3ch[1]; kc = chip.kcode_3ch[1]; return; }
        if (s == 8) { fn = chip.fnum_3ch[0]; blk = chip.block_3ch[0]; kc = chip.kcode_3ch[0]; return; }
        if (s == 14) { fn = chip.fnum_3ch[2]; blk = chip.block_3ch[2]; kc = chip.kcode_3ch[2]; return; }
    }
    const unsigned ch = slot_ch[s];
    fn = chip.fnum[ch];
    blk = chip.block[ch];
    kc = chip.kcode[ch];
}

inline Bit8u slot_kcode(const ym3438_t& chip, unsigned s) {
    if (chip.mode_ch3) {
        if (s == 2) return chip.kcode_3ch[1];
        if (s == 8) return chip.kcode_3ch[0];
        if (s == 14) return chip.kcode_3ch[2];
    }
    return chip.kcode[slot_ch[s]];
}

inline Bit8u slot_eg_rate(const ym3438_t& chip, unsigned s) {
    if (chip.eg_kon[s] && chip.eg_ssg_repeat_latch[s]) return chip.ar[s];
    switch (chip.eg_state[s]) {
    case eg_num_attack:  return chip.ar[s];
    case eg_num_decay:   return chip.dr[s];
    case eg_num_sustain: return chip.sr[s];
    default:             return static_cast<Bit8u>((chip.rr[s] << 1) | 1);
    }
}

inline Bit8u calc_eg_inc(Bit8u eg_rate, Bit8u eg_ksv, Bit16u eg_quotient,
                         Bit8u eg_shift_lock, Bit8u eg_timer_low_lock) {
    if (eg_rate == 0 || eg_quotient != 2) return 0;
    Bit8u rate = static_cast<Bit8u>((eg_rate << 1) + eg_ksv);
    if (rate > 0x3f) rate = 0x3f;
    if (rate < 48) {
        const Bit8u sum = static_cast<Bit8u>(((rate >> 2) + eg_shift_lock) & 0x0f);
        if (sum == 12) return 1;
        if (sum == 13) return (rate >> 1) & 1;
        if (sum == 14) return rate & 1;
        return 0;
    }
    Bit8u inc = static_cast<Bit8u>(eg_stephi[rate & 3][eg_timer_low_lock] + (rate >> 2) - 11);
    return inc > 4 ? 4 : inc;
}

inline Bit8u calc_eg_ratemax(Bit8u eg_rate, Bit8u eg_ksv) {
    Bit8u rate = static_cast<Bit8u>((eg_rate << 1) + eg_ksv);
    if (rate > 0x3f) rate = 0x3f;
    return (rate >> 1) == 0x1f;
}

// Steady ADSR step for a slot with settled key-on, no CSM, and no SSG-EG.
inline void adsr_steady(ym3438_t& chip, unsigned s, Bit8u inc, Bit8u ratemax) {
    const Bit8u nkon = chip.eg_kon[s];
    const Bit8u state = chip.eg_state[s];
    const Bit16s level = static_cast<Bit16s>(chip.eg_level[s]);
    if (state == eg_num_release && level == 0x3ff && !nkon) return;
    const bool eg_off = (level & 0x3f0) == 0x3f0;
    Bit8u nextstate = state;
    Bit16s nextlevel = level;
    Bit16s delta = 0;
    switch (state) {
    case eg_num_attack:
        if (level == 0) {
            nextstate = eg_num_decay;
        } else if (inc && !ratemax && nkon) {
            delta = static_cast<Bit16s>(static_cast<Bit32s>(static_cast<Bit32u>(~Bit32s(level)) << inc) >> 5);
        }
        break;
    case eg_num_decay:
        if ((level >> 4) == (chip.sl[s] << 1)) {
            nextstate = eg_num_sustain;
        } else if (!eg_off && inc) {
            delta = static_cast<Bit16s>(1 << (inc - 1));
        }
        break;
    case eg_num_sustain:
    case eg_num_release:
        if (!eg_off && inc) {
            delta = static_cast<Bit16s>(1 << (inc - 1));
        }
        break;
    }
    if (!nkon) nextstate = eg_num_release;
    if (state != eg_num_attack && eg_off) {
        nextstate = eg_num_release;
        nextlevel = 0x3ff;
    }
    nextlevel = static_cast<Bit16s>(nextlevel + delta);
    chip.eg_level[s] = static_cast<Bit16u>(nextlevel) & 0x3ff;
    chip.eg_state[s] = nextstate;
}

inline void adsr_zero_inc(ym3438_t& chip, unsigned s) {
    const Bit8u state = chip.eg_state[s];
    const Bit16u level = chip.eg_level[s];
    const Bit8u nkon = chip.eg_kon[s];
    if (state == eg_num_release && level == 0x3ff && !nkon) return;
    const bool eg_off = (level & 0x3f0) == 0x3f0;
    Bit8u nextstate = state;
    if (state == eg_num_attack) {
        if (level == 0) nextstate = eg_num_decay;
    } else if (state == eg_num_decay) {
        if ((level >> 4) == (chip.sl[s] << 1)) nextstate = eg_num_sustain;
    }
    if (!nkon) nextstate = eg_num_release;
    if (state != eg_num_attack && eg_off) {
        chip.eg_state[s] = eg_num_release;
        chip.eg_level[s] = 0x3ff;
        return;
    }
    chip.eg_state[s] = nextstate;
}

// The same step for an operator with SSG-EG. Its envelope can restart by
// itself, which also restarts the phase, and the volume can be inverted.
inline void adsr_looped(ym3438_t& chip, unsigned s, Bit8u inc, Bit8u ratemax) {
    const Bit8u kon = chip.eg_kon[s];
    const Bit8u state = chip.eg_state[s];
    const Bit16s level = static_cast<Bit16s>(chip.eg_level[s]);
    const bool restart = kon && chip.eg_ssg_repeat_latch[s];
    const bool enable = chip.eg_ssg_enable[s];
    const bool eg_off = enable ? (level >> 9) != 0 : (level & 0x3f0) == 0x3f0;
    const Bit16s rise = inc && !ratemax && kon && level != 0
        ? static_cast<Bit16s>(static_cast<Bit32s>(static_cast<Bit32u>(~Bit32s(level)) << inc) >> 5) : 0;
    const Bit16s fall = inc && !eg_off ? static_cast<Bit16s>((1 << (inc - 1)) << (enable ? 2 : 0)) : 0;
    Bit8u nextstate = state;
    Bit16s nextlevel = level;
    Bit16s delta = 0;
    chip.pg_reset[s] = chip.eg_ssg_pgrst_latch[s];
    if (restart) {
        nextstate = eg_num_attack;
        if (ratemax) nextlevel = 0;
        else if (state == eg_num_attack) delta = rise;
    } else {
        if (state == eg_num_attack) {
            if (level == 0) nextstate = eg_num_decay;
            else delta = rise;
        } else if (state == eg_num_decay && (level >> 4) == (chip.sl[s] << 1)) {
            nextstate = eg_num_sustain;
        } else {
            delta = fall;
        }
        if (!kon) nextstate = eg_num_release;
        if (!chip.eg_ssg_hold_up_latch[s] && state != eg_num_attack && eg_off) {
            nextstate = eg_num_release;
            nextlevel = 0x3ff;
        }
    }
    chip.eg_level[s] = static_cast<Bit16u>(nextlevel + delta) & 0x3ff;
    chip.eg_state[s] = nextstate;
}

// The SSG-EG decision an operator takes two cycles before that step. As in
// Fm::tick, the volume follows the direction from before the decision.
inline void loop_control(ym3438_t& chip, unsigned s) {
    const Bit8u ssg = chip.ssg_eg[s], kon = chip.eg_kon[s];
    Bit8u dir = chip.eg_ssg_dir[s];
    const bool full = (chip.eg_level[s] & 0x200) != 0;
    chip.eg_ssg_inv[s] = kon && (bool(dir) != ((ssg & 12) == 12));
    chip.eg_ssg_pgrst_latch[s] = full && (ssg & 3) == 0;
    chip.eg_ssg_repeat_latch[s] = full && (ssg & 1) == 0;
    chip.eg_ssg_hold_up_latch[s] = kon && ((ssg & 7) == 5 || (ssg & 7) == 3);
    if (full && (ssg & 3) == 2) dir ^= 1;
    if (full && (ssg & 3) == 3) dir = 1;
    chip.eg_ssg_dir[s] = dir & kon;
    chip.eg_ssg_enable[s] = 1;
}

inline void eg_gen_steady(ym3438_t& chip, unsigned s, Bit8u lfo_am_val) {
    Bit16u level = chip.eg_level[s];
    if (chip.eg_ssg_inv[s]) level = (512 - level) & 0x3ff;
    level = static_cast<Bit16u>(level + lfo_am_val + (chip.tl[s] << 3));
    if (level > 0x3ff) level = 0x3ff;
    chip.eg_out[s] = level;
}

// Single-cycle FMPrepare + ChGenerate + FMGenerate + Phase + Envelope + IO
// without modulo/divide or dead-subsystem work. Assumes !any_test_mode(chip).
inline void step_single_fast(ym3438_t& chip) {
    const unsigned c = chip.cycles;
    const unsigned ch = slot_ch[c];

    chip.lfo_inc = 0;
    chip.pg_read >>= 1;
    chip.eg_read[1] >>= 1;
    chip.eg_cycle++;

    if (c == 1 && chip.eg_quotient == 2) {
        chip.eg_shift_lock = chip.eg_cycle_stop ? 0 : static_cast<Bit8u>(chip.eg_shift + 1);
        chip.eg_timer_low_lock = static_cast<Bit8u>(chip.eg_timer & 0x03);
    }

    switch (c) {
    case 0:
        chip.lfo_pm = chip.lfo_cnt >> 2;
        chip.lfo_am = static_cast<Bit8u>(((chip.lfo_cnt & 0x40) ? (chip.lfo_cnt & 0x3f) : (chip.lfo_cnt ^ 0x3f)) << 1);
        break;
    case 1:
        chip.eg_quotient = (chip.eg_quotient + 1 == 3) ? 0 : static_cast<Bit16u>(chip.eg_quotient + 1);
        chip.eg_cycle = 0;
        chip.eg_cycle_stop = 1;
        chip.eg_shift = 0;
        chip.eg_timer_inc |= static_cast<Bit8u>(chip.eg_quotient >> 1);
        chip.eg_timer = static_cast<Bit16u>(chip.eg_timer + chip.eg_timer_inc);
        chip.eg_timer_inc = static_cast<Bit8u>(chip.eg_timer >> 12);
        chip.eg_timer &= 0xfff;
        break;
    case 2:
        chip.pg_read = chip.pg_phase[21] & 0x3ff;
        chip.eg_read[1] = chip.eg_out[0];
        break;
    case 13:
        chip.eg_cycle = 0;
        chip.eg_cycle_stop = 1;
        chip.eg_shift = 0;
        chip.eg_timer = static_cast<Bit16u>(chip.eg_timer + chip.eg_timer_inc);
        chip.eg_timer_inc = static_cast<Bit8u>(chip.eg_timer >> 12);
        chip.eg_timer &= 0xfff;
        break;
    case 23:
        chip.lfo_inc = 1;
        break;
    }

    if (((chip.eg_timer >> chip.eg_cycle) & 1u) & chip.eg_cycle_stop) {
        chip.eg_shift = chip.eg_cycle;
        chip.eg_cycle_stop = 0;
    }

    // DoIO
    if (chip.write_a | chip.write_d | chip.write_a_en | chip.write_d_en | chip.write_busy) {
        chip.write_a_en = (chip.write_a & 0x03) == 0x01;
        chip.write_d_en = (chip.write_d & 0x03) == 0x01;
        chip.write_a <<= 1;
        chip.write_d <<= 1;
        chip.busy = chip.write_busy;
        chip.write_busy_cnt += chip.write_busy;
        chip.write_busy = (chip.write_busy && !(chip.write_busy_cnt >> 5)) || chip.write_d_en;
        chip.write_busy_cnt &= 0x1f;
    } else {
        chip.busy = 0;
    }

    // DoTimerA
    if (chip.timer_a_load | chip.timer_a_load_lock | chip.timer_a_load_latch |
        chip.timer_a_overflow | chip.timer_a_reset | chip.mode_csm | chip.mode_kon_csm) {
        Bit8u load = chip.timer_a_overflow;
        if (c == 2) {
            load |= (!chip.timer_a_load_lock && chip.timer_a_load);
            chip.timer_a_load_lock = chip.timer_a_load;
            chip.mode_kon_csm = chip.mode_csm ? load : 0;
        }
        Bit16u time = chip.timer_a_load_latch ? chip.timer_a_reg : chip.timer_a_cnt;
        chip.timer_a_load_latch = load;
        if (c == 1 && chip.timer_a_load_lock) time++;
        if (chip.timer_a_reset) {
            chip.timer_a_reset = 0;
            chip.timer_a_overflow_flag = 0;
        } else {
            chip.timer_a_overflow_flag |= chip.timer_a_overflow & chip.timer_a_enable;
        }
        chip.timer_a_overflow = static_cast<Bit8u>(time >> 10);
        chip.timer_a_cnt = time & 0x3ff;
    }

    // DoTimerB
    if (chip.timer_b_load | chip.timer_b_load_lock | chip.timer_b_load_latch |
        chip.timer_b_overflow | chip.timer_b_reset) {
        Bit8u load = chip.timer_b_overflow;
        if (c == 2) {
            load |= (!chip.timer_b_load_lock && chip.timer_b_load);
            chip.timer_b_load_lock = chip.timer_b_load;
        }
        Bit16u time = chip.timer_b_load_latch ? chip.timer_b_reg : chip.timer_b_cnt;
        chip.timer_b_load_latch = load;
        if (c == 1) chip.timer_b_subcnt++;
        if (chip.timer_b_subcnt == 0x10 && chip.timer_b_load_lock) time++;
        chip.timer_b_subcnt &= 0x0f;
        if (chip.timer_b_reset) {
            chip.timer_b_reset = 0;
            chip.timer_b_overflow_flag = 0;
        } else {
            chip.timer_b_overflow_flag |= chip.timer_b_overflow & chip.timer_b_enable;
        }
        chip.timer_b_overflow = static_cast<Bit8u>(time >> 8);
        chip.timer_b_cnt = time & 0xff;
    } else if (c == 1) {
        chip.timer_b_subcnt = (chip.timer_b_subcnt + 1) & 0x0f;
    }

    // KeyOn
    chip.eg_kon_latch[c] = chip.mode_kon[c];
    chip.eg_kon_csm[c] = 0;
    if (ch == 2 && chip.mode_kon_csm) {
        chip.eg_kon_latch[c] = 1;
        chip.eg_kon_csm[c] = 1;
    }
    if (c == chip.mode_kon_channel) {
        chip.mode_kon[ch]      = chip.mode_kon_operator[0];
        chip.mode_kon[ch + 12] = chip.mode_kon_operator[1];
        chip.mode_kon[ch + 6]  = chip.mode_kon_operator[2];
        chip.mode_kon[ch + 18] = chip.mode_kon_operator[3];
    }

    // ChOutput (ym2612 mode, test_dac == 0)
    {
        chip.ch_read = chip.ch_lock;
        const unsigned out_ch = (c < 12) ? (ch + 1) : ch;
        if ((c & 3) == 0) {
            chip.ch_lock = chip.ch_out[out_ch];
            chip.ch_lock_l = chip.pan_l[out_ch];
            chip.ch_lock_r = chip.pan_r[out_ch];
        }
        Bit16s out;
        if ((c >> 2) == 1 && chip.dacen) {
            out = static_cast<Bit16s>(((chip.dacdata & 0x1ff) ^ 0x100) - 0x100);
        } else {
            out = chip.ch_lock;
        }
        const bool out_en = (c & 3) == 3;
        Bit16s sign = out >> 8;
        if (out >= 0) { out++; sign++; }
        chip.mol = static_cast<Bit16s>((chip.ch_lock_l && out_en ? out : sign) * 3);
        chip.mor = static_cast<Bit16s>((chip.ch_lock_r && out_en ? out : sign) * 3);
    }

    // ChGenerate
    {
        const unsigned s = slot_m6[c];
        const unsigned op = slot_op[s];
        const Bit8u conn = chip.connect[ch];
        Bit16s acc = (op == 0) ? 0 : chip.ch_acc[ch];
        const bool is_out = (op == 3) || (op == 2 && conn >= 4) || (op == 1 && conn >= 5) || (op == 0 && conn == 7);
        Bit16s add = is_out ? static_cast<Bit16s>(chip.fm_out[s] >> 5) : 0;
        Bit16s sum = clamp_ch(static_cast<Bit16s>(acc + add));
        if (op == 0) chip.ch_out[ch] = chip.ch_acc[ch];
        chip.ch_acc[ch] = sum;
    }

    // FMPrepare
    {
        const unsigned s = slot_p6[c];
        const unsigned op = slot_op[s];
        const unsigned prevs = slot_m6[c];
        const Bit8u conn = chip.connect[ch];
        Bit16s mod = 0;
        if (op == 0) {
            const Bit8u fb = chip.fb[ch];
            mod = fb ? static_cast<Bit16s>((chip.fm_op1[ch][0] + chip.fm_op1[ch][1]) >> (10 - fb)) : 0;
        } else if (op == 1) {
            Bit16s m1 = (conn <= 2) ? chip.fm_op2[ch] : 0;
            Bit16s m2 = (conn == 1 || conn == 5) ? chip.fm_op1[ch][0] : 0;
            mod = static_cast<Bit16s>((m1 + m2) >> 1);
        } else if (op == 2) {
            Bit16s m2 = (conn == 0 || (conn >= 3 && conn <= 6)) ? chip.fm_out[prevs] : 0;
            mod = static_cast<Bit16s>(m2 >> 1);
        } else {
            Bit16s m1 = (conn == 3) ? chip.fm_op2[ch] : (conn == 2 ? chip.fm_out[prevs] : 0);
            Bit16s m2 = (conn == 2 || conn == 5) ? chip.fm_op1[ch][0]
                      : (conn <= 1 || conn == 3 || conn == 4) ? chip.fm_out[prevs] : 0;
            mod = static_cast<Bit16s>((m1 + m2) >> 1);
        }
        chip.fm_mod[s] = static_cast<Bit16u>(mod);
        const unsigned prev_op = slot_op[prevs];
        if (prev_op == 0) {
            chip.fm_op1[ch][1] = chip.fm_op1[ch][0];
            chip.fm_op1[ch][0] = chip.fm_out[prevs];
        } else if (prev_op == 2) {
            chip.fm_op2[ch] = chip.fm_out[prevs];
        }
    }

    // FMGenerate
    {
        const unsigned s = slot_m5[c];
        chip.fm_out[s] = fm_calc(chip.fm_mod[s], chip.pg_phase[s], chip.eg_out[s]);
    }

    // PhaseGenerate
    {
        const unsigned s4 = slot_m4[c];
        if (chip.pg_reset[s4]) chip.pg_inc[s4] = 0;
        const unsigned s5 = slot_m5[c];
        if (chip.pg_reset[s5]) chip.pg_phase[s5] = 0;
        chip.pg_phase[s5] = (chip.pg_phase[s5] + chip.pg_inc[s5]) & 0xfffff;
    }

    // PhaseCalcIncrement
    chip.pg_inc[c] = calc_pg_inc_val(chip.pg_fnum, chip.pg_block, chip.pg_kcode,
                                     chip.lfo_pm, chip.pms[ch], chip.dt[c], chip.multi[c]);

    // EnvelopeADSR
    {
        const unsigned s = slot_m2[c];
        const Bit8u nkon = chip.eg_kon_latch[s];
        const Bit8u okon = chip.eg_kon[s];
        chip.eg_read[0] = chip.eg_read_inc;
        chip.eg_read_inc = chip.eg_inc > 0;
        chip.pg_reset[s] = (nkon && !okon) || chip.eg_ssg_pgrst_latch[s];
        const Bit8u kon_event = (nkon && !okon) || (okon && chip.eg_ssg_repeat_latch[s]);
        const Bit8u koff_event = okon && !nkon;
        Bit16s level = static_cast<Bit16s>(chip.eg_level[s]);
        Bit16s ssg_level = chip.eg_ssg_inv[s] ? static_cast<Bit16s>((512 - level) & 0x3ff) : level;
        if (koff_event) level = ssg_level;
        const Bit8u eg_off = chip.eg_ssg_enable[s] ? static_cast<Bit8u>(level >> 9)
                                                   : static_cast<Bit8u>((level & 0x3f0) == 0x3f0);
        Bit8u nextstate = chip.eg_state[s];
        Bit16s nextlevel = level;
        Bit16s inc = 0;
        if (kon_event) {
            nextstate = eg_num_attack;
            if (chip.eg_ratemax) {
                nextlevel = 0;
            } else if (chip.eg_state[s] == eg_num_attack && level != 0 && chip.eg_inc && nkon) {
                inc = static_cast<Bit16s>(static_cast<Bit32s>(static_cast<Bit32u>(~Bit32s(level)) << chip.eg_inc) >> 5);
            }
        } else {
            switch (chip.eg_state[s]) {
            case eg_num_attack:
                if (level == 0) nextstate = eg_num_decay;
                else if (chip.eg_inc && !chip.eg_ratemax && nkon)
                    inc = static_cast<Bit16s>(static_cast<Bit32s>(static_cast<Bit32u>(~Bit32s(level)) << chip.eg_inc) >> 5);
                break;
            case eg_num_decay:
                if ((level >> 4) == (chip.eg_sl[1] << 1)) nextstate = eg_num_sustain;
                else if (!eg_off && chip.eg_inc) {
                    inc = static_cast<Bit16s>(1 << (chip.eg_inc - 1));
                    if (chip.eg_ssg_enable[s]) inc <<= 2;
                }
                break;
            case eg_num_sustain:
            case eg_num_release:
                if (!eg_off && chip.eg_inc) {
                    inc = static_cast<Bit16s>(1 << (chip.eg_inc - 1));
                    if (chip.eg_ssg_enable[s]) inc <<= 2;
                }
                break;
            }
            if (!nkon) nextstate = eg_num_release;
        }
        if (chip.eg_kon_csm[s]) nextlevel |= chip.eg_tl[1] << 3;
        if (!kon_event && !chip.eg_ssg_hold_up_latch[s] && chip.eg_state[s] != eg_num_attack && eg_off) {
            nextstate = eg_num_release;
            nextlevel = 0x3ff;
        }
        nextlevel = static_cast<Bit16s>(nextlevel + inc);
        chip.eg_kon[s] = nkon;
        chip.eg_level[s] = static_cast<Bit16u>(nextlevel) & 0x3ff;
        chip.eg_state[s] = nextstate;
    }

    // EnvelopeGenerate
    {
        const unsigned s = slot_m1[c];
        Bit16u level = chip.eg_level[s];
        if (chip.eg_ssg_inv[s]) level = static_cast<Bit16u>((512 - level) & 0x3ff);
        level = static_cast<Bit16u>(level + chip.eg_lfo_am);
        if (!(chip.mode_csm && ch == 3)) level = static_cast<Bit16u>(level + (chip.eg_tl[0] << 3));
        if (level > 0x3ff) level = 0x3ff;
        chip.eg_out[s] = level;
    }

    // EnvelopeSSGEG
    {
        chip.eg_ssg_pgrst_latch[c] = 0;
        chip.eg_ssg_repeat_latch[c] = 0;
        chip.eg_ssg_hold_up_latch[c] = 0;
        const Bit8u ssg = chip.ssg_eg[c];
        if (ssg & 0x08) {
            Bit8u dir = chip.eg_ssg_dir[c];
            if (chip.eg_level[c] & 0x200) {
                if ((ssg & 0x03) == 0x00) chip.eg_ssg_pgrst_latch[c] = 1;
                if ((ssg & 0x01) == 0x00) chip.eg_ssg_repeat_latch[c] = 1;
                if ((ssg & 0x03) == 0x02) dir ^= 1;
                if ((ssg & 0x03) == 0x03) dir = 1;
            }
            if (chip.eg_kon_latch[c] && ((ssg & 0x07) == 0x05 || (ssg & 0x07) == 0x03))
                chip.eg_ssg_hold_up_latch[c] = 1;
            dir &= chip.eg_kon[c];
            chip.eg_ssg_dir[c] = dir;
            chip.eg_ssg_enable[c] = 1;
            chip.eg_ssg_inv[c] = (dir ^ ((ssg >> 2) & 1)) & chip.eg_kon[c];
        } else {
            chip.eg_ssg_dir[c] = 0;
            chip.eg_ssg_enable[c] = 0;
            chip.eg_ssg_inv[c] = 0;
        }
    }

    // EnvelopePrepare
    {
        chip.eg_inc = calc_eg_inc(chip.eg_rate, chip.eg_ksv, chip.eg_quotient,
                                  chip.eg_shift_lock, chip.eg_timer_low_lock);
        chip.eg_ratemax = calc_eg_ratemax(chip.eg_rate, chip.eg_ksv);
        Bit8u rate_sel = chip.eg_state[c];
        if ((chip.eg_kon[c] && chip.eg_ssg_repeat_latch[c]) || (!chip.eg_kon[c] && chip.eg_kon_latch[c]))
            rate_sel = eg_num_attack;
        switch (rate_sel) {
        case eg_num_attack:  chip.eg_rate = chip.ar[c]; break;
        case eg_num_decay:   chip.eg_rate = chip.dr[c]; break;
        case eg_num_sustain: chip.eg_rate = chip.sr[c]; break;
        default:             chip.eg_rate = static_cast<Bit8u>((chip.rr[c] << 1) | 1); break;
        }
        chip.eg_ksv = chip.pg_kcode >> (chip.ks[c] ^ 0x03);
        chip.eg_lfo_am = chip.am[c] ? static_cast<Bit8u>(chip.lfo_am >> eg_am_shift[chip.ams[ch]]) : 0;
        chip.eg_tl[1] = chip.eg_tl[0];
        chip.eg_tl[0] = chip.tl[c];
        chip.eg_sl[1] = chip.eg_sl[0];
        chip.eg_sl[0] = chip.sl[c];
    }

    // Prepare fnum & block for next slot
    if (chip.mode_ch3) {
        if (c == 1) { chip.pg_fnum = chip.fnum_3ch[1]; chip.pg_block = chip.block_3ch[1]; chip.pg_kcode = chip.kcode_3ch[1]; }
        else if (c == 7) { chip.pg_fnum = chip.fnum_3ch[0]; chip.pg_block = chip.block_3ch[0]; chip.pg_kcode = chip.kcode_3ch[0]; }
        else if (c == 13) { chip.pg_fnum = chip.fnum_3ch[2]; chip.pg_block = chip.block_3ch[2]; chip.pg_kcode = chip.kcode_3ch[2]; }
        else { const unsigned n = ch_next[ch]; chip.pg_fnum = chip.fnum[n]; chip.pg_block = chip.block[n]; chip.pg_kcode = chip.kcode[n]; }
    } else {
        const unsigned n = ch_next[ch];
        chip.pg_fnum = chip.fnum[n];
        chip.pg_block = chip.block[n];
        chip.pg_kcode = chip.kcode[n];
    }

    // UpdateLFO
    {
        const Bit32u lc = lfo_cycles[chip.lfo_freq];
        if ((chip.lfo_quotient & lc) == lc) {
            chip.lfo_quotient = 0;
            chip.lfo_cnt++;
        } else {
            chip.lfo_quotient += chip.lfo_inc;
        }
        chip.lfo_cnt &= chip.lfo_en;
    }

    // DoRegWrite
    if (chip.write_fm_data | chip.write_a_en | chip.write_d_en) {
        if (chip.write_fm_data) {
            Bit32u sl = slot_mod12[c];
            if (op_offset[sl] == (chip.address & 0x107)) {
                if (chip.address & 0x08) sl += 12;
                switch (chip.address & 0xf0) {
                case 0x30:
                    chip.multi[sl] = chip.data & 0x0f;
                    chip.multi[sl] = chip.multi[sl] ? static_cast<Bit8u>(chip.multi[sl] << 1) : 1;
                    chip.dt[sl] = (chip.data >> 4) & 0x07;
                    break;
                case 0x40: chip.tl[sl] = chip.data & 0x7f; break;
                case 0x50: chip.ar[sl] = chip.data & 0x1f; chip.ks[sl] = (chip.data >> 6) & 0x03; break;
                case 0x60: chip.dr[sl] = chip.data & 0x1f; chip.am[sl] = (chip.data >> 7) & 0x01; break;
                case 0x70: chip.sr[sl] = chip.data & 0x1f; break;
                case 0x80:
                    chip.rr[sl] = chip.data & 0x0f;
                    chip.sl[sl] = (chip.data >> 4) & 0x0f;
                    chip.sl[sl] |= (chip.sl[sl] + 1) & 0x10;
                    break;
                case 0x90: chip.ssg_eg[sl] = chip.data & 0x0f; break;
                default: break;
                }
            }
            if (ch_offset[ch] == (chip.address & 0x103)) {
                switch (chip.address & 0xfc) {
                case 0xa0:
                    chip.fnum[ch] = static_cast<Bit16u>((chip.data & 0xff) | ((chip.reg_a4 & 0x07) << 8));
                    chip.block[ch] = (chip.reg_a4 >> 3) & 0x07;
                    chip.kcode[ch] = static_cast<Bit8u>((chip.block[ch] << 2) | fn_note[chip.fnum[ch] >> 7]);
                    break;
                case 0xa4: chip.reg_a4 = chip.data; break;
                case 0xa8:
                    chip.fnum_3ch[ch] = static_cast<Bit16u>((chip.data & 0xff) | ((chip.reg_ac & 0x07) << 8));
                    chip.block_3ch[ch] = (chip.reg_ac >> 3) & 0x07;
                    chip.kcode_3ch[ch] = static_cast<Bit8u>((chip.block_3ch[ch] << 2) | fn_note[chip.fnum_3ch[ch] >> 7]);
                    break;
                case 0xac: chip.reg_ac = chip.data; break;
                case 0xb0:
                    chip.connect[ch] = chip.data & 0x07;
                    chip.fb[ch] = (chip.data >> 3) & 0x07;
                    break;
                case 0xb4:
                    chip.pms[ch] = chip.data & 0x07;
                    chip.ams[ch] = (chip.data >> 4) & 0x03;
                    chip.pan_l[ch] = (chip.data >> 7) & 0x01;
                    chip.pan_r[ch] = (chip.data >> 6) & 0x01;
                    break;
                default: break;
                }
            }
        }
        if (chip.write_a_en || chip.write_d_en) {
            if (chip.write_a_en) chip.write_fm_data = 0;
            if (chip.write_fm_address && chip.write_d_en) chip.write_fm_data = 1;
            if (chip.write_a_en) {
                if ((chip.write_data & 0xf0) != 0) {
                    chip.address = chip.write_data;
                    chip.write_fm_address = 1;
                } else {
                    chip.write_fm_address = 0;
                }
            }
            if (chip.write_d_en && (chip.write_data & 0x100) == 0) {
                switch (chip.write_fm_mode_a) {
                case 0x21:
                    for (int i = 0; i < 8; ++i) chip.mode_test_21[i] = (chip.write_data >> i) & 1;
                    break;
                case 0x22:
                    chip.lfo_en = ((chip.write_data >> 3) & 1) ? 0x7f : 0;
                    chip.lfo_freq = chip.write_data & 0x07;
                    break;
                case 0x24:
                    chip.timer_a_reg = static_cast<Bit16u>((chip.timer_a_reg & 0x03) | ((chip.write_data & 0xff) << 2));
                    break;
                case 0x25:
                    chip.timer_a_reg = static_cast<Bit16u>((chip.timer_a_reg & 0x3fc) | (chip.write_data & 0x03));
                    break;
                case 0x26: chip.timer_b_reg = chip.write_data & 0xff; break;
                case 0x27:
                    chip.mode_ch3 = (chip.write_data & 0xc0) >> 6;
                    chip.mode_csm = chip.mode_ch3 == 2;
                    chip.timer_a_load = chip.write_data & 1;
                    chip.timer_a_enable = (chip.write_data >> 2) & 1;
                    chip.timer_a_reset = (chip.write_data >> 4) & 1;
                    chip.timer_b_load = (chip.write_data >> 1) & 1;
                    chip.timer_b_enable = (chip.write_data >> 3) & 1;
                    chip.timer_b_reset = (chip.write_data >> 5) & 1;
                    break;
                case 0x28:
                    for (int i = 0; i < 4; ++i) chip.mode_kon_operator[i] = (chip.write_data >> (4 + i)) & 1;
                    chip.mode_kon_channel = ((chip.write_data & 3) == 3)
                        ? 0xff : static_cast<Bit8u>((chip.write_data & 3) + ((chip.write_data >> 2) & 1) * 3);
                    break;
                case 0x2a:
                    chip.dacdata = static_cast<Bit16s>((chip.dacdata & 1) | ((chip.write_data ^ 0x80) << 1));
                    break;
                case 0x2b: chip.dacen = static_cast<Bit8u>(chip.write_data >> 7); break;
                case 0x2c:
                    for (int i = 0; i < 8; ++i) chip.mode_test_2c[i] = (chip.write_data >> i) & 1;
                    chip.dacdata = static_cast<Bit16s>((chip.dacdata & 0x1fe) | chip.mode_test_2c[3]);
                    chip.eg_custom_timer = !chip.mode_test_2c[7] && chip.mode_test_2c[6];
                    break;
                default: break;
                }
            }
            if (chip.write_a_en) chip.write_fm_mode_a = chip.write_data & 0x1ff;
        }
        if (chip.write_fm_data) chip.data = static_cast<Bit8u>(chip.write_data & 0xff);
    }

    chip.cycles = slot_next[c];
    chip.channel = slot_ch[chip.cycles];
    if (chip.status_time) chip.status_time--;
}

// Per-channel FM pipeline for one complete 24-cycle scan (slots s1, s3, s2, s4).
// For ch 1..5, OP4's FMGenerate + PhaseGenerate already ran in Phase 1 (cycles 0..4)
// before eg_out[19..23] was updated. For ch 0, OP4 runs at the end (cycle 23).
inline void step_channel_scan(ym3438_t& chip, unsigned ch) {
    const unsigned s1 = ch;
    const unsigned s3 = ch + 6;
    const unsigned s2 = ch + 12;
    const unsigned s4 = ch + 18;

    // Fast skip for completely silent channels whose pipeline has drained to zero.
    if (chip.eg_out[s1] >= 0x340u && chip.eg_out[s3] >= 0x340u &&
        chip.eg_out[s2] >= 0x340u && (ch != 0 || chip.eg_out[18] >= 0x340u) &&
        (chip.fm_out[s4] | chip.fm_op1[ch][0] | chip.fm_op1[ch][1] |
         chip.fm_op2[ch] | chip.ch_acc[ch] | chip.ch_out[ch]) == 0) {
        chip.fm_mod[s1] = chip.fm_mod[s3] = chip.fm_mod[s2] = chip.fm_mod[s4] = 0;
        chip.fm_out[s1] = chip.fm_out[s3] = chip.fm_out[s2] = 0;
        chip.pg_phase[s1] = (chip.pg_phase[s1] + chip.pg_inc[s1]) & 0xfffff;
        chip.pg_phase[s3] = (chip.pg_phase[s3] + chip.pg_inc[s3]) & 0xfffff;
        chip.pg_phase[s2] = (chip.pg_phase[s2] + chip.pg_inc[s2]) & 0xfffff;
        if (ch == 0) {
            chip.fm_out[18] = 0;
            chip.pg_phase[18] = (chip.pg_phase[18] + chip.pg_inc[18]) & 0xfffff;
        }
        return;
    }

    const Bit8u conn = chip.connect[ch];
    Bit16s acc = chip.ch_acc[ch];
    Bit16s op1_0 = chip.fm_op1[ch][0];
    Bit16s op1_1 = chip.fm_op1[ch][1];
    Bit16s op2 = chip.fm_op2[ch];

    // c = ch: OP4 ChGenerate (always outputs), OP3 FMPrepare
    acc = clamp_ch(static_cast<Bit16s>(acc + (chip.fm_out[s4] >> 5)));
    Bit16s mod_s3;
    if (conn == 1) mod_s3 = static_cast<Bit16s>((op2 + op1_0) >> 1);
    else if (conn == 0 || conn == 2) mod_s3 = static_cast<Bit16s>(op2 >> 1);
    else if (conn == 5) mod_s3 = static_cast<Bit16s>(op1_0 >> 1);
    else mod_s3 = 0;
    chip.fm_mod[s3] = static_cast<Bit16u>(mod_s3);

    // c = ch + 5: OP1 FMGenerate + PhaseGenerate
    const Bit16s out1 = fm_calc(chip.fm_mod[s1], chip.pg_phase[s1], chip.eg_out[s1]);
    chip.fm_out[s1] = out1;
    chip.pg_phase[s1] = (chip.pg_phase[s1] + chip.pg_inc[s1]) & 0xfffff;

    // c = ch + 6: OP1 ChGenerate (commits ch_out), OP2 FMPrepare, update fm_op1
    chip.ch_out[ch] = acc;
    acc = (conn == 7) ? static_cast<Bit16s>(out1 >> 5) : 0;
    const Bit16s mod_s2 = (conn == 1 || conn == 2 || conn == 7) ? 0 : static_cast<Bit16s>(out1 >> 1);
    chip.fm_mod[s2] = static_cast<Bit16u>(mod_s2);
    op1_1 = op1_0;
    op1_0 = out1;
    chip.fm_op1[ch][1] = op1_1;
    chip.fm_op1[ch][0] = op1_0;

    // c = ch + 11: OP3 FMGenerate + PhaseGenerate
    const Bit16s out3 = fm_calc(static_cast<Bit16u>(mod_s3), chip.pg_phase[s3], chip.eg_out[s3]);
    chip.fm_out[s3] = out3;
    chip.pg_phase[s3] = (chip.pg_phase[s3] + chip.pg_inc[s3]) & 0xfffff;

    // c = ch + 12: OP3 ChGenerate, OP4 FMPrepare
    if (conn >= 5) acc = clamp_ch(static_cast<Bit16s>(acc + (out3 >> 5)));
    Bit16s mod_s4;
    if (conn == 2) mod_s4 = static_cast<Bit16s>((out3 + op1_0) >> 1);
    else if (conn == 3) mod_s4 = static_cast<Bit16s>((op2 + out3) >> 1);
    else if (conn == 5) mod_s4 = static_cast<Bit16s>(op1_0 >> 1);
    else if (conn <= 4) mod_s4 = static_cast<Bit16s>(out3 >> 1);
    else mod_s4 = 0;
    chip.fm_mod[s4] = static_cast<Bit16u>(mod_s4);

    // c = ch + 17: OP2 FMGenerate + PhaseGenerate
    const Bit16s out2 = fm_calc(static_cast<Bit16u>(mod_s2), chip.pg_phase[s2], chip.eg_out[s2]);
    chip.fm_out[s2] = out2;
    chip.pg_phase[s2] = (chip.pg_phase[s2] + chip.pg_inc[s2]) & 0xfffff;

    // c = ch + 18: OP2 ChGenerate, OP1 FMPrepare, update fm_op2
    if (conn >= 4) acc = clamp_ch(static_cast<Bit16s>(acc + (out2 >> 5)));
    chip.ch_acc[ch] = acc;
    const Bit8u fb = chip.fb[ch];
    chip.fm_mod[s1] = static_cast<Bit16u>(fb ? ((op1_0 + op1_1) >> (10 - fb)) : 0);
    chip.fm_op2[ch] = out2;

    // c = 23 (ch == 0 only): OP4 FMGenerate + PhaseGenerate
    if (ch == 0) {
        chip.fm_out[18] = fm_calc(static_cast<Bit16u>(mod_s4), chip.pg_phase[18], chip.eg_out[18]);
        chip.pg_phase[18] = (chip.pg_phase[18] + chip.pg_inc[18]) & 0xfffff;
    }
}

} // namespace

Stereo Fm::tick() {
    auto& [chip,held,pending,data,latch]=s;
    if (held) return {1,1};
    if (any_test_mode(chip)) {
        return tick_reference();
    }
    const unsigned slot = chip.cycles;
    const bool invert = chip.eg_kon[slot] &&
        (bool(chip.eg_ssg_dir[slot]) != ((chip.ssg_eg[slot] & 12) == 12));
    step_single_fast(chip);
    chip.eg_ssg_inv[slot] = invert;
    if (dirty_ticks) --dirty_ticks;

    if (pending >= 0) {
        // Pure DAC data writes (port 1 to register 0x2A with no address strobe
        // in flight) only touch dacdata/data/write_busy, leaving all operator
        // registers, pg_inc, key-on, and SSG-EG state intact.
        const bool pure_dac = (pending == 1) && chip.write_a == 0 && chip.write_a_en == 0 &&
                              chip.write_fm_mode_a == 0x2a && (chip.address & 0xf0) == 0x20;
        OPN2_Write(&chip, pending, data);
        pending = -1;
        if (!pure_dac) forget();
    }
    if (chip.mode_test_21[6] || chip.mode_test_2c[5])
        throw std::logic_error("Unsupported FM diagnostic mode");

    if (slot >= 18) {
        const auto n = slot - 18;
        const int shift = chip.fb[n];
        const int sum = chip.fm_op1[n][0] + chip.fm_op1[n][1];
        chip.fm_mod[n] = shift ? static_cast<Bit16u>(sum >> (10 - shift)) : 0;
    }

    const unsigned channel = ym_out_order[slot_next[slot] >> 2];
    const bool drive = (slot & 3) == 3;
    if (drive) latch = chip.ch_out[channel];
    const int value = channel == 5 && chip.dacen ? ((chip.dacdata & 511) ^ 256) - 256 : latch;
    const auto output = [&](bool pan) -> std::int16_t {
        if (drive && pan) return static_cast<std::int16_t>(value + (value >= 0));
        return value < 0 ? -1 : 1;
    };
    return {output(chip.pan_l[channel]), output(chip.pan_r[channel])};
}

bool Fm::can_fast_scan() {
    auto& [chip,held,pending,data,latch]=s;
    if (held || chip.cycles != 0 || pending >= 0) return false;
    if (dirty_ticks != 0) return false;
    if (chip.write_a | chip.write_d | chip.write_a_en | chip.write_d_en) return false;
    if (chip.mode_csm | chip.mode_kon_csm) return false;
    if (any_test_mode(chip)) return false;
    if (chip.timer_a_reset | chip.timer_a_load_latch | chip.timer_a_overflow |
        (chip.timer_a_load ^ chip.timer_a_load_lock)) return false;
    if (chip.timer_b_reset | chip.timer_b_load_latch | chip.timer_b_overflow |
        (chip.timer_b_load ^ chip.timer_b_load_lock)) return false;
    if (!steady_flags) {
        // Verify any pending 0x28 key-on channel write has latched into mode_kon,
        // and all 24 slots have settled key-on.
        if (chip.mode_kon_channel < 6) {
            const unsigned kch = chip.mode_kon_channel;
            if (chip.mode_kon[kch] != chip.mode_kon_operator[0] ||
                chip.mode_kon[kch + 12] != chip.mode_kon_operator[1] ||
                chip.mode_kon[kch + 6] != chip.mode_kon_operator[2] ||
                chip.mode_kon[kch + 18] != chip.mode_kon_operator[3])
                return false;
        }
        if (std::memcmp(chip.eg_kon, chip.mode_kon, 24) != 0) return false;
        if (std::memcmp(chip.eg_kon_latch, chip.mode_kon, 24) != 0) return false;
        // SSG-EG is followed exactly, but only where it is on. Elsewhere
        // nothing of it may remain from before a write turned it off.
        std::uint32_t on = 0;
        unsigned left = 0;
        for (unsigned i = 0; i < 24; ++i) {
            left |= chip.eg_kon_csm[i];
            if (chip.ssg_eg[i] & 8) on |= 1u << i;
            else left |= chip.pg_reset[i] | chip.eg_ssg_enable[i] | chip.eg_ssg_dir[i] | chip.eg_ssg_inv[i] |
                         chip.eg_ssg_pgrst_latch[i] | chip.eg_ssg_repeat_latch[i] | chip.eg_ssg_hold_up_latch[i];
        }
        if (left != 0) return false;
        looped = on;
        steady_flags = true;
    }
    return true;
}

void Fm::step_scan_fast(Stereo (&out)[24]) {
    auto& [chip,held,pending,data,latch]=s;
    // Save pre-scan values needed at early cycles of this scan before updates.
    const Bit16s old_ch_out_3 = chip.ch_out[3];
    const Bit16s old_ch_out_5 = chip.ch_out[5];
    const Bit16s prev_latch = latch;
    const Bit8u old_lfo_pm = chip.lfo_pm;
    const Bit8u old_eg_lfo_am_23 = chip.eg_lfo_am;
    const Bit16u old_eg_quotient = chip.eg_quotient;
    const Bit8u old_eg_inc_22 = chip.eg_inc;
    const Bit8u old_eg_ratemax_22 = chip.eg_ratemax;

    // Operators with SSG-EG whose phase restarted in the last scan have no
    // increment until their own cycle. Those of slots 20 to 23 still had it.
    const auto each = [](std::uint32_t slots, auto visit) {
        for (; slots; slots &= slots - 1) visit(unsigned(std::countr_zero(slots)));
    };
    const std::uint32_t loops = looped;
    const auto adsr = [&](unsigned s, Bit8u inc, Bit8u ratemax) {
        if (loops >> s & 1) adsr_looped(chip, s, inc, ratemax);
        else adsr_steady(chip, s, inc, ratemax);
    };

    // 1. DoIO across 24 cycles (only write_busy countdown can be active here).
    if (chip.write_busy) {
        const unsigned rem = 32u - chip.write_busy_cnt;
        if (rem > 24u) {
            chip.busy = 1;
            chip.write_busy_cnt = static_cast<Bit8u>(chip.write_busy_cnt + 24);
        } else {
            chip.busy = (rem == 24u) ? 1 : 0;
            chip.write_busy = 0;
            chip.write_busy_cnt = 0;
        }
    } else {
        chip.busy = 0;
    }

    // 2. LFO latch at cycle 0 and counter update across cycles 0..23.
    chip.lfo_pm = chip.lfo_cnt >> 2;
    chip.lfo_am = static_cast<Bit8u>(((chip.lfo_cnt & 0x40) ? (chip.lfo_cnt & 0x3f) : (chip.lfo_cnt ^ 0x3f)) << 1);
    {
        const Bit32u lc = lfo_cycles[chip.lfo_freq];
        if ((chip.lfo_quotient & lc) == lc) {
            chip.lfo_quotient = 1;
            chip.lfo_cnt = static_cast<Bit8u>((chip.lfo_cnt + 1) & chip.lfo_en);
        } else {
            chip.lfo_quotient++;
            chip.lfo_cnt &= chip.lfo_en;
        }
        chip.lfo_inc = 1;
    }

    // 3. Phase 1: Cycle 0 updates eg_out[23] before FMGenerate(23) runs at cycle 4,
    // while OP4 slots 19..22 run FMGenerate at cycles 0..3 with old eg_out[19..22].
    // All five slots 19..23 advance pg_phase with the previous scan's pg_inc.
    eg_gen_steady(chip, 23, old_eg_lfo_am_23);
    for (unsigned s = 19; s < 24; ++s) {
        chip.fm_out[s] = fm_calc(chip.fm_mod[s], chip.pg_phase[s], chip.eg_out[s]);
        chip.pg_phase[s] = (chip.pg_phase[s] + chip.pg_inc[s]) & 0xfffff;
    }

    // 4. Refresh pg_inc only if invalidated by a write or if lfo_pm changed.
    if (!pg_inc_valid) {
        for (unsigned s = 0; s < 24; ++s) {
            Bit16u fn; Bit8u blk, kc;
            slot_freq(chip, s, fn, blk, kc);
            chip.pg_inc[s] = calc_pg_inc_val(fn, blk, kc, chip.lfo_pm,
                                             chip.pms[slot_ch[s]], chip.dt[s], chip.multi[s]);
        }
        pg_inc_valid = true;
    } else {
        std::uint32_t stale = 0;
        if (chip.lfo_pm != old_lfo_pm)
            for (unsigned ch = 0; ch < 6; ++ch) if (chip.pms[ch]) stale |= 0x41041u << ch;
        each(loops & 0xfffffu, [&](unsigned s) { if (chip.pg_reset[s]) stale |= 1u << s; });
        each(stale, [&](unsigned s) {
            Bit16u fn; Bit8u blk, kc;
            slot_freq(chip, s, fn, blk, kc);
            chip.pg_inc[s] = calc_pg_inc_val(fn, blk, kc, chip.lfo_pm,
                                             chip.pms[slot_ch[s]], chip.dt[s], chip.multi[s]);
        });
    }

    // 5. Envelope timer & ADSR + EnvelopeGenerate for all 24 slots.
    if (((chip.eg_timer >> 11) & 1u) & chip.eg_cycle_stop) {
        chip.eg_shift = 11;
        chip.eg_cycle_stop = 0;
    }
    const Bit8u eg_inc_23 = calc_eg_inc(chip.eg_rate, chip.eg_ksv, old_eg_quotient,
                                        chip.eg_shift_lock, chip.eg_timer_low_lock);
    const Bit8u eg_ratemax_23 = calc_eg_ratemax(chip.eg_rate, chip.eg_ksv);

    if (old_eg_quotient == 2) {
        chip.eg_shift_lock = chip.eg_cycle_stop ? 0 : static_cast<Bit8u>(chip.eg_shift + 1);
        chip.eg_timer_low_lock = static_cast<Bit8u>(chip.eg_timer & 0x03);
    }
    const Bit16u new_q = (old_eg_quotient + 1 == 3) ? 0 : static_cast<Bit16u>(old_eg_quotient + 1);
    chip.eg_quotient = new_q;
    chip.eg_timer_inc |= static_cast<Bit8u>(new_q >> 1);
    // Cycle 1 timer increment; cycle 13 overwrites eg_shift/eg_cycle_stop before next lock.
    chip.eg_timer = static_cast<Bit16u>(chip.eg_timer + chip.eg_timer_inc);
    chip.eg_timer_inc = static_cast<Bit8u>(chip.eg_timer >> 12);
    chip.eg_timer &= 0xfff;
    // Cycle 13 timer increment; cycles 13..23 find lowest set bit among bits 0..10.
    chip.eg_timer = static_cast<Bit16u>(chip.eg_timer + chip.eg_timer_inc);
    chip.eg_timer_inc = static_cast<Bit8u>(chip.eg_timer >> 12);
    chip.eg_timer &= 0xfff;
    const Bit16u low11 = chip.eg_timer & 0x7ff;
    if (low11) {
        chip.eg_shift = static_cast<Bit8u>(std::countr_zero(low11));
        chip.eg_cycle_stop = 0;
    } else {
        chip.eg_shift = 0;
        chip.eg_cycle_stop = 1;
    }
    chip.eg_cycle = 10;

    // Precompute per-channel LFO AM shift contribution once for this scan.
    Bit8u ch_am[6];
    for (unsigned ch = 0; ch < 6; ++ch)
        ch_am[ch] = static_cast<Bit8u>(chip.lfo_am >> eg_am_shift[chip.ams[ch]]);

    // Cycle 0: ADSR(22) (Generate(23) already ran before Phase 1 above)
    adsr(22, old_eg_inc_22, old_eg_ratemax_22);

    // Cycle 1: ADSR(23), Generate(0)
    adsr(23, eg_inc_23, eg_ratemax_23);
    // Phase 1 has read these phases. Now restart the ones that asked for it.
    each(loops & 0xf80000u, [&](unsigned s) { if (chip.pg_reset[s]) chip.pg_phase[s] = 0; });
    if (loops & 1) loop_control(chip, 0);
    eg_gen_steady(chip, 0, chip.am[0] ? ch_am[0] : 0);

    // Cycles 2..23: ADSR(0..21) and Generate(1..22)
    if (new_q != 2) {
        // 2 out of 3 scans: eg_inc is 0 for all slots 0..22.
        for (unsigned s = 0; s < 22; ++s) {
            if (loops >> s & 1) {
                const Bit8u ksv = static_cast<Bit8u>(slot_kcode(chip, s) >> (chip.ks[s] ^ 3));
                adsr_looped(chip, s, 0, calc_eg_ratemax(slot_eg_rate(chip, s), ksv));
            } else {
                adsr_zero_inc(chip, s);
            }
            const unsigned g = s + 1;
            if (loops >> g & 1) loop_control(chip, g);
            eg_gen_steady(chip, g, chip.am[g] ? ch_am[slot_ch[g]] : 0);
        }
        chip.eg_read[0] = 0;
        chip.eg_read_inc = 0;
        chip.eg_inc = 0;
        chip.eg_ratemax = calc_eg_ratemax(slot_eg_rate(chip, 22),
                                          static_cast<Bit8u>(slot_kcode(chip, 22) >> (chip.ks[22] ^ 3)));
    } else {
        const bool ch3_special = chip.mode_ch3 != 0;
        Bit8u inc_20 = 0, inc_21 = 0;
        for (unsigned s = 0; s < 22; ++s) {
            if (s >= 20 || (loops >> s & 1) || chip.eg_state[s] != eg_num_release || chip.eg_level[s] != 0x3ff || chip.eg_kon[s]) {
                const Bit8u er = slot_eg_rate(chip, s);
                const Bit8u kc = ch3_special ? slot_kcode(chip, s) : chip.kcode[slot_ch[s]];
                const Bit8u ksv = static_cast<Bit8u>(kc >> (chip.ks[s] ^ 3));
                const Bit8u inc = calc_eg_inc(er, ksv, 2, chip.eg_shift_lock, chip.eg_timer_low_lock);
                const Bit8u rmax = calc_eg_ratemax(er, ksv);
                if (s == 20) inc_20 = inc;
                else if (s == 21) inc_21 = inc;
                adsr(s, inc, rmax);
            }
            const unsigned g = s + 1;
            if (loops >> g & 1) loop_control(chip, g);
            eg_gen_steady(chip, g, chip.am[g] ? ch_am[slot_ch[g]] : 0);
        }
        chip.eg_read[0] = inc_20 > 0;
        chip.eg_read_inc = inc_21 > 0;
        const Bit8u er22 = slot_eg_rate(chip, 22);
        const Bit8u ksv22 = static_cast<Bit8u>(slot_kcode(chip, 22) >> (chip.ks[22] ^ 3));
        chip.eg_inc = calc_eg_inc(er22, ksv22, 2, chip.eg_shift_lock, chip.eg_timer_low_lock);
        chip.eg_ratemax = calc_eg_ratemax(er22, ksv22);
    }

    // End-of-scan (cycle 23) EnvelopePrepare pipeline registers for slot 23.
    if (loops >> 23 & 1) loop_control(chip, 23);
    chip.eg_rate = slot_eg_rate(chip, 23);
    chip.eg_ksv = static_cast<Bit8u>(slot_kcode(chip, 23) >> (chip.ks[23] ^ 3));
    chip.eg_lfo_am = chip.am[23] ? ch_am[5] : 0;
    chip.eg_tl[1] = chip.tl[22];
    chip.eg_tl[0] = chip.tl[23];
    chip.eg_sl[1] = chip.sl[22];
    chip.eg_sl[0] = chip.sl[23];

    // 6. Per-channel FM + Phase + Channel generation (all 6 channels independent).
    // A phase that restarts was last read before it, and has no increment.
    each(loops & 0xfffffu, [&](unsigned s) { if (chip.pg_reset[s]) chip.pg_inc[s] = 0; });
    for (unsigned ch = 0; ch < 6; ++ch) step_channel_scan(chip, ch);
    each(loops & 0x7ffffu, [&](unsigned s) { if (chip.pg_reset[s]) chip.pg_phase[s] = 0; });

    // 7. Timers A and B (settled fast path).
    if (chip.timer_a_load_lock) {
        const Bit16u t = static_cast<Bit16u>(chip.timer_a_cnt + 1);
        if (t >= 1024) {
            chip.timer_a_overflow_flag |= chip.timer_a_enable;
            chip.timer_a_cnt = chip.timer_a_reg & 0x3ff;
        } else {
            chip.timer_a_cnt = t;
        }
    }
    chip.timer_b_subcnt = (chip.timer_b_subcnt + 1) & 0x0f;
    if (chip.timer_b_subcnt == 0 && chip.timer_b_load_lock) {
        const Bit16u t = static_cast<Bit16u>(chip.timer_b_cnt + 1);
        if (t >= 256) {
            chip.timer_b_overflow_flag |= chip.timer_b_enable;
            chip.timer_b_cnt = chip.timer_b_reg & 0xff;
        } else {
            chip.timer_b_cnt = t;
        }
    }

    // 8. End-of-scan housekeeping: status_time, read shift regs, ChOutput (channel 2).
    chip.status_time = chip.status_time > 24 ? chip.status_time - 24 : 0;
    chip.pg_read = 0;
    chip.eg_read[1] = 0;
    chip.pg_fnum = chip.fnum[0];
    chip.pg_block = chip.block[0];
    chip.pg_kcode = chip.kcode[0];
    chip.ch_lock = chip.ch_out[2];
    chip.ch_lock_l = chip.pan_l[2];
    chip.ch_lock_r = chip.pan_r[2];
    chip.ch_read = chip.ch_lock;
    {
        Bit16s out2 = chip.ch_lock;
        Bit16s sign2 = out2 >> 8;
        if (out2 >= 0) { out2++; sign2++; }
        chip.mol = static_cast<Bit16s>((chip.ch_lock_l ? out2 : sign2) * 3);
        chip.mor = static_cast<Bit16s>((chip.ch_lock_r ? out2 : sign2) * 3);
    }

    // 9. Emit all 24 discrete YM2612 Stereo samples for this scan.
    auto fill = [](int val, bool pl, bool pr, Stereo& drive_out, Stereo& sign_out) {
        const std::int16_t s = val < 0 ? -1 : 1;
        const std::int16_t d = static_cast<std::int16_t>(val + (val >= 0));
        drive_out = { pl ? d : s, pr ? d : s };
        sign_out  = { s, s };
    };
    {
        const std::int16_t s = prev_latch < 0 ? -1 : 1;
        out[0] = out[1] = out[2] = { s, s };
    }
    {
        const int v = chip.dacen ? ((chip.dacdata & 511) ^ 256) - 256 : old_ch_out_5;
        Stereo d, s;
        fill(v, chip.pan_l[5], chip.pan_r[5], d, s);
        out[3] = d; out[4] = out[5] = out[6] = s;
    }
    {
        Stereo d, s;
        fill(old_ch_out_3, chip.pan_l[3], chip.pan_r[3], d, s);
        out[7] = d; out[8] = out[9] = out[10] = s;
    }
    {
        Stereo d, s;
        fill(chip.ch_out[0], chip.pan_l[0], chip.pan_r[0], d, s);
        out[11] = d; out[12] = out[13] = out[14] = s;
    }
    {
        Stereo d, s;
        fill(chip.ch_out[4], chip.pan_l[4], chip.pan_r[4], d, s);
        out[15] = d; out[16] = out[17] = out[18] = s;
    }
    {
        Stereo d, s;
        fill(chip.ch_out[2], chip.pan_l[2], chip.pan_r[2], d, s);
        out[19] = d; out[20] = out[21] = out[22] = s;
    }
    {
        latch = chip.ch_out[1];
        Stereo d, s;
        fill(latch, chip.pan_l[1], chip.pan_r[1], d, s);
        out[23] = d;
    }
}

} // namespace psii
#endif
