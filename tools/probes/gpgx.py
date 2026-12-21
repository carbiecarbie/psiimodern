"""Apply to a fresh waterbox/gpgx directory (including its pinned submodule)."""
from pathlib import Path
from shutil import copyfile
from cores import change

HERE = Path(__file__).resolve().parent
core = Path("Genesis-Plus-GX/core")
for name in ("gpgx.h", "trace.h"):
    copyfile(HERE / name, Path("cinterface") / name)

change("cinterface/cinterface.c", [
    ("GPGX_EX void gpgx_advance(void)\n{",
     '#include "gpgx.h"\nGPGX_EX void gpgx_advance(void)\n{\n\tbegin_observation();', 1),
    ("nsamples = audio_update(soundbuffer);", "nsamples = audio_update(soundbuffer);\n\tend_observation();", 1),
    ('return "CD BOOT ROM";\n\t\t}\n\t\telse return NULL;',
     '''return "CD BOOT ROM";
        }
        if (system_hw == SYSTEM_MD) {
            *area = mail;
            *size = CAPACITY;
            return "Observer";
        }
        return NULL;''', 1),
    ("bitmap.width  = 1024;", "mail = alloc_invisible(CAPACITY);\n\tbitmap.width  = 1024;", 1),
])
change(core/"sound/ym3438.c", [
    ("void OPN2_SetChipType(", "unsigned obs_chip(void) { return chip_type; }\nvoid OPN2_SetChipType(", 1),
])
change(core/"m68k/m68kcpu.c", [
    ("REG_IR = m68ki_read_imm_16();", "obs_step(REG_PC);\n    REG_IR = m68ki_read_imm_16();", 2)
])
decl = """extern void obs_step(unsigned);
extern void obs_access(unsigned, unsigned, unsigned, unsigned);
extern void obs_mark(unsigned, unsigned, unsigned, unsigned, unsigned);
"""
# Include source-level hooks only in the main processor.
edits = []
for size in (1, 2, 4):
    for wr, op, var in [(0, 'R', 'val'), (1, 'W', 'value')]:
        anchor = f"{var} = cpu_hook(HOOK_M68K_{op}, {size}, address, {var});"
        edits.append((anchor, anchor + f"\n#endif\n#if MUL == 7\n  obs_access(address, {var}, {size}, {wr});", 1))
edits.append(("m68ki_int_ack(int_level);", """#if MUL == 7
  obs_mark('A', m68ki_cpu.cycles, int_level, REG_PC, sr);
#endif
  m68ki_int_ack(int_level);""", 1))
change(core/"m68k/m68kcpu.h", edits)
file = core/"m68k/m68kcpu.h"
file.write_text(decl + file.read_text(), newline="\n")
change(core/"z80/z80.c", [
    ("#define RM(addr) z80_readmem(addr)", """extern void obs_z(unsigned, unsigned, unsigned);
static unsigned char read_logged(unsigned a) {
    unsigned char d = z80_readmem(a);
    obs_z(a, d, 0);
    return d;
}
static void write_logged(unsigned a, unsigned char d) {
    obs_z(a, d, 1);
    z80_writemem(a, d);
}
#define RM(addr) read_logged(addr)""", 1),
    ("#define WM(addr,value) z80_writemem(addr,value)", "#define WM(addr,value) write_logged(addr,value)", 1),
])
for name in ("vdp_ctrl.c", "system.c"):
    path = core / name
    source = path.read_text()
    if name == "system.c":
        key = "vint_pending = 0x20;"
        source = source.replace(key, key + "\n    obs_mark('V', vint_cycle, reg[1], status, v_counter);", 1)
    else:
        key = "dma_endCycles = cycles + dma_cycles;"
        assert source.count(key) == 1
        source = source.replace(key, key + """
  obs_mark('D', cycles, dma_type | (dma_bytes << 8), addr,
           (reg[21] | (reg[22]<<8) | (reg[23]<<16)));
  obs_mark('d', dma_endCycles, dma_type, dma_bytes, dma_cycles);""")
    path.write_text(decl + source, newline="\n")
