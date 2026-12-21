// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace psii {
struct Options {
    // Stable values for existing settings. F2 inserts quarter after off.
    static constexpr unsigned off=0, normal=1, half=2, twice=3, quarter=4;
    unsigned encounters=normal, experience=1, meseta=1;
    // Half-pixel units per movement update. held is transient host input.
    unsigned walking=2;
    bool run=false, held=false;
    static constexpr unsigned original=0, entry=1, fast=2;
    unsigned battle=original;
    bool reduce_flashes=false; // Display preference supplied by the host.
    constexpr unsigned speed() const { return run && held ? 4 : walking; }
    bool operator==(const Options&) const = default;
    constexpr bool valid() const {
        auto multiplier=[](unsigned n){ return n==1 || n==2 || n==4; };
        return battle<=fast && walking>=2 && walking<=4 &&
               encounters<=quarter && multiplier(experience) && multiplier(meseta);
    }
};
} // namespace psii
