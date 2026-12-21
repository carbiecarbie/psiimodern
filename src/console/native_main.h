// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "game/routines.h"
#include "game/town_paths.h"

namespace psii {
// The player keeps one observable boundary between registered steps.
// Device callbacks during a step see its live state instead.
struct NativeBoundary {
    Working state{};
    Time at{};
    bool operator==(const NativeBoundary&) const = default;
};

class NativeMain final {
    MainBus& bus;
    NativeBoundary saved{};
    const Working* active{};
public:
    explicit NativeMain(MainBus& board):bus(board) {}
    const Working& boundary() const {return active?*active:saved.state;}
    MainRegisters registers() const {return boundary();}
    unsigned getPC() const {return saved.state.pc;}
    unsigned getISP() const {return saved.state.ssp;}
    unsigned getUSP() const {return saved.state.usp;}
    unsigned getD(unsigned i) const {return saved.state.d.at(i);}
    unsigned getA(unsigned i) const {return saved.state.a.at(i);}
    std::uint16_t getSR() const {return saved.state.sr;}
    std::uint16_t getIRD() const {return saved.state.opcode;}
    std::uint16_t getIRC() const {return saved.state.prefetch;}
    std::uint8_t sampled_level() const {return boundary().sampled;}
    bool accepting() const {return saved.state.sampled>((getSR()>>8)&7);}
    void initialize(const MainRegisters&);
    void reload_vectors();
    void service_interrupt();
    NativeBoundary checkpoint() const;
    static void validate(const NativeBoundary&,Time now);
    void restore(const NativeBoundary&);
    void begin(Working& w) {
        if(active || accepting() || saved.at!=bus.time() || (getSR()&~0x071f)!=0x2000)
            throw std::logic_error("Invalid native entry boundary");
        w=saved.state;
        w.check=w.check && w.pins!=w.sampled;
        active=&w;
    }
    void end(const Working& w) {
        if(active!=&w || bus.time()%m68k_cycle || (w.sr&~0x071f)!=0x2000 ||
           !valid_user_stack(getPC(),getUSP(),w.usp,getA(0),w.sr,w.pc))
            throw std::logic_error("Invalid native exit boundary");
        active=nullptr;
        saved={w,bus.time()};
        saved.state.fc=4|(w.fc&3);
    }
    void cancel() {active=nullptr;}
};
} // namespace psii
