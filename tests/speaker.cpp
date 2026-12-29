// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/speaker.h"
#include "check.h"
#include <cmath>
#include <numbers>
#include <numeric>
#include <random>
#include <vector>

namespace psii {
struct SpeakerProof {
    static constexpr Time scan=24*84*320, period=715909;
    static constexpr double tau=2*std::numbers::pi;
    static void table() {
        const auto& rows=Speaker::filter().rows;
        CHECK(rows.size()==1025);
        for(const auto& row:rows)
            CHECK(std::abs(std::accumulate(row.begin(),row.end(),0.0)-1)<1e-12);
    }
    // Drive one pin for one slot per scan, then three sign slots. No
    // music. A held DAC code used to produce a 5,267 Hz whistle here.
    static void held() {
        Mixer pins;
        Speaker s(pins,{});
        unsigned n=0;
        bool varying=false;
        Stereo previous{};
        for(Time at=84;n<24000+scan;at+=84) {
            pins.advance(at,[&](Stereo raw) {
                auto value=s.sample();
                ++n;
                CHECK(s.phase==n*period%scan);
                if(n>24000) {
                    CHECK(value==Stereo{});
                    varying|=raw!=previous;
                }
                previous=raw;
            });
            s.fm_edge(at,pins);
            const unsigned i=(at/84)%24;
            pins.fm=at<100*2016?Stereo{1,1}:
                    i==1?Stereo{-128,255}:i>=2 && i<=4?Stereo{-1,1}:Stereo{1,1};
        }
        CHECK(varying && std::gcd(scan,period)==1);
    }
    // Feed native scan samples. Fit a sine and cosine over one second
    // after settling, leaving quantization noise and any spurious lines.
    static void tone(double hz) {
        Speaker s({},{});
        constexpr double level=12000;
        double x=0,y=0,energy=0;
        Time end=scan;
        for(Time n=1;n<=72000;++n) {
            while(end<n*period) {
                s.append({level*std::sin(tau*hz*end/(320*Mixer::frequency)),0});
                end+=scan;
            }
            const auto v=s.sample();
            CHECK(v.right==0);
            if(n<=24000) continue;
            const double angle=tau*hz*n/48000;
            x+=v.left*std::sin(angle);
            y+=v.left*std::cos(angle);
            energy+=double(v.left)*v.left;
        }
        const double amplitude=2*std::hypot(x,y)/48000;
        if(hz>=24000) {
            CHECK(std::sqrt(2*energy/48000)<level*0.000316);
        } else {
            CHECK(std::abs(20*std::log10(amplitude/level))<0.1);
            if(hz==5267) {
                CHECK(energy/48000-amplitude*amplitude/2<1);
                // The clock delay is 32 scans, including at phase wrap.
                CHECK(std::abs(x/24000-level*std::cos(tau*hz*32*2016/Mixer::frequency))<30);
            }
        }
    }
    static void edges() {
        Mixer pins;
        Speaker s(pins,{});
        CHECK(s.sample()==Stereo{});
        for(unsigned i=1;i<=24;++i) {
            if(i==6) {
                s.psg_edge(480,0);
                pins.psg=2100;
            }
            if(i==18) {
                s.psg_edge(1440,pins.psg);
                pins.psg=0;
            }
            pins.fm=i==11?Stereo{25,-23}:Stereo{1,1};
            s.fm_edge(i*84,pins);
        }
        // 960 half ticks of a mono tone plus one panned FM impulse.
        auto v=s.history[s.head];
        CHECK(v.left==1320 && v.right==680);
        CHECK(s.sample()==Stereo{});
        for(unsigned i=0;i<33;++i) s.append({100000,-100000});
        CHECK((s.sample()==Stereo{32767,-32768}));
    }
    // A split may emit just before a scan closes, or exactly at the
    // closing tick. A fresh presentation clock must also align late in
    // a session without multiplying a large absolute time by 48,000.
    static void split(Time n) {
        const Time deadline=n*period;
        const Time edge=((deadline+scan-1)/scan)*(scan/320);
        const Time flush=(deadline+319)/320;
        CHECK(edge-84<flush && flush<=edge);
        const Time start=edge-80*2016;
        Mixer pins;
        pins.last=start;
        pins.phase=(start%Mixer::frequency)*Mixer::rate%Mixer::frequency;
        Speaker initial(pins,Timeline{.fm=start+84});
        CHECK(initial.phase==(start*320-pins.phase/150)%scan);
        auto render=[&](bool cut) {
            auto mixer=pins;
            auto s=initial;
            std::vector<Stereo> result;
            auto mix=[&](Time at) {
                mixer.advance(at,[&](Stereo) {
                    const auto v=s.sample();
                    if(at==edge || at==flush) {
                        CHECK(s.phase==deadline%scan);
                        CHECK(s.history[s.head].left==double(79*320));
                    }
                    result.push_back(v);
                });
            };
            for(Time at=start+84;at<=edge+6000;at+=84) {
                if(cut && at==edge) mix(flush);
                mix(at);
                s.fm_edge(at,mixer);
                mixer.fm.left=std::int16_t(2+(at-start)/2016);
            }
            CHECK(result.size()>70 && result.back().left!=0);
            return result;
        };
        CHECK(render(true)==render(false));
        const Time stamp=never-9374;
        pins.last=stamp;
        pins.phase=(stamp%Mixer::frequency)*Mixer::rate%Mixer::frequency;
        Speaker late(pins,Timeline{.fm=stamp-stamp%84+84});
        const Time count=stamp/Mixer::frequency*Mixer::rate+
                         (stamp%Mixer::frequency)*Mixer::rate/Mixer::frequency;
        CHECK(late.phase==(count%scan)*period%scan);
    }
    // Randomized bit-exact differential test: SIMD Speaker::sample() vs scalar.
    static void simd_differential() {
        std::mt19937 rng(0x5ea8e201u);
        Speaker a({},{}), b({},{});
        for(unsigned n=0;n<4000;++n) {
            // Mix silence bursts (testing zero_run fast path) and random stereo signals.
            const bool quiet=(n>=500 && n<700) || (n>=2000 && n<2200);
            const unsigned appends=(rng()%3);
            for(unsigned k=0;k<appends;++k) {
                const Speaker::Pair v=quiet ? Speaker::Pair{0.0,0.0}
                    : Speaker::Pair{double(int(rng()%65536)-32768), double(int(rng()%65536)-32768)};
                a.append(v);
                b.append(v);
            }
            CHECK(a.sample()==b.sample_scalar());
            CHECK(a.phase==b.phase && a.dc.left==b.dc.left && a.dc.right==b.dc.right);
        }
    }
};
void speaker_cases() {
    SpeakerProof::table();
    SpeakerProof::held();
    for(auto hz:{100,5267,12000,18000,24000,25000}) SpeakerProof::tone(hz);
    SpeakerProof::edges();
    SpeakerProof::split(645120+9);
    SpeakerProof::split(645120);
    SpeakerProof::simd_differential();
}
} // namespace psii
