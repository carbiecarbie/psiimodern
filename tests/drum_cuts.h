// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "drum_view.h"
#include "check.h"
#include <array>

namespace drum_test {

// Suppress the chip response only in this pin fixture. All lines and
// RAM strobes must agree even when reset reaches a partial bus cycle.
// The real FM model, including its rejected accesses, is checked separately.
struct Cuts {
    struct Memory {
        std::array<std::uint8_t,8192> bytes;
        unsigned address{},value{},reads{},writes{};
        std::uint8_t sound_read(std::uint16_t a) {
            ++reads;
            address=a;
            value=a<8192 ? bytes[a] : 0;
            CHECK(a<8192 || a==0x4000);
            return std::uint8_t(value);
        }
        void sound_write(std::uint16_t a,std::uint8_t b) {
            ++writes;
            address=a;
            value=b;
            CHECK(a<8192 || a==0x4000 || a==0x4001);
            if(a<8192) bytes[a]=b;
        }
    };
    std::array<std::array<bool,96>,280> seen{};
    unsigned count{},brief{},restart{},multi{},released{};
    void sweep(const SoundBus& base,const Drums& d) {
        if(d.idle || d.granted || d.resetSample || d.resetDue || d.requested) return;
        auto key=2*(d.tick-1)+d.falling+12*(d.part-1)+72*d.second;
        auto& once=seen.at(d.site).at(key);
        if(once) return;
        once=true;
        for(unsigned duration:{18u,2u,4u}) for(int mask=duration==18?1:2;mask<=3;++mask) {
            auto control=base.cpu;
            auto native=d;
            Memory a{base.ram},b{base.ram};
            for(unsigned i=0;i<(duration==2?400u:80u);++i) {
                const bool grant=(mask&1) && i<28;
                const bool reset=(mask&2) && i<duration;
                const bool wasRestart=native.restart;
                if(native.falling && native.resetDue && !native.resetSample &&
                   native.tick==native.length && !native.granted && !native.idle) ++released;
                control.edge(a,(grant?Z80_BUSREQ:0)|(reset?Z80_RES:0));
                try {
                    native.edge(b,grant,reset);
                    inspect(control.checkpoint(),native,{0,native.elapsed,native.elapsed*z80_edge});
                    if(!wasRestart && native.restart) {
                        ++restart;
                        if(d.site==2) ++multi;
                    }
                    CHECK(a.address==b.address && a.value==b.value && a.reads==b.reads && a.writes==b.writes);
                } catch(const std::exception& e) {
                    std::ostringstream msg;
                    msg<<"At site "<<std::hex<<d.site<<std::dec<<" phase "<<key<<" lines "<<mask
                       <<" duration "<<duration<<" offset "<<i<<": "<<e.what();
                    throw std::runtime_error(msg.str());
                }
            }
            CHECK(a.bytes==b.bytes);
            if(duration==18) ++count;
            else ++brief;
        }
    }
};
} // namespace drum_test
