"""Independent control-flow and sound RAM checks on both US uploads. Test side only."""
from pathlib import Path
import sys
import hashlib

sys.path.insert(0, str(Path(__file__).resolve().parent))
import coverage as main
from coverage import require, word, address

START, END = 0x5DB8, 0x5E0A
SOURCE, COUNT = 0xBDC2A, 6830
CODE_END = 280


def walk(data):
    """Explore each operand and stack destination independently of C++ dispatch."""
    # Only the forms needed by the reset graph. No interrupt input is wired.
    one = {0x00, 0x08, 0x13, 0x1A, 0x2B, 0x47, 0x79, 0x7D, 0xAF, 0xB4,
           0xB7, 0xC9, 0xF1, 0xF3, 0xF5}
    two = {0x0E, 0x10, 0x20, 0x28, 0x3E, 0xCB}
    three = {0x11, 0x21, 0x31, 0x32, 0x3A, 0xC2, 0xC3, 0xCA, 0xCD}
    lengths, edges, visited, occupied = {}, set(), set(), set()
    pending = [(0, (), None)]
    low = 8192
    reads, writes = set(), set()
    while pending:
        pc, stack, base = pending.pop()
        if (pc, stack, base) in visited:
            continue
        visited.add((pc, stack, base))
        require(0 <= pc < CODE_END, f"Bad sound entry at {pc:X}")
        op = data[pc]
        size = 1 if op in one else 2 if op in two else 3 if op in three else 0
        end = pc + size
        require(size and end <= CODE_END, f"Unknown sound operation at {pc:X}")
        if pc not in lengths:
            require(not occupied.intersection(range(pc, end)), "Sound instruction overlap")
            lengths[pc] = size
            occupied.update(range(pc, end))
        if op == 0xCB:
            require(data[pc+1] in {0x3F, *range(0x47, 0x80, 8)}, "Unexpected bit operation")
        nn = int.from_bytes(data[pc+1:end], 'little')
        dest = [end]
        if op == 0x31:
            require(not stack and nn == 0x1FF0, "Invalid initial stack")
            base = nn
        if op in (0x32, 0x3A):
            (writes if op == 0x32 else reads).add(nn)
        if op in (0x10, 0x20, 0x28):
            dest.append(end + main.delta(nn, 8))
        if op in (0xC2, 0xCA):
            dest.append(nn)
        if op in (0xCD, 0xC3):
            dest = [nn]
        if op in (0xCD, 0xF5):
            require(base is not None and len(stack) < 2, "Unbounded sound stack")
            stack += (end if op == 0xCD else -1,)
            low = min(low, base - len(stack)*2)
        if op in (0xC9, 0xF1):
            require(stack and (op == 0xF1) == (stack[-1] == -1), "Unbalanced sound stack")
            if op == 0xC9:
                dest = [stack[-1]]
            stack = stack[:-1]
        for target in dest:
            pending.append((target, stack, base))
            edges.add((pc, target))
    require(low == 0x1FEC and reads == {0x4000, 0x1FFE, 0x1FFF} and
            writes == {0x1FFD, 0x1FFE, 0x1FFF, 0x4000, 0x4001}, "Sound access inventory")
    require(occupied == set(range(42)) | set(range(104, CODE_END)), "Unknown program gaps")
    require(len(lengths) == 93 and len(edges) == 106, "Changed reset graph")
    for vector, suffix in ((0x38, 0x4D), (0x66, 0x45)):
        require(data[vector] == 0xED and data[vector+1] == suffix, "Unexpected vector")
    require(not any(data[pc] for pc in set(range(42, 104)) - {56, 57, 102, 103}),
            "Unknown sound padding")
    return lengths, edges


def setups(data, sites):
    """Derive source, count and rate from all reachable setup blocks."""
    result = {}
    for pc in sites:
        if data[pc] != 0x11:
            continue
        require(data[pc+3] == 0x21 and data[pc+6] == 0x3E, "Unknown setup form")
        start = int.from_bytes(data[pc+1:pc+3], 'little')
        count = int.from_bytes(data[pc+4:pc+6], 'little')
        rate = data[pc+7]
        require(CODE_END <= start < COUNT and count and start + count <= 0x1FEC and rate,
                "Sample touches work RAM or code")
        result[pc] = (start, count, rate)
    require(len(result) == 8 and sorted(max(0, a+n-COUNT) for a, n, _ in result.values())
            == [0]*7+[495], "Changed sample ranges")
    return result


def inspect(rom):
    steps = main.walk(rom)
    sites = {pc: op for pc, op in steps.items() if START <= pc < END}
    require(sum(s.size for s in sites.values()) == END-START and len(sites) == 20,
            "Loader bounds")
    calls = [(pc, t) for pc, s in steps.items() if pc not in sites for t in s.targets if t in sites]
    require(calls == [(0x290, START)] and steps[0x290].kind == 'call' and
            steps[0x290].size == 4 and sites[0x5E08].kind == "return", "Loader calls")
    require(address(rom, 0x5DCC) == SOURCE and word(rom, 0x5DD8)+1 == COUNT and
            address(rom, 0x5DD2) == 0xA00000, "Loader pointers")
    # Exclude two patterns formed by a displacement and an unrelated data literal.
    refs = {}
    for pc, step in steps.items():
        for off in range(pc+2, pc+step.size-2, 2):
            bus = address(rom, off)
            if bus in (0xA11100, 0xA11200) or 0xA00000 <= bus < 0xA04004:
                if (pc, off-pc) not in ((0x550E, 4), (0x6530, 2)):
                    refs[pc] = bus
    require({pc for pc, a in refs.items() if a < 0xA04000} == {0x5DD0, 0xB99CE, 0xBAAA4}
            and refs[0xB99CE] == 0xA01FFF and refs[0xBAAA4] == 0xA01FFD,
            "Unexpected RAM producer or access")
    require({pc for pc, a in refs.items() if a == 0xA11200} == {0x5DC2, 0x5DE8, 0x5DF8}
            and {pc for pc, a in refs.items() if a == 0xA11100} ==
            {0x5DBA, 0x5E00, 0xB99BC, 0xB99C4, 0xB99DA, 0xBA876, 0xBAA42, 0xBAA88,
             0xBAA92, 0xBAA9A, 0xBAAB0}, "Sound control producers")
    uploaded = rom[SOURCE:SOURCE+COUNT]
    graph, edges = walk(uploaded)
    samples = setups(uploaded, graph)
    return graph, edges, samples, refs, sites


def both(rev, first):
    images = [main.read_rom(Path(path), tag) for path, tag in ((rev, "Rev A"), (first, "First"))]
    proofs = [inspect(img) for img in images]
    require(proofs[0] == proofs[1], "Separate release maps needed")
    for start, end in [(START, END), (0xB9886, SOURCE), (SOURCE, SOURCE+COUNT)]:
        block = images[0][start:end]
        require(block == images[1][start:end], "Release mismatch in sound code")
        print(f"Both {start:X} through {end-1:X}", hashlib.sha256(block).hexdigest())
    graph, edges, samples, refs, _ = proofs[0]
    print(f"Both: 20 loader sites, {len(refs)} sound references, {len(graph)} drum sites, "
          f"{len(edges)} edges, {len(samples)} sample setups, one extends 495 bytes")
    return proofs[0]


if __name__ == "__main__":
    both(*sys.argv[1:])
