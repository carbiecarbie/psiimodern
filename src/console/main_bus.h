// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "timebase.h"
#include <array>

namespace psii {
struct MainCycle {
    std::uint32_t address;
    std::uint16_t value;
    std::uint8_t width, function;
    bool write;
    bool operator==(const MainCycle&) const = default;
};

struct MainBus {
    virtual ~MainBus() = default;
    virtual Time time() const = 0;
    virtual void advance(Time until) = 0;
    virtual std::uint16_t access(MainCycle cycle) = 0;
    virtual std::uint8_t interrupt_level() const { return 0; }
    virtual void interrupt_taken(std::uint8_t) {}
    virtual void acknowledge(std::uint8_t) {}
    virtual void exception(std::uint16_t) {}
};

struct MainRegisters {
    std::array<std::uint32_t, 8> d{};
    std::array<std::uint32_t, 7> a{};
    std::uint32_t usp{}, ssp{}, pc{};
    std::uint16_t sr{}, opcode{}, prefetch{};
    bool operator==(const MainRegisters&) const = default;
};

} // namespace psii
