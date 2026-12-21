// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/timebase.h"
#include <ym3438.h>
#include <array>
#include <cstdint>

namespace psii {

struct Stereo {
    std::int16_t left{}, right{};
    bool operator==(const Stereo&) const = default;
};

// The core contains no pointers. A copy includes the synthesizer pipeline,
// bus synchronizer, output latch and divider phase.
class Fm {
    ym3438_t chip{};
    bool held{true};
    int pending{-1};
    std::uint8_t data{};
    std::int16_t latch{};
public:
    Fm();
    void reset(bool asserted);
    void write(unsigned port, std::uint8_t value);
    std::uint8_t read(unsigned port);
    bool busy() const { return chip.write_busy; }
    bool operator==(const Fm&) const;
    Stereo tick();
};

// Based on PSModern's Psg. State is local and writes are strobes at console
// time. One tick here is already divided by 16 from the sound CPU clock.
struct Psg {
    std::uint8_t latch{};
    std::array<std::uint8_t,4> attenuation{15,15,15,15};
    std::array<std::uint16_t,3> period{};
    std::array<std::uint16_t,4> timer{};
    std::array<bool,4> phase{};
    // No divider load until the first noise write.
    unsigned noise{8};
    std::uint16_t shift{};
    bool output{};
    void write(std::uint8_t value);
    std::int16_t tick();
    bool operator==(const Psg&) const = default;
};

// Box integration in exact fractions of the destination sample. A change
// at time T first affects the interval starting at T. No host clock here.
struct Mixer {
    static constexpr Time rate = 48000;
    static constexpr Time frequency = 53693175*2;
    Time last{}, phase{};
    std::int64_t left{}, right{};
    Stereo fm{1,1};
    std::int16_t psg{};
    bool operator==(const Mixer&) const = default;

    template<class Sink>
    void advance(Time end, Sink&& emit) {
        if (end < last || end-last > never/rate) [[unlikely]]
            throw std::logic_error("Bad mixer deadline");
        Time remaining=(end-last)*rate;
        last=end;
        if (remaining<frequency-phase) [[likely]] {
            const auto width=static_cast<std::int64_t>(remaining);
            left += width*((fm.left-1)*320+psg);
            right += width*((fm.right-1)*320+psg);
            phase+=remaining;
            return;
        }
        while (remaining) {
            const auto part=std::min(remaining,frequency-phase);
            const auto width=static_cast<std::int64_t>(part);
            left += width*((fm.left-1)*320+psg);
            right += width*((fm.right-1)*320+psg);
            phase+=part;
            remaining-=part;
            if (phase==frequency) {
                auto convert=[](std::int64_t sum) {
                    auto v=sum/static_cast<std::int64_t>(frequency);
                    return static_cast<std::int16_t>(std::clamp<std::int64_t>(v,-32768,32767));
                };
                const Stereo sample{convert(left),convert(right)};
                phase=left=right=0;
                emit(sample);
            }
        }
    }
};

} // namespace psii
