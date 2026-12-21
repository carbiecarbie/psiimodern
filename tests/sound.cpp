// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/sound_bus.h"
#include "check.h"
#include <iostream>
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
    speaker_cases();
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
