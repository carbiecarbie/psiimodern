// SPDX-License-Identifier: GPL-3.0-or-later
#include "processors.h"
#include <cstring>
#include <stdexcept>
#include <type_traits>

namespace psii {

void MainCpu::sync(int cycles) {
    if (cycles < 0) throw std::logic_error("Negative CPU cycle count");
    clock += cycles;
    bus.advance(later(bus.time(), m68k_cycle * cycles));
    setIPL(bus.interrupt_level());
}

std::uint16_t MainCpu::transact(std::uint32_t addr, std::uint8_t width,
                                bool write, std::uint16_t value) {
    // Precise mode supplies the two clocks before and after the strobe.
    // A device blocking the bus has already advanced the shared timeline.
    const Time start = bus.time();
    auto data = bus.access({addr, value, width, getFC(), write});
    const Time delta = bus.time() - start;
    if (delta % m68k_cycle) throw std::logic_error("Wait ended off the 68000 clock");
    clock += static_cast<moira::i64>(delta / m68k_cycle);
    setIPL(bus.interrupt_level());
    return data;
}

std::uint8_t MainCpu::read8(std::uint32_t address) const {
    return static_cast<std::uint8_t>(const_cast<MainCpu*>(this)->transact(address, 1, false));
}
std::uint16_t MainCpu::read16(std::uint32_t address) const {
    return const_cast<MainCpu*>(this)->transact(address, 2, false);
}
void MainCpu::write8(std::uint32_t address, std::uint8_t value) const {
    const_cast<MainCpu*>(this)->transact(address, 1, true, value);
}
void MainCpu::write16(std::uint32_t address, std::uint16_t value) const {
    const_cast<MainCpu*>(this)->transact(address, 2, true, value);
}
std::uint32_t MainCpu::read32(std::uint32_t) const {
    throw std::logic_error("Unsplit read on 68000");
}
void MainCpu::write32(std::uint32_t, std::uint32_t) const {
    throw std::logic_error("Unsplit write on 68000");
}
moira::IrqMode MainCpu::readIrqVector(std::uint8_t level, std::uint8_t*) const {
    bus.acknowledge(level);
    const_cast<MainCpu*>(this)->sync(autovector_wait(bus.time()));
    return moira::IrqMode::AUTO;
}

void MainCpu::service_interrupt() {
    if(cached) flush_cached();
    // Only the exception cycle: stack, acknowledge and vector fetch.
    // The handler's first instruction goes through normal dispatch.
    if(active || !accepting() || reg.ipl!=6 || flags!=moira::State::CHECK_IRQ)
        throw std::logic_error("Unexpected interrupt entry state");
    moira::Moira::execute();
}

void MainCpu::reload_vectors() {
    if(cached) flush_cached();
    // A reset discards the unfinished instruction. Its queue and bus
    // latches remain observable during the reset reads until replaced
    // by the new vectors and prefetch. Do not retire or resume it.
    if(active) {
        queue.ird=active->opcode;
        queue.irc=active->prefetch;
        queue.edb=active->data;
        readBuffer=active->input;
        writeBuffer=active->output;
        cancel();
    }
    reset();
}

void MainCpu::initialize(const MainRegisters& s) {
    cached=nullptr;
    clearState();
    moira::Moira::setSR(s.sr);
    for (int n=0; n<8; ++n) moira::Moira::setD(n, s.d[n]);
    for (int n=0; n<7; ++n) moira::Moira::setA(n, s.a[n]);
    moira::Moira::setUSP(s.usp);
    moira::Moira::setISP(s.ssp);
    moira::Moira::setPC(s.pc);
    moira::Moira::setPC0(s.pc);
    queue.ird = s.opcode;
    queue.irc = queue.edb = readBuffer = s.prefetch;
    setIPL(bus.interrupt_level());
}

std::vector<std::uint8_t> MainCpu::checkpoint() {
    if(cached) flush_cached();
    moira::ByteWriter writer;
    serialize(writer);
    return writer.data();
}

void MainCpu::restore(std::span<const std::uint8_t> image) {
    cached=nullptr;
    moira::ByteReader reader(image.data(), image.size());
    serialize(reader);
    if (reader.consumed() != image.size() || getModel() != moira::CPUModel::M68000)
        throw std::invalid_argument("Invalid main processor checkpoint");
}

} // namespace psii
