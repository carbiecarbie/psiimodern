// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/machine.h"
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace psii::app {

// A small rectangle in space, colored by a piece of the drawn map. Places
// are in pixels of the original picture, counted from the prepared region:
// x to the right, y to the south along the ground and z up. Something of
// height z shows z pixels higher in the picture, as the artists drew it.
struct Plate {
    enum Side:std::uint8_t { Ground,Front,Top,West,East,Slope };
    std::int16_t x,y,z,u,v;
    std::array<std::int8_t,3> a,b;      // the two edges
    std::array<std::int8_t,2> du,dv;    // the same edges on the drawn map
    Side side;
    std::uint8_t shade;                 // 255 full light
    std::int8_t twist{};                // how much higher the far corner is than both edges put it
    std::uint8_t spare{};
    bool operator==(const Plate&) const = default;
};
static_assert(sizeof(Plate)==24);

// A person, a chest or anything else made of sprites. It stands upright
// with its feet at the lower edge.
struct Standing {
    int x{},y{},w{},h{};                // place on screen, before any depth
    std::vector<std::uint8_t> ink;
    bool leader{},high{};
};

// A finished exploration frame taken apart. Every drawn point is an entry
// of the palette, so fades and color cycling need no new geometry.
struct FieldPicture {
    // The part of the map kept ready around the screen, in whole blocks.
    static constexpr int width=448,height=384,margin=48,above=64;
    static constexpr std::uint8_t high=64,hole=64;
    // What the second plane shows. In towns and in the world it is the ground.
    enum Cover { None,Pipes,Haze,Under,Ground };
    // How far things lean and how they are lit depends on their scale.
    enum Scale { Indoors,Town,Cave,Raised,World };
    unsigned area{};
    int x{},y{};                        // the screen's corner inside the region
    std::uint64_t shape{},cover_shape{};// equal while the parts below match
    std::vector<std::uint8_t> drawn,ground,raised; // whole, below the plates and for them
    std::vector<Plate> plates;
    std::array<std::uint8_t,512*256> cover{};
    Cover kind{};
    Scale scale{};
    int cover_x{},cover_y{};
    std::vector<Standing> figures;      // front to back, as the console lists them
    std::array<std::uint32_t,64> palette{};
    std::uint32_t backdrop{};
    std::array<std::uint32_t,320*224> interface{}; // zero is empty
    bool liquid{},lamps{};              // the region has a pool to sink, its set has small lamps
};

// Reads a finished frame. It takes a constant state and keeps copies, so
// it cannot influence the game.
class FieldReader {
public:
    // Never guess. Anything unfamiliar stays with the original picture.
    bool read(const ConsoleState&,FieldPicture&);
    void reset() {*this=FieldReader{};}
    // Areas whose heights are known.
    static bool prepared(unsigned area);
    // How many cells of the last screen differed from the loaded map.
    unsigned differences() const {return different;}
private:
    std::array<std::uint16_t,2048> second{}; // the front plane without windows
    unsigned second_area=~0u,different{};
};

// Put the parts back together. This is the original screen again, which is
// how the reader is checked.
void flatten(const FieldPicture&,std::span<std::uint32_t,320*224>,bool interface=true);

// One of everything, to get the drawing code ready before play needs it.
FieldPicture field_rehearsal();

} // namespace psii::app
