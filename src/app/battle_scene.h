// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/cartridge.h"
#include "console/machine.h"
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace psii::app {

// One figure cut out of a battle picture. Zero is empty. The colors are
// those of that picture, so the game's own fades and flashes keep working.
struct Cutout {
    int w{},h{};
    std::vector<std::uint8_t> ink;
    std::vector<std::uint32_t> color;
    std::uint64_t shape{},look{};       // equal when ink, or ink and color, match
    int left{},top{},right{},bottom{};  // the drawn part. right and bottom excluded
    int area{},crown{};                 // crown: where the topmost pixel is
    std::array<float,3> tint{};         // average color, 0 to 1
    float peak{};                       // its brightest channel anywhere
};
using Picture=std::shared_ptr<const Cutout>;

struct Figure {
    enum Kind { Member, Enemy, Effect } kind{};
    unsigned slot{},place{},type{},state{};
    unsigned target{};                  // member 0 to 7, enemy 8 and up
    unsigned depth{};                   // the game's own order. Low is in front
    int x{},y{};
    unsigned hit{};                     // counts down from 48 after a blow
    bool shown{},acting{},marked{};     // marked: about to be the target
    Picture picture;
};

// A finished battle frame taken apart.
struct BattlePicture {
    unsigned formation{};
    float revealed=1;                   // share of the enemies already on screen
    std::vector<Figure> figures;        // back to front
    std::array<std::uint32_t,320*224> ground{},interface{}; // zero is empty
    std::uint32_t backdrop{},grid{};
};

// Reads a finished frame. It takes a constant state and keeps copies, so
// it cannot influence the game.
class BattleReader {
public:
    static constexpr unsigned first=0xe000,bytes=4096;
    using Records=std::array<std::uint8_t,bytes>;
    // The figures on screen come from the records of the update before.
    void observe(const ConsoleState&);
    void reset() {count=0;revealing=true;cache.clear();}
    const Records* records() const {return count>1?&kept[1]:nullptr;}
    // Never guess. Anything unfamiliar stays with the original picture.
    static bool recognizes(const ConsoleState&);
    // The tests bring figures of their own in place of a cartridge.
    template<class Source> bool read(const ConsoleState&,const Source&,BattlePicture&);
private:
    std::array<Records,2> kept{};
    unsigned count{};
    bool revealing=true;
    std::vector<Picture> cache;
    Picture keep(Cutout&&,const Video&);
};

// Put the parts back together. With the interface this is the original
// screen again, which is how the reader is checked.
void flatten(const BattlePicture&,std::span<std::uint32_t,320*224>,bool interface=true);

} // namespace psii::app
