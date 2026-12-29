// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "timebase.h"

namespace psii {

// Deadlines in VCLK units, relative to the controlled dispatch origin.
// The cartridge refresh window belongs to the arbiter. The VDP has a
// separate work-RAM timer. See the two independent /DTACK sweeps.
struct Refresh {
    Time cart_due{128};
    Time work_due{112};
    bool operator==(const Refresh&) const = default;

    unsigned wait(Time vclk, std::uint32_t address) {
        unsigned cart=0;
        if (vclk>=cart_due) {
            auto age=(vclk-cart_due)%128;
            cart_due=vclk-age+128;
            // An access outside cartridge space consumes the window
            // without holding the 68000.
            if (address<0x800000 && age<=17) cart=age==17 ? 1 : 2;
        }
        if (address<0xe00000 || vclk<work_due) return cart;
        const Time diff=vclk-work_due;
        const Time age=diff<133 ? diff : diff%133;
        if (age<15) {
            // Demand refresh overlaps this access. The next early
            // window follows the actual strobe, not the previous deadline.
            work_due=vclk+116;
            return 3;
        }
        // With no request the refresh runs autonomously. Only its
        // remaining hold time can delay an arriving CPU transfer.
        work_due=vclk-age+133;
        return age<20 ? unsigned(20-age) : 0;
    }
};

// The VDP drives the lower ten data pins on a status read. The others
// see the bus latch. This function does not perform an extra CPU fetch.
constexpr std::uint16_t video_status(std::uint16_t status, std::uint16_t latch) {
    return (latch & 0xfc00u) | (status & 0x03ffu);
}

} // namespace psii
