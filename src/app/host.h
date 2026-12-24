// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

struct SDL_Rect;
struct SDL_Window;

// What differs between Windows, Android and Linux around the window. Files of a
// profile are in platform.h.
namespace psii::host {
namespace fs=std::filesystem;
#ifdef __ANDROID__
// The 3D views and the CRT are written for desktop OpenGL. The system owns
// the size of the window and what lies around it.
inline constexpr bool shaders=false,windowed=false;
#else
inline constexpr bool shaders=true,windowed=true;
#endif
// The physical side of a screen in the hand.
struct Screen {
    double dpi=96;
    std::vector<SDL_Rect> holes;    // cameras and other parts without a picture
};
std::optional<Screen> screen(SDL_Window*);
// The screen belongs to someone else: another program in front, a call or a
// locked phone. Android says so from a thread of its own. Never on Windows.
inline std::atomic<bool> away{false};
// Write down how well play keeps up, for a report from a phone nobody here has.
#if defined(__ANDROID__) || defined(PSII_TRIAL)
inline constexpr bool records=true;
#else
inline constexpr bool records=false;
#endif

enum class Document { Cartridge, TecToy, Text };
// An empty path means cancellation, nullopt means the dialog itself failed.
std::optional<fs::path> choose(SDL_Window*,Document,bool portuguese);
// Where an accepted file will be found again. Android lends the document only
// once, so the player keeps a copy. Windows leaves it where it is.
std::optional<fs::path> keep(const fs::path&,Document);
// A file of this kind that came with the player. Only the Linux package has one.
std::optional<fs::path> shipped(Document);

// Processor time of the current thread, in units of 100 ns.
std::uint64_t thread_time();
void borderless(SDL_Window*);
} // namespace psii::host
