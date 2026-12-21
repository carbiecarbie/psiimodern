"""Original and processor-free conversions on identical isolated inputs."""
import itertools
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/"tools"))
import coverage as cov
import frame_walk

FIELDS = ("site variant slot kind ticks high pc sr opcode prefetch usp ssp data input output "
          "pins sampled fc check address value width function write cart high_cart work high_work "
          "d0 d1 d2 d3 d4 d5 d6 d7 a0 a1 a2 a3 a4 a5 a6").split()
ROW = struct.Struct("<" + "I"*len(FIELDS))


def compare(a, b):
    if a == b and a and len(a) % ROW.size == 0:
        return
    if len(a) % ROW.size or len(b) % ROW.size:
        raise ValueError("Partial isolated observation")
    for event, (x, y) in enumerate(itertools.zip_longest(ROW.iter_unpack(a), ROW.iter_unpack(b))):
        if x == y:
            continue
        info = x or y
        field = "missing event" if not x or not y else next(
            f"{k} {u:X} vs {v:X}" for k, u, v in zip(FIELDS, x, y) if u != v)
        raise ValueError(f"frame 1 event {event} half tick {info[4]+(info[5]<<32)} "
                         f"PC ${info[0]:X} variant {info[1]} slot {info[2]} field {field}")
    raise ValueError("Empty isolated frame comparison")


def controls(log):
    # Each copy gets exactly one fault. Verify the first differing
    # field even when a later retirement is identical.
    rows = list(ROW.iter_unpack(log[:ROW.size*4]))
    compare(log, log)
    for field in ("omit", "swap", *FIELDS):
        other = rows.copy()
        if field == "omit":
            del other[1]
        elif field == "swap":
            other[1], other[2] = other[2], other[1]
        else:
            row = list(other[1])
            row[FIELDS.index(field)] ^= 1
            other[1] = tuple(row)
        first = next(f for f, a, b in zip(FIELDS, rows[1], other[1]) if a != b)
        try:
            compare(log, b"".join(ROW.pack(*row) for row in other))
        except ValueError as e:
            cov.require(f"frame 1 event 1 half tick {rows[1][4]} PC ${rows[1][0]:X}" in str(e)
                        and f"field {first} " in str(e), f"Incorrect first error for {field}")
        else:
            raise ValueError(f"Missed {field} mutation")


def town_controls(rom, steps):
    from dataclasses import replace

    check = frame_walk.check_town_tables
    check(steps, rom)
    tables = frame_walk.TOWN_TABLES
    slots = {t for p in tables for t in steps[p].targets}
    graph = {p: steps[p] for p in slots | tables.keys()}
    check(graph, rom)

    def reject(fn, reason):
        try:
            fn()
        except ValueError as exc:
            cov.require(str(exc).startswith(reason), f"Wrong rejection: {exc}")
        else:
            raise ValueError(f"Missing rejection: {reason}")

    missing = graph.copy()
    del missing[0xC144]
    reject(lambda: check(missing, rom), "Incomplete town dispatch inventory")
    wrong = graph | {0xAF24: replace(graph[0xAF24], kind="indexed call")}
    reject(lambda: check(wrong, rom), "Wrong town slots")
    # Each transfer, landing and upstream read is checked against
    # the unmodified graph. Also change the graph with the landing.
    data = bytearray(rom)
    spans = [(p-6, p+4) for p in tables] + [(p, p+4) for p in slots]
    count = 0
    for lo, hi in [*frame_walk.TOWN_READS, *spans]:
        reason = ("Changed town producer" if (lo, hi) in frame_walk.TOWN_READS else
                  "Bad town landing" if lo in slots else "Changed town index")
        for address in range(lo, hi):
            for bit in range(8):
                data[address] ^= 1 << bit
                reject(lambda: check(graph, data), reason)
                data[address] ^= 1 << bit
                count += 1
    # Swap the first two targets, retaining every count and both destinations.
    changed = graph.copy()
    for p, other in ((0xAF28, 0xAF2C), (0xAF2C, 0xAF28)):
        dest, = graph[other].targets
        changed[p] = replace(graph[p], targets=(dest,))
        data[p+2:p+4] = (dest-p-2).to_bytes(2, "big", signed=True)
    reject(lambda: check(changed, data), "Changed town slot order")

    projected = cov.owner
    paths = frame_walk.check_town_paths
    paths(steps, rom, projected)
    for gap in (0x8266, 0x83F0, 0xAEE4, 0xB65E, 0xB660, 0xCF92, 0xD7BE, 0xDDA2, 0xDDA6, 0xDDA8, 0xE982):
        reject(lambda: paths(steps, rom, lambda p: None if p == gap else projected(p)),
               "Incomplete town ownership")
    for site, destinations, reason in (
            (0xDDA6, (0xDDB4, 0xDDA8), "Changed party transfer"),
            (0x83E6, (0xDDA4,), "Changed party transfer"),
            (0xB660, (0x200,), "Changed service restart"),
            (0xDDBC, (0xDDC2,), "Changed party search")):
        altered = steps | {site: replace(steps[site], targets=destinations)}
        reject(lambda: paths(altered, rom, projected), reason)
    # The unmodified graph must not hide a new supervisor stack
    # adjustment, a changed mask or a changed producer operand.
    for address, mask, reason in ((0xB65C, 1, "Changed service restart"),
                                  (0xAF0F, 1, "Changed town program")):
        data = bytearray(rom)
        data[address] ^= mask
        reject(lambda: paths(steps, data, projected), reason)
    data = bytearray(rom)
    data[0xD04A:0xD04C] = (0x588F).to_bytes(2, "big")
    reject(lambda: paths(steps, data, projected), "Changed town stack at $D04A")
    print("Checked 24 town tables, 273 slots, two party callers, restart and",
          count, "individual producer, selector and landing faults")


def producers(rom, steps):
    # Keep the decoded graph fixed. Alter only a selector input in
    # memory. The producer check must reject it independently.
    frame_walk.check_layout(steps, rom)
    frame_walk.check_map_exit(steps, rom, cov.owner)
    town_controls(rom, steps)
    # Remove a whole phase table, then alter one independent input at a time.
    without_one = steps.copy()
    del without_one[0x4CC6]
    try:
        frame_walk.check_map_tables(without_one, rom)
    except ValueError as exc:
        cov.require(str(exc) == "Incomplete map phase inventory", "Wrong map table rejection")
    else:
        raise ValueError("Accepted only 24 map tables")
    tables = frame_walk.MAP_TABLES
    slots = {t for p in tables for t in steps[p].targets}
    graph = {p: steps[p] for p in slots | tables.keys()}
    frame_walk.check_map_tables(graph, rom)
    targets = [range(pc-6, pc+4) for pc in tables] + [range(t, t+4) for t in slots]
    rejected = 0
    data = bytearray(rom)
    for p in itertools.chain.from_iterable(targets):
        for bit in range(8):
            data[p] ^= 1 << bit
            try:
                frame_walk.check_map_tables(graph, data)
            except ValueError:
                data[p] ^= 1 << bit
                rejected += 1
                continue
            raise ValueError(f"Missed map selector bit {bit} at ${p:X}")
    cov.require(rejected == 4208, "Incomplete map phase controls")
    print(f"Checked {len(tables)} map tables and {len(slots)} slots. Rejected one omission and {rejected} changes.")
    # Every bit of these four selector paths is significant. Exercise
    # the decoder without retaining any part of the program in the test.
    for start, end in ((0x29E, 0x2A8), (0x5AEC, 0x5AF4), (0x60CC, 0x60D6), (0x8976, 0x897C)):
        copy = bytearray(rom)
        for p in range(start, end):
            for bit in range(8):
                copy[p] ^= 1 << bit
                try:
                    frame_walk.check_startup_inputs(lambda addr: cov.word(copy, addr))
                except ValueError:
                    copy[p] ^= 1 << bit
                    continue
                raise ValueError(f"Missed selector bit {bit} at ${p:X}")
    changes = [p+2 for p in frame_walk.DISPATCH if p != 0x6136]
    changes.extend((0x6137, 0x2A5, 0x30B, 0x311, 0x325, 0x5AF3, 0x60D5, 0x8979,
                    0x152F, 0x7567, 0x5A4F, 0xD14F, 0xD175, 0xD4FD, 0xD42E,
                    0x7521, 0x7527, 0xC5DB, 0x8041, 0x8053))
    for address in changes:
        copy = bytearray(rom)
        copy[address] ^= 1
        try:
            frame_walk.check_layout(steps, copy)
        except ValueError:
            continue
        raise ValueError(f"Missed selector change at ${address:X}")
    print("Rejected", len(changes), "single selector changes")


def panel_controls(rom, steps):
    from dataclasses import replace
    check = frame_walk.check_panel_table
    check(steps, rom)
    count = 0

    def reject(pc, graph, data):
        nonlocal count
        try:
            check(graph, data)
        except ValueError as e:
            cov.require(str(e) == f"Invalid layout selector at ${pc:X}", "Wrong panel rejection")
            count += 1
            return
        raise ValueError(f"Missed panel mutation at ${pc:X}")

    data = bytearray(rom)
    for pc in range(0xF5AC, 0xF5E0, 2):
        data[pc+1] ^= 1
        reject(pc, steps, data)
        data[pc+1] ^= 1
    call = steps[0xF5DC]
    for i, slot in enumerate(call.targets):
        slots = list(call.targets)
        slots[i] += 4
        reject(0xF5DC, steps | {0xF5DC: replace(call, targets=tuple(slots))}, rom)
        data[slot+3] ^= 2
        reject(slot, steps, data)
        data[slot+3] ^= 2
        reject(slot, steps | {slot: replace(steps[slot], targets=())}, rom)
    # Exchange two different destinations in both the walk and its
    # backing image. Count and alignment still agree. Order must fail.
    graph = steps.copy()
    for slot, other in zip(call.targets[:2], reversed(call.targets[:2])):
        graph[slot] = steps[other]
        displacement = graph[slot].targets[0] - slot - 2
        data[slot+2:slot+4] = displacement.to_bytes(2, "big", signed=True)
    reject(0xF5EE, graph, data)
    reject(0x10FAE, steps | {0x10FAE: steps[0x10FE0]}, rom)
    print(count, "single panel selector, slot, landing, order and gap faults rejected")


def field_controls(rom, steps):
    from dataclasses import replace
    check = frame_walk.check_field_tables
    check(steps, rom)
    count = 0

    def reject(pc, field, graph=steps, data=rom):
        nonlocal count
        try:
            check(graph, data)
        except ValueError as e:
            cov.require(str(e) == f"Invalid field {field} at ${pc:X}", "Wrong field rejection")
            count += 1
            return
        raise ValueError(f"Missed field mutation at ${pc:X}")

    def alter(pc, part, address):
        data = bytearray(rom)
        data[address] ^= 1
        reject(pc, part, data=data)

    for pc, (source, *_) in frame_walk.FIELD.items():
        for field, address in (("producer", source+3), ("scale", pc-5), ("mask", pc-1),
                               ("register", pc+2), ("base", pc+3)):
            # The five phase selectors share the same producer. Its
            # corruption must fail at the first consumer every time.
            alter(0x9A48 if source == 0x99EA and field == "producer" else pc, field, address)
        call = steps[pc]
        for i, slot in enumerate(call.targets):
            slots = list(call.targets)
            slots[i] += 4
            reject(pc, "slots", steps | {pc: replace(call, targets=tuple(slots))})
            alter(slot, "landing", slot+3)
            reject(slot, "landing", steps | {slot: replace(steps[slot], targets=())})
    discard = steps[0xA3D8]
    reject(0xA3D8, "slots", steps | {0xA3D8: replace(discard, targets=discard.targets+(0xA3E4,))})
    reject(0xA3E4, "tail", {p: s for p, s in steps.items() if p != 0xA3E4})
    reject(0xAE1C, "gap", steps | {0xAE1C: steps[0xAE24]})
    alter(0xA624, "borrow", 0xA61B)
    alter(0x9B36, "item filter", 0x9B15)
    for pc in (0x9B18, 0x9B20, 0x9B28):
        alter(pc, "special key", pc+3)
    for key in (126, 127):
        data = bytearray(rom)
        data[0x12D74+16*key] ^= 8
        reject(0x9B36, "item keys", data=data)
    print(count, "field producer, slot, tail, landing, gap and item faults rejected")


def continuous(log, lot, steps):
    starts = dict(lineup=0x8F6, choices=0x18E4, fighters=0x2148, strikes=0x2B20, enemies=0x3308,
                  cast=0x4CFC, ending=0x787E, combat=0x88BE, turns=0xEADA, levels=0xF4F8,
                  room=0x8408, party_desk=0xAEE4, treatment=0xB666, shops=0xBD80, storage=0xC136,
                  travel=0xCA6E, departures=0xCBCE, transactions=0xD066, interaction=0xD7BE,
                  story=0xDDD0, contents=0xE7C0, population=0xA6E, party_graphics=0x11808, terrain=0x8BBA, movement=0x6D9C,
                  actors=0x36CC, obstacles=0x56C2, exploration=0x7DAA, triggers=0x809C,
                  inventory=0x99D2, techniques=0xA560, equipment=0xAD3E,
                  layout=0xF5AC, fields=0xFFD8, dialogs=0x10FE0,
                  window=0x937A, text=0x110EE, wait=0x6B8C, copies=0x6D5A, interrupt=0x5C82, transfers=0x5F04,
                  tiles=0x60AC, fade=0x6220, palette=0x6AE0, boot=0x29E,
                  objects=0x304, opening=0x5966, disk=0xD610, naming=0x15D6, selection=0xD13A)
    expected = starts[lot]
    stack = [cov.PROBE_END]
    n = 0
    for row in ROW.iter_unpack(log):
        cov.require(row[0] == expected and row[1] == n, f"Broken path at {expected:X}")
        if row[3] != 2:
            continue
        site, target = steps[expected], row[6]
        if site.kind == "return":
            cov.require(stack and target == stack.pop(), "Incorrect bounded return")
        else:
            cov.require(target in site.targets, f"Bad bounded destination at {expected:X}")
            stack.extend(site.resumes(expected))
        expected = target
        n += 1
    if lot == "boot":
        cov.require(expected == 0x7C14 and stack == [cov.PROBE_END, 0x2AC], "Wrong mode handoff")
    else:
        cov.require(expected == cov.PROBE_END and not stack, "Incomplete bounded path")
    cov.require(n > 1, "Expected a continuous path")
    print(lot, "continuous path", n, "instructions")


def verify(folder, lot, image, release, nm, native, control):
    rom = cov.read_rom(Path(image), release)
    steps = cov.walk(rom)
    pcs = frame_walk.starts(steps, lot)
    if lot == "interrupt":
        print(release, "mixed stack bound", frame_walk.stack_bound(steps, rom))
    if lot == "inventory":
        field_controls(rom, steps)
    if lot == "layout":
        panel_controls(rom, steps)
    if lot == "objects":
        producers(rom, steps)
    label = release.replace(" ", "-")
    out = folder / label
    out.mkdir()
    logs, paths = [], []
    for name, exe in (("reference", control), ("native", native)):
        with (out/(name+".txt")).open("xb") as log:
            data = out/(name+".bin")
            path = out/(name+".path")
            subprocess.run([exe, image, lot, data, path], stdout=log, check=True)
            logs.append(data.read_bytes())
            paths.append(path.read_bytes())
    compare(*paths)
    continuous(paths[0], lot, steps)
    compare(*logs)
    controls(logs[0][:ROW.size*4])
    text = (out/"native.txt").read_bytes()
    cov.require(text == (out/"reference.txt").read_bytes(), "Isolated case list differs")
    expected = set()
    cases, edges, traps = set(), set(), set()
    total = 0
    for line in text.splitlines():
        p, variant, slot, target, n = [int(s, 16) for s in line.split()]
        key = p, variant, slot
        cov.require(p in pcs and key not in cases and n > 1, f"Unexpected case {key}")
        cases.add(key)
        # A zero divisor traps to the handler at $200. It is not a
        # successor of the division in the walk.
        if target == 0x200 and int.from_bytes(rom[p:p+2], "big") & 0xF0C0 == 0x80C0:
            traps.add(p)
        else:
            edges.add((p, target))
        for event in range(total, total+n):
            record = ROW.unpack_from(logs[0], event*ROW.size)
            cov.require(record[:3] == key and record[3] in ((2,) if event == total+n-1 else (0, 1)),
                        f"Wrong isolated event {event} for {key}")
        cov.require(record[6] == target, "Wrong isolated successor")
        total += n
        if steps[p].kind.startswith("indexed"):
            cov.require(target == steps[p].targets[slot], f"Incorrect slot at {p:X}")
    for pc in pcs:
        s = steps[pc]
        slots = len(s.targets) if s.kind.startswith("indexed") else 1
        expected.update((pc, i, j) for i in range(16) for j in range(slots))
        received = {t for p, t in edges if p == pc}
        need = set(s.targets or (cov.PROBE_END,))
        cov.require(need == received, f"At {pc:X} expected {need}, received {received}")
    cov.require(cases == expected and total * ROW.size == len(logs[0]), "Isolated case or event gap")
    # Only the hit check and the two damage formulas divide by a record.
    cov.require(traps == ({0x276A, 0x27F4, 0x2AC8} if lot == "strikes" else set()),
                "Changed division traps")
    path = out/"visits.edges"
    path.write_text("".join(f"{p:x} {t:x}\n" for p, t in sorted(edges)), encoding="ascii")
    cov.record_frame(path, (*logs, *paths, text, text), __file__, frame_walk.__file__, cov.__file__,
                     image, nm, native, control)
    print(lot, release, len(pcs), "starts", len(edges), "outcomes", len(cases), "cases",
          len(traps), "division traps", len(FIELDS)+2, "faults rejected",
          total, "observations", flush=True)


def main(where):
    lot, nm, native, control, *images = sys.argv[1:]
    a, b = [subprocess.check_output([nm, "-C", exe]) for exe in (native, control)]
    cov.require(b"psii::execute_routine(" in a and
                not re.search(rb"Moira|moira::|MainCpu|m68k_decode|m68k_disasm", a),
                "Unexpected processor linkage in isolated frame proof")
    cov.require(b"psii::MainCpu" in b and b"psii::execute_routine(" not in b,
                "Missing or contaminated control")
    folder = where/("frame-"+lot)
    cov.require(not folder.resolve().is_relative_to(ROOT), "Use an external evidence directory")
    folder.mkdir()
    for img, name in zip(images, cov.RELEASES, strict=True):
        verify(folder, lot, img, name, nm, native, control)


if __name__ == "__main__":
    if "PSII_TEST_OUTPUT" in os.environ:
        main(Path(os.environ["PSII_TEST_OUTPUT"]))
    else:
        with tempfile.TemporaryDirectory() as temp:
            main(Path(temp))
