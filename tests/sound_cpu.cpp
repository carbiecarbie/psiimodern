// SPDX-License-Identifier: GPL-3.0-or-later
#include "console/processors.h"
#include <cstring>
#include <mutex>
#include <type_traits>

namespace psii {
bool SoundCpu::operator==(const SoundCpu& rhs) const {
    const auto& b=rhs.state;
    return state.pins==b.pins && state.reading==b.reading && state.writing==b.writing &&
           !std::memcmp(&state.core,&b.core,sizeof(z80_t));
}

SoundCpu::SoundCpu() {
    // RZ80 builds the shared, immutable decode tables on first reset. Avoid
    // its static architectural view. All mutable registers and pins are local.
    static std::once_flag init;
    std::call_once(init, [] { z80_t first{}; z80_init(&first); });
    z80_init(&state.core);
    for (auto& pair : state.core.rf) pair = 0;
    state.core.rf[RFP_AF] = 0x0040;
    z80_set_pc(&state.core, 0);
    static_assert(std::is_trivially_copyable_v<SoundState>);
}
} // namespace psii
