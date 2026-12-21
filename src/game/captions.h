// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/lettering.h"

namespace psii {
struct ConsoleState;
namespace pt {
struct Book;
struct Noun;

// The console keeps its panel geometry, cursors, digits and pictures.
// Only the new edition has these presentation-time word replacements.
class Captions {
    struct Frame;
    struct Panel {unsigned number,x,y,cols,rows,plane;};
    struct Cycle {
        const Noun* current{};
        unsigned start{},last{};
        unsigned elapsed(const Noun&,unsigned frame);
    };
    std::array<Panel,117> panels{};
    using Index=std::map<std::string,unsigned,std::less<>>;
    Index items,places,techniques,jobs;
    std::array<Cycle,8> cycles{};
    std::array<std::vector<Page>,8> profiles;
    std::array<unsigned,8> shown_pages{};
    std::vector<std::uint32_t> original;
    using Inset=std::array<unsigned char,80*80>;
    std::array<Inset,2> legends{};
    void diagrams(const Cartridge&,const Book&);
    void diagram(Pixels,unsigned index,unsigned x,unsigned y) const;
public:
    Captions(const Cartridge&,const Book&,const Lettering&);
    void reset() {cycles={};shown_pages={};}
    const Page* profile(unsigned index) const {
        if(index>=profiles.size() || shown_pages[index]>=profiles[index].size()) return nullptr;
        return &profiles[index][shown_pages[index]];
    }
    void paint(const ConsoleState&,Pixels,std::uint32_t ink,std::uint32_t paper,
               const Lettering&,const Book&);
};
} // namespace pt
} // namespace psii
