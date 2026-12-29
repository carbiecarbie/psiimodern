// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/sound.h"
#include <cstring>
#include <stdexcept>

namespace psii {

bool Fm::operator==(const Fm& other) const {
    const auto& o=other.s;
    return s.held==o.held && s.pending==o.pending && s.data==o.data && s.latch==o.latch &&
           !std::memcmp(&s.chip,&o.chip,sizeof s.chip);
}

Fm::Fm() {
    // Upstream has one process-wide option. Set it once, before any
    // machine can run. Never change it while restoring or interleaving.
    static const bool configured=[] {
        OPN2_SetChipType(ym3438_mode_ym2612);
        return true;
    }();
    (void)configured;
    reset(true);
}

void Fm::reset(bool asserted) {
    s.held=asserted;
    if (s.held) {
        OPN2_Reset(&s.chip);
        s.pending=-1;
        s.latch=0;
        s.data=0;
        forget();
    }
}

void Fm::write(unsigned port, std::uint8_t value) {
    if (s.held) throw std::logic_error("FM write during reset");
    if (port>3 || s.pending!=-1) throw std::logic_error("Invalid or overlapping FM strobes");
    s.pending=static_cast<int>(port);
    s.data=value;
}

std::uint8_t Fm::read(unsigned port) {
    if (s.held || port!=0) throw std::logic_error("Unsupported FM read");
    // No observer reads. Expose the same latch that the pins see at the
    // end of phi2, before the library copies it on the following tick.
    s.chip.busy=s.chip.write_busy;
    return OPN2_Read(&s.chip,port);
}

Stereo Fm::tick_reference() {
    auto& [chip,held,pending,data,latch]=s;
    if (held) return {1,1};
    // This step may take a write. The fast path must look at everything again.
    forget();
    const unsigned slot=chip.cycles;
    // The envelope output latch samples the old direction on the
    // same edge that updates the SSG direction for the next scan.
    const bool invert=chip.eg_kon[slot] &&
        (bool(chip.eg_ssg_dir[slot]) != ((chip.ssg_eg[slot]&12)==12));
    Bit16s unused[2];
    OPN2_Clock(&chip,unused);
    chip.eg_ssg_inv[slot]=invert;
    // A strobe crosses the input synchronizer before register decode.
    if (pending>=0) {
        OPN2_Write(&chip,pending,data);
        pending=-1;
    }
    if (chip.mode_test_21[6] || chip.mode_test_2c[5])
        throw std::logic_error("Unsupported FM diagnostic mode");

    // The feedback shift takes its control one phase after the sum.
    // A simultaneous B0 write can change that shift for this operator.
    if (slot>=18) {
        const auto n=slot-18;
        const int shift=chip.fb[n];
        const int sum=chip.fm_op1[n][0]+chip.fm_op1[n][1];
        chip.fm_mod[n]=shift ? sum>>(10-shift) : 0;
    }

    // Discrete YM2612. The channel sequence is 6,4,1,5,3,2, with one
    // driven interval and three sign intervals per channel. Channel 6
    // can also receive a fresh DAC level between driven intervals.
    static constexpr unsigned order[]{1,5,3,0,4,2};
    const unsigned channel=order[((slot+1)%24)/4];
    const bool drive=slot%4==3;
    if (drive) latch=chip.ch_out[channel];
    const int value=channel==5 && chip.dacen ? ((chip.dacdata&511)^256)-256 : latch;
    const auto output=[&](bool pan) -> std::int16_t {
        if (drive && pan) return static_cast<std::int16_t>(value+(value>=0));
        return value<0 ? -1 : 1;
    };
    return {output(chip.pan_l[channel]),output(chip.pan_r[channel])};
}

#ifdef PSII_FM_LIBRARY
// Another copy of the library may arrange its state differently inside.
Stereo Fm::tick() {return tick_reference();}
bool Fm::can_fast_scan() {return false;}
void Fm::step_scan_fast(Stereo (&)[24]) {throw std::logic_error("No fast FM steps in this build");}
#endif

void Psg::write(std::uint8_t value) {
    const bool select=value&0x80;
    if (select) latch=(value>>4)&7;
    const unsigned channel=latch>>1;
    if (latch&1) {
        attenuation[channel]=value&15;
    } else if (channel<3) {
        auto& p=period[channel];
        p=select ? (p&0x3f0)|(value&15) : (p&15)|((value&63)<<4);
    } else {
        noise=value&7;
        shift=0x8000;
    }
}

} // namespace psii
