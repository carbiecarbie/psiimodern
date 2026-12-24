// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <filesystem>
#include <span>

namespace psii::app {
// The whole program after its arguments, which include its own name.
int play(std::span<const std::filesystem::path> arguments);
#ifdef PSII_TRIAL
// Development only, never in a release. Set this and pass --watch CARTRIDGE
// RECORDING to play a recording as a player would see and hear it.
struct Watch {
    bool enhanced{};
    unsigned rate=1;
};
inline Watch watch{};
#endif
} // namespace psii::app
