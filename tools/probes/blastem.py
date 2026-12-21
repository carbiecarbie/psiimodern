"""Install source hooks on a fresh 1.0.0 tree after cores.py."""
from pathlib import Path
from shutil import copyfile
from cores import change

here = Path(__file__).resolve().parent
for name in ("blastem.h", "trace.h"):
    copyfile(here/name, "m1_"+name if name=="blastem.h" else name)

change("genesis.c", [
    ("#define MAX_NO_ADJUST", '#include "m1_blastem.h"\n#define MAX_NO_ADJUST', 1),
    ("m68k_reset(gen->m68k);\n\t}\n#ifdef NEW_CORE",
     "m68k_reset(gen->m68k);\n\t\tpower_on(gen);\n\t}\n#ifdef NEW_CORE", 1),
    ("vdp_adjust_cycles(v_context, deduction);", """if (machine) {
                event_at(base_tick+mclks,'J',pc68,mclks,deduction,context->cycles,v_context->cycles);
                base_tick+=deduction;
            }
            vdp_adjust_cycles(v_context, deduction);""", 2),
    ("context->cycles += m68k_cycle_diff;", """event_at(base_tick+context->cycles,'P',pc68,m68k_cycle_diff,did_dma,v_context->cycles,beam(v_context));
            context->cycles += m68k_cycle_diff;""", 2),
])
# The fast H40 path increments the line before it copies the composite
# pixels. Wait for that copy, still within the same VDP tick.
path = Path("vdp.c")
source = path.read_text()
anchor = "vdp_context *init_vdp_context_int(uint8_t region_pal, uint8_t has_max_vsram, uint8_t type)"
assert source.count(anchor) == 1
source = source.replace(anchor,"extern void video_event(vdp_context *, unsigned);\n"+anchor)
for key, kind, count in [("context->flags |= FLAG_DMA_RUN;", "D", 3),
                         ("context->flags |= FLAG_SPRITE_OFLOW;", "O", 5),
                         ("context->flags2 |= FLAG2_VINT_PENDING;", "V", 2),
                         ("vdp_advance_line(context);", "L", 10)]:
    assert source.count(key)==count, key
    if kind=="D":
        # A fill reasserts the same flag on every word.
        source = source.replace(key, "if (!(context->flags & FLAG_DMA_RUN)) video_event(context,'D'); "+key)
    else:
        source = source.replace(key, key + f" video_event(context,'{kind}');")
key = "context->flags &= ~FLAG_DMA_RUN;"
assert source.count(key)==3
source = source.replace(key, "video_event(context,'d'); "+key,1)
start = source.index("context->cycles += MCLKS_LINE;\n\tvdp_advance_line(context);")
end = source.index("\n}\nstatic void vdp_h40(",start)
fast = source[start:end].replace(" video_event(context,'L');", "")
assert fast.count("return;")==1
fast = fast.replace("return;", "video_event(context,'L'); return;")
source=source[:start]+fast+"\n\tvideo_event(context,'L');"+source[end:]
path.write_text(source, newline="\n")
