// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace psii {

// Time is in half master ticks. A half T-state on the sound CPU is 15 of these.
using Time = std::uint64_t;
inline constexpr Time never = std::numeric_limits<Time>::max();
inline constexpr Time m68k_cycle = 14;
inline constexpr Time z80_edge = 15;
inline constexpr Time fm_step = 84;
inline constexpr Time psg_step = 480;
inline constexpr Time ntsc_line = 3420 * 2;
inline constexpr Time steady_frame = 262 * ntsc_line;

constexpr Time later(Time time, Time delta) {
    if (delta >= never - time) throw std::overflow_error("Console time overflow");
    return time + delta;
}

// Latched vertical request. In the NMOS unmask/NOP sweep the last pin edge
// that changes the stacked PC precedes Moira's POLL_IPL by four VCLKs.
// Only the first assertion starts that delay. The line stays up until IACK.
struct VerticalRequest {
    Time visible{never};
    bool operator==(const VerticalRequest&) const = default;
    void raise(Time at) {
        if (visible==never) visible=later(at,4*m68k_cycle);
    }
    void clear() { visible=never; }
    std::uint8_t level(Time now) const { return now>=visible ? 6 : 0; }
};

// The console answers CPU-space acknowledge with VPA. The M68000's
// peripheral clock repeats after ten VCLKs. Subtract the clocks already
// included in the CPU's exception sequence. Phase zero is our fixture's
// first post-reset dispatch. Check all ten offsets in the pin test.
constexpr unsigned autovector_wait(Time at) {
    return 6 + (10 - (at/m68k_cycle)%10)%10;
}

// A device advertises its next externally observable event. All deadlines are
// absolute. Host pacing and calls to advance do not restart any divider.
// The 68000 synchronizes this clock before completing its own bus operation.
struct Timeline {
    Time now{};
    Time video{never};
    Time input{never};
    Time fm{fm_step};
    Time psg{psg_step};
    Time z80{z80_edge};
    bool operator==(const Timeline&) const = default;

    template<class Devices>
    void advance(Time end, Devices& devices) {
        if (end < now || end == never) throw std::logic_error("Invalid time interval");
        for (;;) {
            // Dispatch every video phase separately, including one tied
            // with an input. Recheck deadlines after each callback.
            if (video <= z80 && video <= end && video <= fm && video <= psg && video <= input) [[likely]] {
                if (video < now) throw std::logic_error("Late device event");
                now = video;
                video = devices.video_event(now);
                if (video <= now) throw std::logic_error("Video failed to advance");
                continue;
            }
            const Time next = std::min(std::min(input, psg), std::min(fm, z80));
            if (next > end) break;
            if (next < now) throw std::logic_error("Late device event");
            now = next;
            // Capture the old picture before a new controller state can be read.
            // Sound edges latch earlier writes before simultaneous CPU strobes.
            if (input == now) {
                input = devices.input_event(now);
                if (input <= now) throw std::logic_error("Input failed to advance");
            }
            if (fm == now) {
                fm = later(now, fm_step);
                devices.fm_event(now);
            }
            if (psg == now) {
                psg = later(now, psg_step);
                devices.psg_event(now);
            }
            if (z80 == now) {
                z80 = later(now, z80_edge);
                devices.z80_event(now);
            }
        }
        now = end;
    }
};

} // namespace psii
