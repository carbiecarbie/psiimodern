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
    // 0 flat, 1 Light, 2 High. Frames before `from` pass unseen at full speed.
    // The recording may end early, at `to`.
    unsigned depth{},from{},to{};
    bool adjust{};
};
inline Watch watch{};
#endif
} // namespace psii::app
