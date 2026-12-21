// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <bit>
#include <cstdint>

// Private local stream. Versioned separately from v3, always in half master
// ticks. Every S/F carries the vector, then sorted changed 128-byte pages
// relative to the preceding image (zero before S), terminated by no_page.
// Preserve local bus order, full 320-pixel stride and native palette words.
namespace reference {
using Byte = std::uint8_t;
using Word = std::uint16_t;
using U32 = std::uint32_t;
using U64 = std::uint64_t;
static_assert(std::endian::native == std::endian::little);
constexpr std::array<char, 8> magic{'P','S','I','I','F',2,0,0};
struct Row {
    U64 time;
    U32 tag, pc, a, b, c, d;
};
static_assert(sizeof(Row) == 32);
using Vector = std::array<U32,48>;
constexpr unsigned wram=0, zram=65536, vram=zram+8192, cram=vram+65536,
    vsram=cram+128, registers=vsram+80, save=registers+24, sat=save+8192,
    picture=sat+320, pixels=320*224, size=picture+pixels*2, page=128;
constexpr Word no_page=0xffff;
using Memory = std::array<Byte, (size+page-1)/page*page>;
} // namespace reference
