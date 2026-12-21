"""Instrument generated BlastEm interpreters. Run after make m68k.c z80.c."""
from pathlib import Path


def change(path, replacements):
    source = Path(path).read_text()
    for before, after, count in replacements:
        if source.count(before) != count:
            raise ValueError(f"{path}: expected {count} occurrences of {before!r}")
        source = source.replace(before, after)
    Path(path).write_text(source, newline="\n")


def main():
    change("m68k.c", [
        ('#include "m68k_util.c"', '''extern void observe_step(m68k_context *);
extern void observe_ack(m68k_context *);
extern void observe_68k(m68k_context *, unsigned, unsigned, unsigned, unsigned);
#include "m68k_util.c"''', 1),
        ("impl_main[context->prefetch](context, target_cycle);",
         "observe_step(context);\n\timpl_main[context->prefetch](context, target_cycle);", 2),
        ("if (context->int_ack_handler) {",
         "observe_ack(context);\n\tif (context->int_ack_handler) {", 2),
    ])
    edits = []
    for bits in (8, 16):
        for op in ("read", "write"):
            w = int(op == "write")
            tail = f"context->{op}{bits}_data[index]);"
            edits.append((tail, tail + f"\n\tobserve_68k(context, address, context->scratch1, {bits//8}, {w});", 1))
    change("m68k_util.c", edits)
    change("z80_util.c", [
        ("void z80_read_8(z80_context *context)\n{",
         """extern void observe_z(z80_context *, unsigned, unsigned, unsigned);
extern void observe_grant(z80_context *);
void z80_read_8(z80_context *context)
{
    unsigned observer_address = context->scratch1;""", 1),
        ("}\n\nvoid z80_write_8", "\tobserve_z(context, observer_address, context->scratch1, 0);\n}\n\nvoid z80_write_8", 1),
        ("}\n\nvoid z80_io_read8", "\tobserve_z(context, context->scratch2, context->scratch1, 1);\n}\n\nvoid z80_io_read8", 1),
        ("context->busack = 1;", "if (!context->busack) observe_grant(context);\n\t\tcontext->busack = 1;", 3),
    ])


if __name__ == "__main__":
    main()
