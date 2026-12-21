// SPDX-License-Identifier: GPL-3.0-or-later
// Two independent negative controls. The first has no reference symbol,
// the second includes no reference header in this translation unit.
#ifdef HEADER_ONLY
extern "C" {
#include <z80.h>
}
int main() {return 0;}
#else
extern "C" void z80_timing_rom_init();
int main() {z80_timing_rom_init();}
#endif
