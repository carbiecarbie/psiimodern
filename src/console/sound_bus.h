// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#ifdef PSII_REFERENCE_BOARD
#include "console/processors.h"
#endif
#include "console/sound.h"
#include "game/drums.h"

namespace psii {

struct SoundPins {
    bool request{};
    bool reset{true};
    bool grant{};
    bool operator==(const SoundPins&) const = default;

#ifdef PSII_REFERENCE_BOARD
    std::uint64_t input() const {
        return (request ? Z80_BUSREQ : 0) | (reset ? Z80_RES : 0);
    }
#endif
    // BUSACK is active low. D8 is driven even between request and grant.
    std::uint16_t poll(std::uint16_t open) const {
        return (open&0xfeff) | (grant ? 0 : 256);
    }
};

struct SoundAccess {
    std::uint16_t address;
    std::uint8_t value;
    bool write;
    bool main;
    bool operator==(const SoundAccess&) const = default;
};

// One owner per edge. A main CPU control write takes effect at the end
// of the upper-byte strobe. Reset is common to the Z80 and the FM chip.
struct SoundBus {
#ifdef PSII_REFERENCE_BOARD
    SoundCpu cpu;
    bool native{true};
#else
    static constexpr bool native=true;
#endif
    Drums drums;
    SoundPins pins;
    std::array<std::uint8_t,8192> ram{};
    Fm fm;
    Psg psg;
    Mixer mixer;
    bool operator==(const SoundBus&) const = default;

    void control(std::uint32_t address, bool high) {
        switch(address) {
        case 0xa11100: pins.request=high; break;
        case 0xa11200:
            pins.reset=!high;
            fm.reset(pins.reset);
            break;
        default: throw std::logic_error("Unsupported sound control port");
        }
    }
    std::uint8_t transfer(SoundAccess op) {
        if (op.main!=pins.grant)
            throw std::logic_error("Sound bus access without ownership");
        if (op.address<0x4000) {
            if(native && !op.main && op.write && (op.address&8191)<280)
                throw std::logic_error("Drum program cannot modify itself");
            auto& byte=ram[op.address&8191];
            if (op.write) byte=op.value;
            return byte;
        }
        if (op.address>=0x4000 && op.address<0x4004) {
            if (!op.write) return fm.read(op.address&3);
            fm.write(op.address&3,op.value);
            return op.value;
        }
        throw std::logic_error("Unsupported sound bus address");
    }

    template<class Sink> void edge(Sink&& emit) {
        struct Bus {
            SoundBus& board;
            Sink& emit;
            std::uint8_t sound_read(std::uint16_t a) {
                SoundAccess op{a,0,false,false};
                op.value=board.transfer(op);
                emit(op);
                return op.value;
            }
            void sound_write(std::uint16_t a,std::uint8_t b) {
                SoundAccess op{a,b,true,false};
                board.transfer(op);
                emit(op);
            }
        } bus{*this,emit};
        if(native) {
            drums.edge(bus,pins.request,pins.reset);
            pins.grant=drums.lines.grant;
        }
#ifdef PSII_REFERENCE_BOARD
        else {
            cpu.edge(bus,pins.input());
            pins.grant=(cpu.checkpoint().pins&Z80_BUSACK)!=0;
        }
#endif
    }
};

} // namespace psii
