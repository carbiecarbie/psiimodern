// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/native_main.h"
#include "game/timing.h"

namespace psii {
void NativeMain::initialize(const MainRegisters& initial) {
    saved={};
    auto& w=saved.state;
    static_cast<MainRegisters&>(w)=initial;
    w.input=w.data=w.prefetch;
    w.fc=6;
    w.pins=bus.interrupt_level();
    w.check=true;
    saved.at=bus.time();
}

NativeBoundary NativeMain::checkpoint() const {
    if(active || bus.time()!=saved.at) throw std::logic_error("Unsettled native boundary");
    return saved;
}
void NativeMain::validate(const NativeBoundary& image,Time now) {
    if(image.at!=now || image.at%m68k_cycle ||
       (image.state.sr&~0x071f)!=0x2000)
        throw std::invalid_argument("Invalid native checkpoint");
}
void NativeMain::restore(const NativeBoundary& image) {
    if(active) throw std::logic_error("Unsettled native boundary");
    validate(image,bus.time());
    saved=image;
}

void NativeMain::service_interrupt() {
    auto& w=saved.state;
    if(active || !accepting() || w.sampled!=6 || !w.check || saved.at!=bus.time())
        throw std::logic_error("Unexpected vertical interrupt");
    bus.interrupt_taken(6);
    timing::Timing t{w,bus};
    const auto status=w.sr;
    w.sr=(status&~0x0700)|0x0600;
    w.sampled=0;

    // The low PC word precedes acknowledge. The other two stack
    // strobes follow the variable wait for the console's autovector.
    t.clocks(6);
    w.ssp-=6;
    t.store(w.ssp+4,w.pc,2);
    t.clocks(4);
    bus.acknowledge(6);
    t.clocks(autovector_wait(bus.time()));
    constexpr unsigned vertical_vector=24+6;
    w.opcode=vertical_vector;
    t.clocks(4);
    t.store(w.ssp,status,2);
    t.store(w.ssp+2,w.pc>>16,2);
    w.pc=t.load(4*vertical_vector,4)-2;
    w.prefetch=t.fetch();
    t.clocks(2);
    t.next();
    saved.at=bus.time();
}

void NativeMain::reload_vectors() {
    // An interrupted operation leaves only its queue and bus latches.
    // During vector reads the PC still points two bytes behind the queue.
    const auto old=boundary();
    cancel();
    auto& w=saved.state;
    w={};
    w.opcode=old.opcode;
    w.prefetch=old.prefetch;
    w.data=old.data;
    w.input=old.input;
    w.output=old.output;
    w.pc=std::uint32_t(-2);
    w.sr=0x2700;
    w.fc=6;
    w.check=true;
    timing::Timing t{w,bus};
    t.clocks(16);
    t.clocks(2);
    w.ssp=t.strobe(0);
    t.clocks(4);
    w.ssp=(w.ssp<<16)|(t.strobe(2)&0xfffe);
    t.clocks(4);
    const auto high=std::uint32_t(t.strobe(4));
    w.pc=high-2;
    t.clocks(4);
    w.pc=((high<<16)|(t.strobe(6)&0xfffe))-2;
    t.clocks(4);
    w.prefetch=t.strobe(w.pc+2);
    t.clocks(2);
    t.next(false,false);
    saved.at=bus.time();
}
} // namespace psii
