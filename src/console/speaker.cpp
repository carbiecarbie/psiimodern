// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/speaker.h"
#include <cmath>
#include <numbers>
#if defined(__aarch64__)
#include <arm_neon.h>
#elif defined(__SSE2__)
#include <emmintrin.h>
#endif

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
    // Precompute adjacent row differences (identical IEEE-754 double to b[i]-a[i]).
    for(unsigned p=0;p<phases;++p)
        for(unsigned i=0;i<taps;++i)
            diff[p][i]=rows[p+1][i]-rows[p][i];
}

const Speaker::Filter& Speaker::filter() {
    static const Filter bank;
    return bank;
}

Speaker::Speaker(const Mixer& mixer,const Timeline& clock):bank(&filter()) {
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
    const bool is_zero=(v.left==0.0 && v.right==0.0);
    if(!primed) {
        history.fill(v);
        dc=v;
        primed=true;
        zero_run=is_zero?taps:0;
    } else {
        zero_run=is_zero?std::min(zero_run+1,taps):0;
    }
    head=(head+taps-1)%taps;
    history[head]=history[head+taps]=v;
}

Stereo Speaker::sample_scalar() {
    phase+=period-scan;
    if(phase>=scan) phase-=scan;
    if(!primed) return {};
    constexpr unsigned step=scan/phases;
    const auto age=unsigned(phase?phase:scan);
    const auto row=(age-1)/step;
    const double fraction=double(age-row*step)/step;
    const auto& f=*bank;
    const auto& a=f.rows[row];
    const auto& b=f.rows[row+1];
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
        else mean+=(1-f.decay)*delta;
        const double out=0.5*(1+f.decay)*delta;
        return static_cast<std::int16_t>(std::round(std::clamp(out,-32768.0,32767.0)));
    };
    return {convert(sum.left,dc.left),convert(sum.right,dc.right)};
}

Stereo Speaker::sample() {
    phase+=period-scan;
    if(phase>=scan) phase-=scan;
    if(!primed) return {};
    // When all 64 taps and both DC estimators are exact 0.0, every product is
    // 0.0 and the DC filter output is identically Stereo{0, 0}.
    if(zero_run>=taps && dc.left==0.0 && dc.right==0.0) return {};
    constexpr unsigned step=scan/phases;
    const auto age=unsigned(phase?phase:scan);
    const auto row=(age-1)/step;
    const double fraction=double(age-row*step)/step;
    const auto& f=*bank;
    const double* const a=f.rows[row].data();
    const double* const d=f.diff[row].data();
    const Pair* const h=&history[head];
    Pair sum{};
    // Strict sequential accumulation (i = 0..63, no FMA, no reassociation):
    // SIMD processes {left, right} together and two weights at a time,
    // staying 100% IEEE-754 bit-identical to sample_scalar().
#if defined(__aarch64__)
    const float64x2_t vf=vdupq_n_f64(fraction);
    float64x2_t acc=vdupq_n_f64(0.0);
    for(unsigned i=0;i<taps;i+=2) {
        const float64x2_t w=vaddq_f64(vld1q_f64(a+i),vmulq_f64(vf,vld1q_f64(d+i)));
        const float64x2_t v0=vld1q_f64(&h[i].left);
        const float64x2_t v1=vld1q_f64(&h[i+1].left);
        acc=vaddq_f64(acc,vmulq_laneq_f64(v0,w,0));
        acc=vaddq_f64(acc,vmulq_laneq_f64(v1,w,1));
    }
    vst1q_f64(&sum.left,acc);
#elif defined(__SSE2__)
    const __m128d vf=_mm_set1_pd(fraction);
    __m128d acc=_mm_setzero_pd();
    for(unsigned i=0;i<taps;i+=2) {
        const __m128d w=_mm_add_pd(_mm_loadu_pd(a+i),_mm_mul_pd(vf,_mm_loadu_pd(d+i)));
        const __m128d w0=_mm_unpacklo_pd(w,w);
        const __m128d w1=_mm_unpackhi_pd(w,w);
        const __m128d v0=_mm_load_pd(&h[i].left);
        const __m128d v1=_mm_load_pd(&h[i+1].left);
        acc=_mm_add_pd(acc,_mm_mul_pd(w0,v0));
        acc=_mm_add_pd(acc,_mm_mul_pd(w1,v1));
    }
    _mm_store_pd(&sum.left,acc);
#else
    for(unsigned i=0;i<taps;++i) {
        const double weight=a[i]+fraction*d[i];
        sum.left+=weight*h[i].left;
        sum.right+=weight*h[i].right;
    }
#endif
    auto convert=[&](double input,double& mean) {
        const double delta=input-mean;
        // A long silence must not leave a subnormal tail in the worker.
        if(std::abs(delta)<1e-9) mean=input;
        else mean+=(1-f.decay)*delta;
        const double out=0.5*(1+f.decay)*delta;
        return static_cast<std::int16_t>(std::round(std::clamp(out,-32768.0,32767.0)));
    };
    return {convert(sum.left,dc.left),convert(sum.right,dc.right)};
}

} // namespace psii
