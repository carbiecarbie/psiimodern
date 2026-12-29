// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/sound_bus.h"
#include "game/drum_registry.h"
#include "check.h"
#include <iostream>
#include <random>
#include <vector>

using namespace psii;
namespace psii { void speaker_cases(); }

namespace {
struct Fixture {
    SoundBus sound{.native=false};
    std::vector<Stereo> mixed;
    std::vector<SoundAccess> transfers;
    std::vector<Stereo> native;
    Timeline time;

    void advance(Time t) { time.advance(t,*this); mix(); }
    void mix() { sound.mixer.advance(time.now,[&](Stereo sample){ mixed.push_back(sample); }); }
    void fm_event(Time) {
        mix();
        native.push_back(sound.mixer.fm=sound.fm.tick());
    }
    void psg_event(Time) {
        mix();
        sound.mixer.psg=sound.psg.tick();
    }
    void z80_event(Time) {
        sound.edge([&](SoundAccess op){ transfers.push_back(op); });
    }
    Time video_event(Time) { throw std::logic_error("Unexpected video event"); }
    Time input_event(Time) { throw std::logic_error("Unexpected input event"); }

    void start(int key) {
        advance(600);
        sound.control(0xa11100,true);
        sound.control(0xa11200,true);
        advance(1800);
        CHECK(sound.pins.grant);
        sound.transfer({0x101,static_cast<std::uint8_t>(key),true,true});
        sound.transfer({0x4000,43,true,true});
        advance(2300);
        sound.transfer({0x4001,128,true,true});
        advance(5700);
        sound.transfer({0x4000,42,true,true});
        sound.psg.write(0x83);
        sound.psg.write(0x90);
        advance(6200);
        sound.transfer({0x4001,static_cast<std::uint8_t>(key),true,true});
    }
    void finish() {
        advance(6500);
        CHECK(sound.transfer({0x4000,0,false,true})==128);
        advance(10000);
        CHECK(sound.transfer({0x4000,0,false,true})==0);
        sound.control(0xa11100,false);
        advance(15488);
        CHECK(!sound.pins.grant && !transfers.empty());
    }
    void compare(const Fixture& other) const {
        CHECK(time==other.time && sound.ram==other.sound.ram && sound.pins==other.sound.pins);
        CHECK(sound.psg==other.sound.psg && sound.mixer==other.sound.mixer);
        CHECK(mixed==other.mixed && transfers==other.transfers && native==other.native);
    }
};
void mixer_limit() {
    // The product fits in Time, but adding the partial sample would wrap.
    Mixer mixer;
    mixer.advance(1,[](Stereo){ CHECK(false); });
    struct FirstSample {};
    try {
        mixer.advance(1+never/Mixer::rate,[](Stereo){ throw FirstSample{}; });
    } catch(const FirstSample&) {
        CHECK(mixer.phase==0);
        return;
    }
    throw std::logic_error("Mixer skipped the first sample");
}

void tones() {
    Psg chip;
    CHECK(chip.tick()==0);
    chip.write(0x84);
    chip.write(0x21);
    CHECK(chip.period[0]==532);
    chip.write(0x90);
    CHECK(chip.tick()==0 && chip.timer[0]==532);
    for(unsigned i=1;i<532;i++) CHECK(chip.tick()==0);
    CHECK(chip.tick()==2340);
    chip.write(0x9f);
    chip.write(0xe0);
    chip.write(0xf0);
    CHECK(chip.shift==0x8000);
    for(unsigned n=0;n<520 && chip.shift!=1;++n) CHECK(chip.tick()==0);
    CHECK(chip.shift==1);
    for(unsigned i=1;i<32;i++) CHECK(chip.tick()==0);
    CHECK(chip.tick()==2340 && chip.shift==0x8000);
    chip.write(0xe2);
    CHECK(chip.noise==2 && chip.shift==0x8000);
    CHECK(Psg{}.tick()==0);
}

// A write taken by a reference step changes what the fast scan knew before it.
void fm_mixed_steps() {
    Fm ref, fast;
    ref.reset(false);
    fast.reset(false);
    unsigned scans = 0;
    const auto both = [&](unsigned n) {
        for (unsigned i = 0; i < n; ++i) CHECK(fast.tick_reference() == ref.tick_reference());
    };
    const auto scan = [&] {
        Stereo out[24];
        if (fast.can_fast_scan()) {fast.step_scan_fast(out);++scans;}
        else for (auto& sample : out) sample = fast.tick();
        for (const auto& sample : out) CHECK(sample == ref.tick_reference());
        CHECK(fast == ref);
    };
    for (unsigned key : {0x10u, 0x00u, 0xf5u}) {
        for (unsigned i = 0; i < 4; ++i) scan();
        const unsigned before = scans;
        CHECK(before);
        ref.write(0, 0x28);
        fast.write(0, 0x28);
        both(4);
        ref.write(1, std::uint8_t(key));
        fast.write(1, std::uint8_t(key));
        both(20);
        for (unsigned i = 0; i < 4; ++i) scan();
        CHECK(scans > before);
    }
}

// Randomized differential verification of the fast FM path (both single-cycle
// and 24-cycle scan) against the pinned Nuked-OPN2 reference across all modes:
// all 8 algorithms, feedback, detune/multi, LFO AM/PM, Timers A/B, Ch3 special
// and CSM modes, SSG-EG, dense DAC writes, busy overlaps, status reads & reset.
void fm_differential() {
    std::mt19937 rng(0x2612faceu);
    auto pick = [&](unsigned n) { return rng() % n; };

    Fm ref, fast;
    ref.reset(false);
    fast.reset(false);

    unsigned fast_scans = 0;
    unsigned single_ticks = 0;
    auto step = [&](unsigned ticks) {
        unsigned left = ticks;
        while (left > 0) {
            if (left >= 24 && fast.can_fast_scan()) {
                Stereo out[24];
                fast.step_scan_fast(out);
                for (unsigned i = 0; i < 24; ++i) {
                    const Stereo expected = ref.tick_reference();
                    CHECK(out[i] == expected);
                }
                CHECK(fast == ref);
                ++fast_scans;
                left -= 24;
            } else {
                const Stereo expected = ref.tick_reference();
                const Stereo actual = fast.tick();
                CHECK(actual == expected);
                CHECK(fast == ref);
                ++single_ticks;
                --left;
            }
        }
    };

    auto write_pair = [&](unsigned bank, std::uint8_t reg, std::uint8_t val, unsigned gap_a, unsigned gap_d) {
        const unsigned p_addr = bank ? 2u : 0u;
        const unsigned p_data = bank ? 3u : 1u;
        ref.write(p_addr, reg);
        fast.write(p_addr, reg);
        step(gap_a);
        ref.write(p_data, val);
        fast.write(p_data, val);
        step(gap_d);
    };

    // Phase 1: Configure all 6 channels across algorithms 0..7, enable LFO & timers,
    // exercise steady scans, LFO updates, timer overflows, and dense pure DAC writes.
    write_pair(0, 0x22, 0x0f, 4, 8); // LFO enabled, fastest rate
    write_pair(0, 0x24, 0xf8, 4, 8); // Timer A high (short overflow period)
    write_pair(0, 0x25, 0x03, 4, 8);
    write_pair(0, 0x26, 0xfc, 4, 8); // Timer B (short overflow period)
    write_pair(0, 0x27, 0x3f, 4, 8); // Load/enable/reset Timers A & B
    for (unsigned ch = 0; ch < 6; ++ch) {
        const unsigned bank = ch >= 3 ? 1u : 0u;
        const unsigned c = ch % 3;
        write_pair(bank, static_cast<std::uint8_t>(0xb0 + c), static_cast<std::uint8_t>((ch % 8) | ((ch + 2) << 3)), 3, 6);
        write_pair(bank, static_cast<std::uint8_t>(0xb4 + c), static_cast<std::uint8_t>(0xc0 | ((ch & 3) << 4) | (ch & 7)), 3, 6);
        write_pair(bank, static_cast<std::uint8_t>(0xa4 + c), static_cast<std::uint8_t>(0x18 + ch), 3, 6);
        write_pair(bank, static_cast<std::uint8_t>(0xa0 + c), static_cast<std::uint8_t>(0x55 + ch * 17), 3, 6);
        for (unsigned op = 0; op < 4; ++op) {
            const std::uint8_t off = static_cast<std::uint8_t>(op * 4 + c);
            write_pair(bank, static_cast<std::uint8_t>(0x30 + off), static_cast<std::uint8_t>((ch << 4) | (op + 1)), 2, 4);
            write_pair(bank, static_cast<std::uint8_t>(0x40 + off), static_cast<std::uint8_t>(op * 6), 2, 4);
            write_pair(bank, static_cast<std::uint8_t>(0x50 + off), static_cast<std::uint8_t>((op << 6) | 0x1f), 2, 4);
            write_pair(bank, static_cast<std::uint8_t>(0x60 + off), static_cast<std::uint8_t>(0x80 | (10 + op)), 2, 4);
            write_pair(bank, static_cast<std::uint8_t>(0x70 + off), static_cast<std::uint8_t>(4 + op), 2, 4);
            write_pair(bank, static_cast<std::uint8_t>(0x80 + off), static_cast<std::uint8_t>((op << 4) | 0x07), 2, 4);
        }
        const std::uint8_t ch_code = static_cast<std::uint8_t>(c + (bank ? 4u : 0u));
        write_pair(0, 0x28, static_cast<std::uint8_t>(0xf0 | ch_code), 3, 6);
    }
    step(4000);

    // Dense pure DAC writes interleaved with fast scans (drum pattern).
    write_pair(0, 0x2b, 0x80, 4, 8);
    ref.write(0, 0x2a);
    fast.write(0, 0x2a);
    step(6);
    for (unsigned i = 0; i < 80; ++i) {
        const std::uint8_t pcm = static_cast<std::uint8_t>(pick(256));
        ref.write(1, pcm);
        fast.write(1, pcm);
        step(25 + pick(80));
        if ((i & 7) == 0) CHECK(fast.read(0) == ref.read(0));
    }

    // Phase 2: Randomized fuzzing across ~250,000 cycles covering every register,
    // SSG-EG on/off, Ch3 special mode, CSM, LFO toggle, key-on/off, silent drain,
    // overlapping busy writes, status reads, and resets.
    for (unsigned iter = 0; iter < 1500; ++iter) {
        const unsigned action = pick(100);
        if (action < 2) {
            ref.reset(true); fast.reset(true);
            step(1 + pick(10));
            ref.reset(false); fast.reset(false);
            step(1 + pick(60));
        } else if (action < 10) {
            CHECK(fast.read(0) == ref.read(0));
            step(1 + pick(40));
        } else if (action < 35) {
            // Pure operator or channel register write
            const unsigned bank = pick(2);
            static constexpr std::uint8_t bases[]{0x30,0x40,0x50,0x60,0x70,0x80,0x90,0xa0,0xa4,0xa8,0xac,0xb0,0xb4};
            const std::uint8_t base = bases[pick(13)];
            const std::uint8_t reg = static_cast<std::uint8_t>(base + (base >= 0xa0 ? pick(3) : (pick(4) * 4 + pick(3))));
            // Keep SSG-EG mostly off so steady fast scans are heavily exercised,
            // while still testing active SSG-EG frequently.
            std::uint8_t val = static_cast<std::uint8_t>(pick(256));
            if (base == 0x90 && pick(4) != 0) val &= 0x07;
            write_pair(bank, reg, val, 1 + pick(8), 1 + pick(12));
        } else if (action < 55) {
            // Mode registers (0x22, 0x24..0x28, 0x2a, 0x2b) — avoid diagnostic 0x21/0x2c
            static constexpr std::uint8_t modes[]{0x22,0x24,0x25,0x26,0x27,0x28,0x2a,0x2b};
            const std::uint8_t reg = modes[pick(8)];
            std::uint8_t val = static_cast<std::uint8_t>(pick(256));
            if (reg == 0x27 && pick(3) != 0) val &= 0x7f; // mix normal, Ch3 special, and CSM
            write_pair(0, reg, val, 1 + pick(8), 1 + pick(12));
        } else if (action < 70) {
            // Rapid port writes including overlapping busy
            const unsigned port = pick(4);
            const std::uint8_t val = static_cast<std::uint8_t>(pick(256));
            if ((port & 1) == 0 && (val == 0x21 || val == 0x2c)) continue;
            ref.write(port, val);
            fast.write(port, val);
            step(1 + pick(35));
        } else {
            // Long steady span to exercise fast 24-cycle scans & silent drain
            step(48 + pick(400));
        }
    }
    CHECK(fast_scans > 2000 && single_ticks > 2000);

    // Phase 3: SSG-EG in every mode and every slot, as the game's own music
    // leaves it. Long notes and releases must stay on the fast path.
    ref.reset(true); fast.reset(true);
    step(2);
    ref.reset(false); fast.reset(false);
    fast_scans = single_ticks = 0;
    write_pair(0, 0x22, 0x0b, 4, 30);
    for (unsigned round = 0; round < 60; ++round) {
        for (unsigned i = 0; i < 24; ++i) {
            const unsigned bank = i & 1, at = (i >> 1) % 3 + (i >> 1) / 3 * 4;
            const auto put = [&](unsigned base, unsigned val) {
                write_pair(bank, static_cast<std::uint8_t>(base + at), static_cast<std::uint8_t>(val), 24, 32);
            };
            if (round && pick(3)) continue;
            put(0x90, pick(4) ? 8 | pick(8) : pick(8));
            put(0x50, pick(4) << 6 | (pick(2) ? 31 : 12 + pick(20)));
            put(0x60, pick(2) << 7 | (8 + pick(24)));
            put(0x70, pick(32));
            put(0x80, pick(256));
            put(0x30, pick(256));
            put(0x40, pick(40));
        }
        for (unsigned ch = 0; ch < 6; ++ch) {
            write_pair(ch / 3, static_cast<std::uint8_t>(0xb4 + ch % 3), static_cast<std::uint8_t>(pick(256)), 24, 32);
            write_pair(ch / 3, static_cast<std::uint8_t>(0xa4 + ch % 3), static_cast<std::uint8_t>(pick(64)), 24, 32);
            write_pair(ch / 3, static_cast<std::uint8_t>(0xa0 + ch % 3), static_cast<std::uint8_t>(pick(256)), 24, 32);
            write_pair(0, 0x28, static_cast<std::uint8_t>(pick(16) << 4 | (ch + ch / 3)), 24, 32);
        }
        if (round % 8 == 3) write_pair(0, 0x27, 0x40, 24, 32); // separate notes in channel 3
        if (round % 8 == 6) write_pair(0, 0x27, 0x00, 24, 32);
        for (unsigned i = 0; i < 12; ++i) step(200 + pick(1200)); // also ends between scans
    }
    CHECK(fast_scans > 10000 && fast_scans * 24 > single_ticks);
}

// Randomized differential test comparing Drums::step_block (with direct RAM
// and O(1) idle/DJNZ loop batching) against single-edge Drums::edge() across
// random command triggers, delay counts, request/reset pulses and chunk sizes.
void drums_differential() {
    std::mt19937 rng(0xd00b1e77u);
    std::array<std::uint8_t,8192> ram_ref{}, ram_fast{};
    // The engine knows each step by its place and never by its instruction
    // byte, so those are noise here. Only operands matter: destinations come
    // from the registry, ports from the board, and the rest is made up.
    constexpr unsigned command=0x1e40,flag=0x1e51,rate_at=0x1e62,stack=0x1ff0,choices=7;
    for(unsigned a=0;a<drumSites.size();++a) ram_ref[a]=static_cast<std::uint8_t>(rng());
    auto word=[&](unsigned at,unsigned value) {
        ram_ref[at+1]=static_cast<std::uint8_t>(value);
        ram_ref[at+2]=static_cast<std::uint8_t>(value>>8);
    };
    for(unsigned at=0;at<drumSites.size();++at) {
        const auto& site=drumSites[at];
        if(site.flow==Flow::Next || site.flow==Flow::Return) continue;
        if(site.size==3) word(at,site.target);
        else ram_ref[at+1]=static_cast<std::uint8_t>(site.target-at-2);
    }
    word(0x02,stack);
    for(unsigned at:{0x12u,0x26u}) word(at,flag);
    for(unsigned at:{0x16u,0x19u}) word(at,0x4000);
    word(0x22,0x4001);
    for(unsigned at:{0x68u,0xf2u,0x10au}) word(at,command);
    for(unsigned at:{0xeeu,0xf5u}) word(at,rate_at);
    for(unsigned i=0;i<=choices;++i) {
        word(0x99+11*i,0x200+4*i);  // first sample
        word(0x9c+11*i,3+i);        // how many
    }
    for(unsigned a=0x200;a<0x240;++a) ram_ref[a]=static_cast<std::uint8_t>(rng());
    ram_fast=ram_ref;

    Drums ref, fast;
    bool grant_ref=false, grant_fast=false;
    std::uint64_t fm_writes_ref=0, fm_writes_fast=0;
    unsigned samples=0;

    struct RefBus {
        std::array<std::uint8_t,8192>& ram;
        std::uint64_t& writes;
        std::uint8_t sound_read(std::uint16_t a) { return a<0x4000 ? ram[a&8191] : 0; }
        void sound_write(std::uint16_t a,std::uint8_t v) {
            if(a<0x4000) ram[a&8191]=v;
            else writes=writes*131+a*17+v;
        }
    } rbus{ram_ref,fm_writes_ref};

    struct FastCtx {
        std::array<std::uint8_t,8192>& ram;
        std::uint64_t& writes;
        unsigned& samples;
    } fctx{ram_fast,fm_writes_fast,samples};
    auto cb=[](void* u,std::uint64_t,unsigned type,std::uint16_t a,std::uint8_t v)->int {
        auto& c=*static_cast<FastCtx*>(u);
        if(type>=2) return 0;
        if(type==0) return a<0x4000 ? c.ram[a&8191] : 0;
        if(a<0x4000) c.ram[a&8191]=v;
        else c.writes=c.writes*131+a*17+v,c.samples+=a==0x4001;
        return v;
    };

    std::uint64_t t=0;
    bool req=false, rst=true;
    for(unsigned step=0;step<1600;++step) {
        if(step==2) rst=false;
        else if(step>10 && (rng()%15)==0) {
            // Trigger drum hit with varying rate (including 0 -> 256 iterations, 1, and large rates)
            const std::uint8_t rate=static_cast<std::uint8_t>(rng()%4==0 ? 0 : (1+(rng()%40)));
            for(unsigned i=0;i<=choices;++i) ram_ref[0xa0+11*i]=ram_fast[0xa0+11*i]=rate;
            ram_ref[command]=ram_fast[command]=static_cast<std::uint8_t>(0x80|rng());
        } else if(step>10 && (rng()%(req ? 3 : 25))==0) {
            req=!req;
        } else if(step>10 && (rng()%(rst ? 3 : 60))==0) {
            rst=!rst;
        }
        const unsigned n=1+(rng()%1200);
        for(unsigned k=0;k<n;++k) {
            ref.edge(rbus,req,rst);
            grant_ref=ref.lines.grant;
        }
        auto* direct=!grant_fast ? ram_fast.data() : nullptr;
        grant_fast=fast.step_block(t,15,n,req,rst,grant_fast,&fctx,cb,direct);
        t+=std::uint64_t(n)*15;
        CHECK(fast==ref && grant_fast==grant_ref && ram_fast==ram_ref && fm_writes_fast==fm_writes_ref);
    }
    CHECK(fast.completed>20000 && samples>300);
}
}
int main() try {
    Fixture a,b,control;
    a.start(0x43);
    // In flight data strobe, held request and fractional mixed sample.
    Fixture restored=a;
    b.start(0xc1);
    a.finish();
    b.finish();
    restored.advance(6320);
    restored.finish();
    a.compare(restored);
    control.start(0xc1);
    control.finish();
    b.compare(control);
    CHECK(a.native!=b.native && a.mixed!=b.mixed && a.sound.ram!=b.sound.ram);
    mixer_limit();
    tones();
    fm_mixed_steps();
    fm_differential();
    drums_differential();
    speaker_cases();
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
