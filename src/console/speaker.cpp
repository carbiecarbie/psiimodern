// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/speaker.h"
#include <cmath>
#include <numbers>

namespace psii {

Speaker::Filter::Filter() {
    constexpr double pi=std::numbers::pi;
    constexpr double cutoff=2.0*21000*scan_ticks/Mixer::frequency;
    decay=std::exp(-2*pi*10/Mixer::rate);
    for(unsigned p=0;p<=phases;++p) {
        // Read T minus 32 scans. The newest usable scan ended strictly
        // before T, so the fractional age ranges from just over 0 to 1.
        auto& row=rows[p];
        double total=0;
        for(unsigned i=0;i<taps;++i) {
            const double x=double(i)-taps/2+double(p)/phases;
            const double a=2*pi*x/taps;
            const double window=0.42+0.5*std::cos(a)+0.08*std::cos(2*a);
            const double sinc=x==0?cutoff:std::sin(pi*cutoff*x)/(pi*x);
            total+=row[i]=window*sinc;
        }
        // Identical DC gain at every phase prevents a held drum level
        // from becoming a tone at the difference between the two clocks.
        for(auto& v:row) v/=total;
    }
}

const Speaker::Filter& Speaker::filter() {
    static const Filter bank;
    return bank;
}

Speaker::Speaker(const Mixer& mixer,const Timeline& clock) {
    (void)filter(); // Build the immutable table before starting the worker.
    // The previous sample ended this far into a scan. Use the unspent
    // mixer fraction, even when the last flush was between FM edges.
    phase=((mixer.last%scan_ticks)*units+2*scan-mixer.phase/scale)%scan;
    slot=unsigned((clock.fm/fm_step-1)%slots);
    psg_start=mixer.last;
    // A diagnostic restore has no device history. Discard an incomplete
    // first scan rather than combining it with an invented prefix.
    partial=slot!=0 || mixer.last%scan_ticks!=0;
}

void Speaker::append(Pair v) {
    if(!primed) {
        history.fill(v);
        dc=v;
        primed=true;
    }
    head=(head+taps-1)%taps;
    history[head]=history[head+taps]=v;
}

Stereo Speaker::sample() {
    phase+=period-scan;
    if(phase>=scan) phase-=scan;
    if(!primed) return {};
    constexpr unsigned step=scan/phases;
    const auto age=unsigned(phase?phase:scan);
    const auto row=(age-1)/step;
    const double fraction=double(age-row*step)/step;
    const auto& bank=filter();
    auto& a=bank.rows[row];
    auto& b=bank.rows[row+1];
    Pair sum{};
    for(unsigned i=0;i<taps;++i) {
        const double weight=a[i]+fraction*(b[i]-a[i]);
        const auto& v=history[head+i];
        sum.left+=weight*v.left;
        sum.right+=weight*v.right;
    }
    auto convert=[&](double input,double& mean) {
        const double delta=input-mean;
        // A long silence must not leave a subnormal tail in the worker.
        if(std::abs(delta)<1e-9) mean=input;
        else mean+=(1-bank.decay)*delta;
        const double out=0.5*(1+bank.decay)*delta;
        return static_cast<std::int16_t>(std::round(std::clamp(out,-32768.0,32767.0)));
    };
    return {convert(sum.left,dc.left),convert(sum.right,dc.right)};
}

} // namespace psii
