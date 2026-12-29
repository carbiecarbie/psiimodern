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
struct FmState {
    ym3438_t chip{};
    bool held{true};
    int pending{-1};
    std::uint8_t data{};
    std::int16_t latch{};
};
class Fm {
    FmState s;
    // What the fast path knows about the state above. Never part of it.
    std::uint8_t dirty_ticks{24};
    bool pg_inc_valid{};
    bool steady_flags{};
    std::uint32_t looped{};         // operators whose envelope repeats (SSG-EG)
    void forget() {
        dirty_ticks=24;
        pg_inc_valid=steady_flags=false;
    }
public:
    Fm();
    void reset(bool asserted);
    void write(unsigned port, std::uint8_t value);
    std::uint8_t read(unsigned port);
    bool busy() const { return s.chip.write_busy; }
    const FmState& state() const { return s; }
    bool operator==(const Fm&) const;
    Stereo tick();
    Stereo tick_reference();
    bool can_fast_scan();
    void step_scan_fast(Stereo (&out)[24]);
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
    inline std::int16_t tick() {
        // Same integer gain and measured attenuation table as the offline
        // PSG reference. Sample the low bit going out of the shift register.
        static constexpr std::int16_t levels[16]{
            2340,1859,1476,1173,931,740,587,469,370,294,234,185,147,117,93,0
        };
        int mix=0;
        if (!timer[0] || !--timer[0]) { phase[0]=!phase[0]; timer[0]=period[0]; }
        if (phase[0]) mix+=levels[attenuation[0]];
        if (!timer[1] || !--timer[1]) { phase[1]=!phase[1]; timer[1]=period[1]; }
        if (phase[1]) mix+=levels[attenuation[1]];
        if (!timer[2] || !--timer[2]) { phase[2]=!phase[2]; timer[2]=period[2]; }
        if (phase[2]) mix+=levels[attenuation[2]];
        if (!timer[3] || !--timer[3]) {
            phase[3]=!phase[3];
            const unsigned rate=noise&3;
            timer[3]=noise==8 ? 0 : rate==3 ? period[2] : 16u<<rate;
            if (phase[3]) {
                output=shift&1;
                const auto bit=output ^ ((noise&4)!=0 && (shift&8)!=0);
                shift=(shift>>1)|(bit<<15);
            }
        }
        if (output) mix+=levels[attenuation[3]];
        return static_cast<std::int16_t>(mix);
    }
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
    void advance_step(Time end, Sink&& emit) {
        // Precondition: end >= last and end - last <= psg_step (guaranteed
        // inside SoundWorker::synth_impl for monotonic FM/PSG edges).
        Time remaining=(end-last)*rate;
        last=end;
        const std::int64_t lval=(fm.left-1)*320+psg;
        const std::int64_t rval=(fm.right-1)*320+psg;
        if (remaining<frequency-phase) [[likely]] {
            const auto width=static_cast<std::int64_t>(remaining);
            left += width*lval;
            right += width*rval;
            phase+=remaining;
            return;
        }
        const auto part=frequency-phase;
        const auto w1=static_cast<std::int64_t>(part);
        left += w1*lval;
        right += w1*rval;
        auto convert=[](std::int64_t sum) {
            auto v=sum/static_cast<std::int64_t>(frequency);
            return static_cast<std::int16_t>(std::clamp<std::int64_t>(v,-32768,32767));
        };
        const Stereo sample{convert(left),convert(right)};
        remaining-=part;
        const auto w2=static_cast<std::int64_t>(remaining);
        phase=remaining;
        left=w2*lval;
        right=w2*rval;
        emit(sample);
    }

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
