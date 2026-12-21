// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/cartridge.h"
#include "game/options.h"

namespace psii {
struct Replay {
    struct Change {unsigned frame;std::uint8_t buttons;};
    struct Selection {unsigned frame;Options value;};
    std::vector<Change> changes;
    std::vector<Selection> selections;
    unsigned limit{};
    static Image initial(const std::filesystem::path&);
    static Replay load(const std::filesystem::path&,const Image&,std::string_view rom);
    std::uint8_t at(unsigned frame) const;
    Options options_at(unsigned frame) const;
    bool original() const {
        return selections.empty() || (selections.size()==1 && selections.front().value==Options{});
    }
};
} // namespace psii
