// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/sound.h"
#include <cstring>
#include <stdexcept>

namespace psii {

bool Fm::operator==(const Fm& other) const {
    return held==other.held && pending==other.pending && data==other.data && latch==other.latch &&
           !std::memcmp(&chip,&other.chip,sizeof chip);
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
    held=asserted;
    if (held) {
        OPN2_Reset(&chip);
        pending=-1;
        latch=0;
        data=0;
    }
}

void Fm::write(unsigned port, std::uint8_t value) {
    if (held) throw std::logic_error("FM write during reset");
    if (port>3 || pending!=-1) throw std::logic_error("Invalid or overlapping FM strobes");
    pending=static_cast<int>(port);
    data=value;
}

std::uint8_t Fm::read(unsigned port) {
    if (held || port!=0) throw std::logic_error("Unsupported FM read");
    // No observer reads. Expose the same latch that the pins see at the
    // end of phi2, before the library copies it on the following tick.
    chip.busy=chip.write_busy;
    return OPN2_Read(&chip,port);
}

Stereo Fm::tick() {
    if (held) return {1,1};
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

std::int16_t Psg::tick() {
    // Same integer gain and measured attenuation table as the offline
    // PSG reference. Sample the low bit going out of the shift register.
    static constexpr int levels[]{2340,1859,1476,1173,931,740,587,469,
                                  370,294,234,185,147,117,93,0};
    int mix=0;
    for (unsigned i=0;i<4;++i) {
        if (!timer[i] || !--timer[i]) {
            phase[i]=!phase[i];
            if (i<3) {
                timer[i]=period[i];
            } else {
                const unsigned rate=noise&3;
                timer[i]=noise==8 ? 0 : rate==3 ? period[2] : 16u<<rate;
                if (phase[i]) {
                    output=shift&1;
                    const auto bit=output ^ ((noise&4)!=0 && (shift&8)!=0);
                    shift=(shift>>1)|(bit<<15);
                }
            }
        }
        if (i==3 ? output : phase[i]) mix+=levels[attenuation[i]];
    }
    return static_cast<std::int16_t>(mix);
}

} // namespace psii
