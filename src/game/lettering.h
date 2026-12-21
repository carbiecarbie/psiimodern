// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/cartridge.h"
#include <map>

namespace psii::pt {
using Text=std::u32string;
using View=std::u32string_view;
using Pixels=std::span<std::uint32_t,320*224>;
using Pattern=std::array<unsigned char,32>;
Pattern unpack_pattern(const Cartridge&,unsigned& at);
struct Page {
    std::vector<Text> lines;
    unsigned characters{};
    // Rows starting a deliberate break, independent of soft wrapping.
    std::vector<unsigned> breaks{};
};

// All Latin shapes are decoded from the player's cartridge. A glyph
// carries its advance and ink separately so a space can have no ink.
class Lettering {
    struct Glyph {
        std::array<unsigned,16> mask{};
        unsigned advance{};
        void trim();
    };
    std::map<char32_t,Glyph> letters;
public:
    explicit Lettering(const Cartridge&);
    bool supports(char32_t c) const {return letters.contains(c);}
    unsigned width(View) const;
    void print(Pixels,int x,int y,View,std::uint32_t ink,unsigned limit=0) const;
    std::vector<Page> wrap(View,unsigned width,unsigned rows) const;
};
} // namespace psii::pt
