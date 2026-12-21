"""Prepare a CPU-free Windows instance of the pinned BlastEm VDP, in the build tree."""
from hashlib import sha256
from pathlib import Path
import sys


def source(name, digest):
    data = (Path(sys.argv[1]) / name).read_bytes()
    if sha256(data).hexdigest() != digest:
        raise ValueError(f"Unexpected BlastEm source {name}")
    return data.decode("utf-8")


def once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Source shape changed near {old}")
    return text.replace(old, new)


def save(name, text):
    path = Path(sys.argv[2]) / name
    data = text.encode("utf-8")
    if not path.is_file() or path.read_bytes() != data:
        path.write_bytes(data)


def array(ctype, name, values):
    values = list(map(str, values))
    rows = [", ".join(values[i:i+16]) for i in range(0, len(values), 16)]
    return f"{ctype} const {name}[{len(values)}] = {{\n" + ",\n".join(rows) + "\n};"


def main():
    header = source("vdp.h", "3f16125610f91bb7cfe4c59d8482ebb5c1debc70bbe54cc4b5a020db23009c2b")
    code = source("vdp.c", "4c30c5b36a2c82eb056adff31a122196845ffe892a14ea1bc058e8e1e9576144")
    # Tables for legacy modes are deterministic and never subsequently changed.
    header = once(header, "extern uint16_t mode4_address_map", "extern uint16_t const mode4_address_map")
    code = once(code, "uint16_t mode4_address_map[0x4000];",
                array("uint16_t", "mode4_address_map",
                      ((x & 0x3dfd) | ((x & 2) << 8) | ((x & 512) >> 8) for x in range(16384))))
    code = once(code, "static uint32_t planar_to_chunky[256];",
                array("static uint32_t", "planar_to_chunky",
                      (sum(((x >> i) & 1) << (4*i) for i in range(8)) for x in range(256))))
    code = once(code, "static uint8_t static_table_init_done;", "")
    code = code[:code.index("if (!static_table_init_done)")] + code[code.index("for (uint8_t color = 0;"):]
    for name in ("levels", "debug_base"):
        code = once(code, f"static uint8_t {name}[", f"static const uint8_t {name}[")
    # Blank lines formerly wrote into a process-wide discard buffer.
    header = once(header, "struct vdp_context {", "struct vdp_context {\n\tpixel_t discard[LINEBUF_SIZE];")
    code = once(code, "static pixel_t dummy_buffer[LINEBUF_SIZE];", "")
    code = code.replace("dummy_buffer", "context->discard")
    # The player has no window debugger, auxiliary thread or global system.
    code = once(code, "static render_thread vdp_thread;", "")
    code = (code[:code.index("static vdp_context *current_vdp;")] +
            "static void vdp_debug_window_close(uint8_t which) { abort(); }\n\n" +
            code[code.index("void vdp_toggle_debug_view(vdp_context *context, uint8_t debug_type)\n{"):])
    code = once(code, "current_vdp = context;", "abort();")
    code = code.replace("if (headless)", "if (1)").replace("if (!headless)", "if (0)")
    code = once(code, '#include "vdp.h"', '#include "vdp.h"\n'
                'uint16_t psii_dma_read(vdp_context *, uint32_t);\n'
                'void psii_dma_start(vdp_context *);')
    code = once(code, "read_dma_value((", "psii_dma_read(context, (")
    code = once(code, "vdp_dma_started();", "psii_dma_start(context);")
    for name, text in (("vdp.c", code), ("vdp.h", header)):
        save(name, "/* Adapted for PSIIModern, 2026-12-12. See tools/isolate_video.py. */\n" + text)


if __name__ == "__main__":
    main()
