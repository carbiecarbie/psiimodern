// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "console/main_bus.h"
#include "game/options.h"
#include "game/registry.h"
#include <stdexcept>

namespace psii {
// The working view includes the instruction pipeline and the two distinct
// interrupt levels. A device may observe this view partway through a transfer.
struct Working : MainRegisters {
    std::uint16_t data{},input{},output{};
    std::uint8_t pins{},sampled{},fc{};
    bool check{};
    bool operator==(const Working&) const = default;
};
enum class Exit { Next, Return, Call, Tail, Discard, InterruptReturn, Restart, Exception };
struct Step {
    Exit kind=Exit::Next;
    unsigned resume{};
};
enum class Presentation { Normal, RevealTile, ShortHit, HoldRound };
Step execute_routine(Routine owner,Working& state,MainBus& bus,Options rules={},
                     Presentation effect=Presentation::Normal);
} // namespace psii
