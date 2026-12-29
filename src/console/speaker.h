// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/sound.h"

namespace psii {

// Device presentation only. The mixer still integrates the original pins
// independently and decides when each 48 kHz sample is due.
class Speaker {
    friend struct SpeakerProof;
    static constexpr unsigned slots=24, taps=64, phases=1024;
    static constexpr Time scan_ticks=slots*fm_step;
    // Each half tick is exactly 320 units on the common clock.
    static constexpr Time scale=150;
    static constexpr Time units=Mixer::rate/scale;
    static constexpr Time scan=scan_ticks*units, period=Mixer::frequency/scale;
    static_assert(Mixer::rate%scale==0 && Mixer::frequency%scale==0 &&
                  period>scan && period<2*scan && scan%phases==0);

    struct alignas(16) Pair { double left{},right{}; };
    using Row=std::array<double,taps>;
    struct alignas(16) Filter {
        std::array<Row,phases+1> rows;
        std::array<Row,phases> diff;
        double decay;
        Filter();
    };
    static const Filter& filter();

    // Mirrored ring, newest complete scan first. A speed cut copies the
    // ring, fractional clock, held areas and DC estimate as a single value.
    std::array<Pair,2*taps> history{};
    const Filter* bank{};
    unsigned head{},slot{},zero_run{};
    Time phase{},psg_start{};
    std::int64_t left{},right{},area{};
    Pair dc{};
    bool partial{},primed{};
    void append(Pair);
public:
    Speaker(const Mixer&,const Timeline&);
    void psg_edge(Time at,std::int16_t held) {
        area+=static_cast<std::int64_t>(at-psg_start)*held;
        psg_start=at;
    }
    // Called after emitting any sample due through this edge and before
    // replacing the pin values that were held up to the edge.
    void fm_edge(Time at,const Mixer& pins) {
        left+=pins.fm.left-1;
        right+=pins.fm.right-1;
        if(++slot!=slots) return;
        psg_edge(at,pins.psg);
        if(!partial) {
            constexpr double gain=320.0/slots;
            const double mono=double(area)/scan_ticks;
            append({left*gain+mono,right*gain+mono});
        }
        partial=false;
        slot=0;
        left=right=area=0;
    }
    unsigned current_slot() const { return slot; }
    // Batched equivalent of consecutive fm_edge() calls completing the current
    // 24-slot scan at at_wrap (adding exact integer FM sums before append).
    void fm_scan_finish(Time at_wrap,std::int64_t add_l,std::int64_t add_r,std::int16_t psg) {
        left+=add_l;
        right+=add_r;
        psg_edge(at_wrap,psg);
        if(!partial) {
            constexpr double gain=320.0/slots;
            const double mono=double(area)/scan_ticks;
            append({left*gain+mono,right*gain+mono});
        }
        partial=false;
        slot=0;
        left=right=area=0;
    }
    void fm_scan_post(std::int64_t post_l,std::int64_t post_r,unsigned end_slot) {
        left=post_l;
        right=post_r;
        slot=end_slot;
    }
    Stereo sample();
    Stereo sample_scalar();
};

} // namespace psii
