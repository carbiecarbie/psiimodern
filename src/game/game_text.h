// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/edition.h"
#include "game/reading.h"
#include <memory>

namespace psii {
class Machine;

// The board always references the same cartridge. A prepared edition
// can be held separately until its profile write succeeds.
class GameText {
    Cartridge active;
    std::array<Bytes,3> inactive;
    using Tile=std::array<std::uint8_t,32>;
    Tile english{},portuguese{};
    Edition selected=Edition::Original;
    std::unique_ptr<pt::Reader> reader;
    static Tile glyph(const Bytes&);
    const Bytes& original() const;
    const Bytes& prepared(Edition) const;
public:
    explicit GameText(Cartridge rom):active(std::move(rom)) {}
    GameText(const GameText&)=delete;
    const Cartridge& cartridge() const {return active;}
    Edition edition() const {return selected;}
    static void validate(Edition,const std::filesystem::path&);
    void prepare(Edition,const std::filesystem::path&);
    void prepare_book(pt::Book);
    void start(Edition);
    void switch_field(Machine&,Edition);
    const pt::Reader* translation() const {
        return selected==Edition::NewPortuguese?reader.get():nullptr;
    }
    void before(Machine&);
    void paint(const Machine&,pt::Pixels,std::uint32_t ink,std::uint32_t paper) const;
};
} // namespace psii
