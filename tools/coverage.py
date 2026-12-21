"""Walk the two approved 68000 images and check actual transitions at C++ boundaries.

Each input table contains whitespace-separated bare hexadecimal pairs, one
per line. Registry rows give [entry, end). Visit rows give instruction PC and
successor PC after that instruction completed. Combine live and directed cases.
Interrupt acceptance and external reset cancel or defer an instruction, so
neither belongs in this file. Return from the interrupt is an instruction.
"""

import argparse
from collections import defaultdict
from dataclasses import dataclass
from hashlib import sha1, sha256
import json
from pathlib import Path
import re
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sound_selectors
import frame_walk as frame

RELEASES = {
    "Rev A": "0711080e968490a6b8c5fafbb9db3e62ba597231",
    "First": "fcd032ded2235171f51db316ad1b7688fbbdafe4",
}

# Independent ROM-side bounds. The active list must come from the executable.
# Stable identities and non-contiguous ownership. Stops resume in the
# reader at $BA1FC after discarding only the command slot's return.
GAMEPLAY = {0x6B98: 0x6BBE, 0x116BA: 0x11808, 0xF270: 0xF308, 0xF308: 0xF328}
REQUEST, DRIVER, READER, COMMAND = 0x5E0A, 0xB9886, 0xB9EDE, 0xB9EF2
SOUND = {REQUEST, DRIVER, READER, COMMAND}
UPLOAD = 0x5DB8
GAPS = {0xB9CB8: 0xB9CBC, 0xB9EB6: 0xB9EBA, 0xBA002: 0xBA00E, 0xBA060: 0xBA06A,
        0xBA148: 0xBA152, 0xBA2DC: 0xBA2E4, 0xBA49C: 0xBA4B0, 0xBA814: 0xBA832}
SLOTS = {0xB9C4A: 7, 0xB9CF8: 7, 0xB9EEA: 32, 0xBA418: 2, 0xBA8B8: 8}
BOUNDS = {**GAMEPLAY, UPLOAD: REQUEST, REQUEST: 0x5E1A, DRIVER: 0xB9CB8, 0xB9CBC: 0xB9EB6,
          0xB9EBA: READER, READER: COMMAND, COMMAND: 0xBA002, 0xBA00E: 0xBA060,
          0xBA06A: 0xBA148, 0xBA152: 0xBA1FC, 0xBA1FC: 0xBA1FE,
          0xBA1FE: 0xBA2DC, 0xBA2E4: 0xBA2FA, 0xBA2FA: 0xBA49C,
          0xBA4B0: 0xBA814, 0xBA832: 0xBAAC6}
LEGACY = GAMEPLAY.keys() | SOUND | {UPLOAD}
# The money owner also holds the shared battle cleanup. Escape and the
# two defeats reach it by a tail from these sources. The payout jumps
# there inside its own owner.
ENTRIES = {0xF308: {0xF4BE: {0xF262, 0xF26C, 0xF490}}}
OWNERS = LEGACY | frame.OWNERS
BOUNDS.update(frame.BOUNDS)
RESERVED = {a for lo, hi in [*BOUNDS.items(), *GAPS.items(), *frame.ENVELOPES]
            for a in range(lo, hi)}
REGIONS = ((0x200, 0x1197A), (0xB8000, 0xBDC2A))


def require(condition, message):
    if not condition:
        raise ValueError(message)


def word(rom, pc):
    return struct.unpack_from(">H", rom, pc)[0]


def address(rom, pc):
    return struct.unpack_from(">I", rom, pc)[0] & 0xFFFFFF


def delta(value, bits):
    sign = 1 << (bits - 1)
    return (value & (sign - 1)) - (value & sign)


def extra(ea, wide=False):
    """Extension bytes for a 68000 effective address, including a literal."""
    mode, reg = (ea >> 3) & 7, ea & 7
    if mode < 5:
        return 0
    if mode != 7 or reg in (0, 2, 3):
        return 2
    if reg == 1 or (reg == 4 and wide):
        return 4
    if reg == 4:
        return 2
    raise ValueError("Invalid effective address")


def length(op):
    """Size of sequential instructions in the identified images. No execution."""
    family = op >> 12
    size = (op >> 6) & 3
    if family == 0:
        if op & 0x100:  # dynamic bit operation or peripheral move
            return 4 if op & 0x38 == 8 else 2 + extra(op)
        if op in (0x003C, 0x007C, 0x023C, 0x027C, 0x0A3C, 0x0A7C):
            return 4
        return (6 if size == 2 and op >> 8 != 8 else 4) + extra(op)
    if family in (1, 2, 3):  # two independent addresses
        dst = ((op >> 3) & 0x38) | ((op >> 9) & 7)
        return 2 + extra(op, family == 2) + extra(dst)
    if family == 4:
        if op & 0xFFF8 == 0x4E50 or op == 0x4E72:  # link or stop
            return 4
        if op & 0xFF80 == 0x4E00:
            return 2
        if op & 0xFB80 == 0x4880 and op & 0x38:  # multiple registers
            return 4 + extra(op)
        return 2 + extra(op, size == 2)
    if family == 7 or (family == 14 and size != 3):
        return 2
    if family in (5, 8, 9, 11, 12, 13, 14):
        # The address-register operations use bit 8 for operand size.
        wide = size == 2 or (size == 3 and family in (9, 11, 13) and op & 0x100)
        return 2 + extra(op, wide)
    raise ValueError(f"Unclassified instruction family {family}")


@dataclass(frozen=True)
class Step:
    size: int
    kind: str
    targets: tuple[int, ...] = ()

    def resumes(self, pc):
        if self.kind in ("call", "indexed call"):
            return (pc + self.size,)
        return ()


def indexed(rom, pc):
    """Enumerate executable slots. The index can have additional constraints."""
    op = word(rom, pc)
    if pc == 0xA3D8:
        require(frame.scale_by_four(word(rom, pc-6), 0) and frame.mask_register(word(rom, pc-4), 0)
                and word(rom, pc-2) == 4 and word(rom, pc+2) == 2,
                "Unexpected discard selector")
        # The following jump is reached from the first slot only.
        return (pc+4, pc+8)
    if pc in SLOTS:
        extension = word(rom, pc+2)
        require(extension >> 12 == (0 if pc == 0xBA418 else 5) and not extension & 0x800,
                f"Unexpected sound index register or width at ${pc:X}")
    if pc == 0x6136:  # two register loads, each with a conditional adjustment
        return tuple(address(rom, load + 2) + offset
                     for load in (0x60B0, 0x60C2) for offset in (0, word(rom, 0x60D4)))
    if pc == 0x326:
        first = address(rom, 0x320) + 4  # object zero returns before selection
    elif pc == 0x2600:
        items = address(rom, 0x257C)
        return tuple(address(rom, 0x258A if i < word(rom, 0x2590) else 0x2596) + i * 4
                     for i in range(word(rom, 0x259C)) if rom[items + i * 16] & 16)
    elif op & 63 == 59:
        first = pc + 2 + delta(word(rom, pc + 2), 8)
        if pc == 0x2A8:  # seven mode jumps with a two-byte gap
            end = first
            while word(rom, end) == 0x4EF9:
                end += 8
            return tuple(range(first, end, 8))
        # Several selectors start at one. One starts at two.
        first = max(first, pc + 4)
        if word(rom, first) != 0x6000:
            first += 4
    else:
        return ()
    end = first
    while word(rom, end) == 0x6000:
        end += 4
    return tuple(range(first, end, 4))


def decode(rom, pc):
    op = word(rom, pc)
    if op >> 12 == 6:
        size = 2 if op & 255 else 4
        offset = delta(op, 8) if size == 2 else delta(word(rom, pc + 2), 16)
        kind = {0: "jump", 1: "call"}.get((op >> 8) & 15, "conditional")
        next_pc = (pc + size,) if kind == "conditional" else ()
        return Step(size, kind, (pc + 2 + offset,) + next_pc)
    if op & 0xF0F8 == 0x50C8:
        return Step(4, "conditional", (pc + 2 + delta(word(rom, pc + 2), 16), pc + 4))
    if op & 0xFF80 == 0x4E80:
        kind = "jump" if op & 64 else "call"
        mode = op & 63
        if mode == 56:
            return Step(4, kind, (delta(word(rom, pc + 2), 16) & 0xFFFFFF,))
        if mode == 57:
            return Step(6, kind, (address(rom, pc + 2),))
        if mode == 58:
            return Step(4, kind, (pc + 2 + delta(word(rom, pc + 2), 16),))
        return Step(2 + extra(op), "indexed " + kind, indexed(rom, pc))
    if op in (0x4E73, 0x4E75, 0x4E77):
        return Step(2, "interrupt return" if op == 0x4E73 else "return")
    size = length(op)
    return Step(size, "next", (pc + size,))


def walk(rom):
    pending = [address(rom, i) for i in range(4, 0x100, 4)]
    steps = {}
    while pending:
        pc = pending.pop()
        if pc in steps:
            continue
        require(pc % 2 == 0 and any(lo <= pc < hi for lo, hi in REGIONS),
                f"Unexpected destination ${pc:X}")
        step = steps[pc] = decode(rom, pc)
        pending.extend(step.targets)
        pending.extend(step.resumes(pc))
    return steps


# At these two calls a return into a registered region is expected. A
# vertical interrupt can return to any instruction boundary. The stack
# and nesting depth are independently checked by the runtime.
RESUMES = {(0x6BBC, 0x117D2), (0xDDCE, 0xF288)}
TRANSFERS = {(0x117CC, 0x6B98), (0xF284, 0xDDB0), (0xF324, 0xF4BE)}
IRQ_RETURN = 0x5B1A
PROBE_END = 0xFF8000


def owner(pc):
    if pc in frame.BYTE_OWNER:
        return frame.BYTE_OWNER[pc]
    if DRIVER <= pc < 0xBAAC6:
        if any(lo <= pc < hi for lo, hi in GAPS.items()):
            return None
        if READER <= pc < COMMAND or pc == 0xBA1FC:
            return READER
        return COMMAND if COMMAND <= pc < 0xBA2FA else DRIVER
    if REQUEST <= pc < 0x5E1A:
        return REQUEST
    if UPLOAD <= pc < REQUEST:
        return UPLOAD
    return next((lo for lo, hi in GAMEPLAY.items() if lo <= pc < hi), None)


def external_entries(steps, owners=OWNERS):
    """Find the call that supplied each tail's return, across local calls."""
    incoming = defaultdict(set)
    for p, s in steps.items():
        for target in s.targets:
            incoming[target].add((p, bool(s.resumes(p))))
        for resume in s.resumes(p):
            incoming[resume].add((p, False))

    def inherited(start):
        pending, seen, resumes = [start], set(), set()
        while pending:
            p = pending.pop()
            if p in seen:
                continue
            seen.add(p)
            for before, caller in incoming[p]:
                if caller:
                    resumes.update(steps[before].resumes(before))
                else:
                    pending.append(before)
        expected = {0x792E: 7, 0xCDF4: 2, 0xFD74: 2}.get(start, 1)
        require(len(resumes) == expected, f"Ambiguous inherited return at ${start:X}")
        return sorted(resumes)

    result = {}
    for p, s in steps.items():
        if owner(p) in owners:
            continue
        for t in s.targets:
            if owner(t) in owners:
                require((t in owners or t in frame.BYTE_OWNER) and
                        s.kind in ("call", "jump", "conditional") and p not in result and t == s.targets[0],
                        f"Unexpected external entry ${p:X} -> ${t:X}")
                if p == 0xB660:
                    require(t == 0x206 and s.kind == "jump", "Wrong software restart")
                    result[p] = (t, 8)
                elif s.kind == "conditional":
                    require(s.targets[1] == p+s.size and not owner(p+s.size), "Invalid branch resume")
                    result[p] = (t, 9, p+s.size, *inherited(p))
                else:
                    result[p] = (t, 3, p+s.size) if s.kind == "call" else (t, 5, *inherited(p))
    return result


def sound_returns(steps):
    """Follow matched calls, including aliases, tails and the inner discard.

    Each state is a site and a tuple of outstanding return addresses.
    A data-dependent branch explores both outcomes. This bounds the tracked
    calls under the stated table limits, not every possible RAM value.
    """
    pending = [(t, (resume,)) for t, _, *resumes in external_entries(steps, SOUND).values()
               for resume in resumes]
    seen, sites, exits = set(), set(), defaultdict(set)
    depth = 0
    while pending:
        pc, stack = pending.pop()
        if (pc, stack) in seen:
            continue
        require(pc in steps and owner(pc) in SOUND, f"Unowned sound work at ${pc:X}")
        require(0 < len(stack) <= 11, f"Unbounded sound calls at ${pc:X}")
        seen.add((pc, stack))
        sites.add(pc)
        depth = max(depth, len(stack))
        s = steps[pc]
        if pc == 0xBA1FA:
            require(len(stack) >= 2 and stack[-1] == 0xB9EEE, "Unexpected discarded return")
            stack = stack[:-1]
        if s.kind == "return":
            exits[pc].add(stack[-1])
            if len(stack) > 1:
                pending.append((stack[-1], stack[:-1]))
        else:
            pending.extend((t, stack+s.resumes(pc)) for t in s.targets)
    require(depth == 11 and sites == {p for p in steps if owner(p) in SOUND}, "Sound graph mismatch")
    landing = frame.discard_successor(steps, owner)
    require(landing == 0xBA1FC and exits[landing] == {0xB9962, 0xB9A34, 0xB9AAA, 0xB9B5E, 0xB9BB6},
            "Incorrect outer reader returns")
    return exits


def check_sites(steps, path):
    """Match all executable declarations, not just visited addresses."""
    sites, gates, resumes, helpers, blocked = {}, {}, {}, {}, {}
    windows, joins = {}, set()
    for line in path.read_text(encoding="ascii").splitlines():
        tag, pc, *values = line.split()
        if tag == "join":
            triple = tuple(int(n, 16) for n in (pc, *values))
            require(triple not in joins, "Duplicate helper join")
            joins.add(triple)
            continue
        tables = {"window": windows, "site": sites, "entry": gates, "resume": resumes, "helper": helpers, "blocked": blocked}
        require(tag in tables, "Bad registry row")
        index = tables[tag]
        pc = int(pc, 16)
        require(pc not in index, f"Duplicate {tag} at ${pc:X}")
        index[pc] = tuple(int(x, 16) for x in values)
    require(resumes == {0x5A90: (IRQ_RETURN,), 0xDDB0: (0xDDCE,)}, "Bad original returns")
    require(gates == external_entries(steps), "Original caller registry mismatch")
    require(set(sites) == {p for p in steps if owner(p)}, "Instruction start registry mismatch")
    if 0x206 in steps:
        require(set(blocked) == RESERVED - sites.keys() and not any(blocked.values()),
                "Unchecked operand, odd address or data gap")
        targets = {t for p in sites if steps[p].kind in ("call", "indexed call", "jump", "conditional")
                   for t in steps[p].targets if not owner(t)}
        exits = {t: tuple(sorted(frame.paths(steps, t, stop=sites)[2])) for t in targets}
        require(helpers == exits and all(exits.values()), "Incorrect original helper returns")
        require(joins == frame.helper_joins(steps, sites), "Unexpected helper join")
        require(windows == frame.window_map(steps, owner), "Window crossing mismatch")
    kinds = {"next": 0, "conditional": 1, "jump": 2, "indexed jump": 2,
             "call": 3, "indexed call": 3, "return": 4, "interrupt return": 7}
    changes = {0xB98EC: -4, 0xB9900: 4, 0xB991A: -4, 0xB992E: 4,
               0x5A90: -60, 0x5B16: 60, 0x60AC: -52, 0x60F0: 52,
               0xBA430: -2, 0xBA436: 2, 0xBA4F0: -4, 0xBA4F6: 4}
    changes.update(dict.fromkeys((0x97C6, 0x97F6, 0x98C2, 0x98E6, 0x98FC, 0x993E, 0x9954), -4))
    changes.update(dict.fromkeys((0x97F0, 0x9824, 0x98F6, 0x990C, 0x9924, 0x994E, 0x9964), 4))
    changes.update({0x71D0: -4, 0x721E: 4, 0x7272: 4, 0x8EBC: -8, 0x8EDC: 8,
                    0x8EFE: -8, 0x8F20: 8, 0x902E: -32, 0x904A: 32})
    # Battle setup, a technique result and the battle mode save and
    # restore registers around a call.
    changes.update({0x08EA: -32, 0x08F2: 32, 0x2862: -4, 0x2864: -4, 0x2888: 4, 0x288A: 4,
                    0x86E8: -16, 0x870A: 16})
    for pc, observed in sites.items():
        s = steps[pc]
        flow = kinds[s.kind]
        if s.kind in ("jump", "conditional") and owner(s.targets[0]) != owner(pc):
            flow = 5 if s.kind == "jump" else 9
        if pc == 0xB660:
            flow = 8
        if pc == 0xBA1FA:
            flow = 6
        target = s.targets[0] if flow in (1, 2, 3, 5, 8, 9) else 0
        slots = len(s.targets) if s.kind.startswith("indexed") else 0
        wanted = (owner(pc), s.size, flow, target, slots, changes.get(pc, 0) & 255,
                  *(s.targets if slots else ()))
        require(wanted == observed, f"Registry mismatch at ${pc:X}: {observed} vs {wanted}")


def check_sound(steps, edges):
    expected = {pc for pc in steps if owner(pc) in SOUND}
    cases = {(p, t) for p in expected for t in (steps[p].targets or (PROBE_END,))}
    require(edges == cases, f"Missing or extra isolated transitions: {sorted(cases ^ edges)[:5]}")
    outcomes = sum(len(steps[p].targets) for p in expected if steps[p].kind == "conditional")
    returns = sum(steps[p].kind == "return" for p in expected)
    selectors = {p: len(steps[p].targets) for p in expected if steps[p].kind.startswith("indexed")}
    require((len(expected), outcomes, returns) == (1181, 328, 90) and selectors == SLOTS,
            "Changed sound inventory")
    for p in selectors:
        first = steps[p].targets[0]
        require(steps[p].targets == tuple(range(first, first+4*selectors[p], 4))
                and all(steps[t].kind == "jump" for t in steps[p].targets),
                f"Bad slot layout at ${p:X}")
    return len(expected), outcomes, returns, sum(selectors.values())


def check_foreground(rom, steps):
    # The encounter can suspend a draw and the award can suspend a
    # party scan. Neither nested routine issues a further call.
    calls = {(p, t) for p, s in steps.items() if owner(p) in GAMEPLAY and s.resumes(p)
             for t in s.targets}
    require(calls == {(0x117CC, 0x6B98), (0xF284, 0xDDB0)}, "Changed foreground nesting")
    pending, reached, exits = [0xDDB0], set(), set()
    while pending:
        pc = pending.pop()
        if pc in reached:
            continue
        reached.add(pc)
        require(0xDDB0 <= pc <= 0xDDCE and pc in steps, "Party scan left its region")
        s = steps[pc]
        require(s.kind in ("next", "conditional", "return"), "Party scan is no longer a leaf")
        if s.kind == "return":
            exits.add(pc)
        pending.extend(s.targets)
    require(exits == {0xDDCE}, "Changed party scan return")
    require(address(rom, 30*4) == 0x5A90, "Changed vertical interrupt vector")

    # Every exact 32-bit pointer to a registered entry in these images
    # is the operand of an already known absolute call. This is a scan
    # for literals, not a proof about computed addresses.
    for entry in LEGACY:
        value = entry.to_bytes(4, "big")
        at = rom.find(value)
        while at != -1:
            s = steps.get(at-2)
            require(s and s.size == 6 and s.kind == "call" and s.targets == (entry,),
                    f"Unclassified entry pointer at ${at:X}")
            at = rom.find(value, at+1)


def check_static(rom, steps):
    check_foreground(rom, steps)
    frame.stack_bound(steps, rom)
    frame.check_layout(steps, rom)
    frame.check_map_exit(steps, rom, owner)
    frame.check_town_paths(steps, rom, owner)
    frame.check_helpers(rom, steps, {p for p in steps if owner(p)})
    sound_selectors.check(rom, steps)
    require(address(rom, 0xBA078) + word(rom, 0xBA07E)*address(rom, 0xBA0A2)
            == address(rom, 0xBA0AC) == 0xFFD1E0, "Ninth sound track changed")
    require(word(rom, 0xBA082) == word(rom, 0xBA0B2) == 7
            and word(rom, 0xBA084) == word(rom, 0xBA0B4) == 0
            and steps[0xBA0A6].targets == (0xBA080, 0xBA0AA)
            and steps[0xBA0B6].targets == (0xBA0CC, 0xBA0BA), "Changed second track test")
    # Account for every byte in a registered region. No orphan instruction
    # or cross-boundary operand may be hidden by a recording.
    operands = {i for pc, s in steps.items() for i in range(pc + 2, pc + s.size, 2)}
    require(not operands.intersection(steps), "Overlapping instruction boundaries")
    for lo, hi in BOUNDS.items():
        pc = lo
        while pc < hi:
            require(pc in steps, f"Missing instruction at ${pc:X}")
            pc += steps[pc].size
        require(pc == hi, f"Instruction spans end of ${lo:X}")
    for i in range(4, 0x100, 4):
        require(address(rom, i) == {4: 0x206, 0x70: 0x5C6A, 0x78: 0x5A90}.get(i, 0x200),
                f"Unexpected vector at ${i:X}")
    for pc, s in steps.items():
        for target in s.targets + s.resumes(pc):
            if owner(target) and owner(pc) != owner(target):
                if owner(pc) in SOUND and owner(target) in SOUND:
                    require(s.kind in ("jump", "call", "indexed call") or pc == 0xBA1FA,
                            f"Undeclared sound crossing at ${pc:X}")
                elif owner(target) in frame.OWNERS:
                    require(target in steps and s.kind in ("call", "jump", "conditional") and target == s.targets[0],
                            f"Undeclared crossing at ${pc:X} -> ${target:X}")
                else:
                    require(target in OWNERS, f"Static entry into interior ${pc:X} -> ${target:X}")
    for pc, target in TRANSFERS:
        require(steps[pc].targets == (target,), f"Wrong transfer at ${pc:X}")
    for pc, target in RESUMES:
        require(steps[pc].kind == "return" and any(
            target in s.resumes(call) for call, s in steps.items()), f"Missing resume at ${target:X}")
    require(steps[IRQ_RETURN].kind == "interrupt return", "Missing vertical return")

    # Five gaps are data for stereo, operator pitches, special tuning,
    # channel records and instrument/PSG settings. Three look like code
    # but have no incoming edge, including the two outward branches.
    for lo, hi in GAPS.items():
        require(not any(p in steps or p in operands for p in range(lo, hi, 2)),
                f"Unexpected code in sound gap ${lo:X}")
    require(all(address(rom, at+2) == table for at, table in (
        (0xB9C84, 0xB9CB8), (0xB9E94, 0xB9EB6), (0xBA2C6, 0xBA2DC),
        (0xBA456, 0xBA49C), (0xBA7F4, 0xBA814), (0xBA834, 0xBA818))),
        "Sound data reference changed")
    require(decode(rom, 0xBA008).targets == (0xBA8AE,) and
            decode(rom, 0xBA066).targets == (0xBAA04,) and
            all(decode(rom, p).kind == "return" for p in (0xBA00C, 0xBA150)),
            "Unlinked sound fragment changed")
    # Also scan aligned words outside the walk. Direct-looking operands
    # belong to walked instructions. $105A6 and $105C6 address six-byte
    # records at $1160E, ending before the routine at $116A4.
    data = address(rom, 0x105A8)
    require(data == address(rom, 0x105C8) == 0x1160E, "Unknown data boundary")
    # The coordinate pairs at $59E4 and the 32-byte lookup at $D0E8
    # are read as data. The unlinked tile entry at $60BE includes a
    # pointer whose last word looks like a branch.
    require(address(rom, 0x5996) == 0x59E4 and address(rom, 0x60C4) == 0x6184 and
            0xD0AC + delta(word(rom, 0xD0AC), 8) == 0xD0E8, "Changed data bounds")
    # The final row pointer at $7A52, the eight inventory keys read
    # by $CF4E and the alternate response list at $E72F also look
    # like transfers into the newly registered town code.
    require(address(rom, 0x7916) == 0x79F2 and address(rom, 0x781A) == 0x79F2 + 13*8
            and address(rom, 0xCF46) == 0xCFFE and address(rom, 0xE5A2) == 0xE72F,
            "Changed scene or town data reference")
    lookalikes = set()
    for lo, hi in REGIONS:
        for pc in range(lo, hi, 2):
            if any(lo <= pc < hi for lo, hi in GAPS.items()):
                continue
            if pc in steps or pc in operands or data <= pc < 0x116A4:
                continue
            op = word(rom, pc)
            if op >> 12 == 6 or op & 0xF0F8 == 0x50C8 or op & 0xFFBF in (0x4EB8, 0x4EB9, 0x4EBA):
                if owner(decode(rom, pc).targets[0]):
                    lookalikes.add(pc)
    # The credits reader at $78B0 advances through a stream loaded
    # at $7818. Ten aligned pairs in that stream resemble branches.
    require(address(rom, 0x781A) == 0x7A5A and not any(0x7A5A <= p < 0x7C14 for p in steps),
            "Changed credits boundary")
    # A separate, unlinked input check could also end the transition.
    # Keep it outside the map until there is evidence of a caller.
    require(decode(rom, 0x825A).targets == (0x825E,) and decode(rom, 0x825E).targets == (0x8262,)
            and decode(rom, 0x8262).targets == (0x824C, 0x8264) and decode(rom, 0x8264).kind == "return"
            and not any(p in steps for p in range(0x825A, 0x8266, 2))
            and not any(p.to_bytes(4, "big") in rom for p in (0x825A, 0x825E, 0x8262, 0x8264)),
            "Changed unlinked input check")
    # Three unused item slots before $2610 lead to the no-effect path
    # at $25DC. No flagged item selects them. The byte table ending
    # at $2C8E holds a pair that reads as a branch into enemy code.
    require(all(decode(rom, p) == Step(4, "jump", (0x25DC,)) for p in (0x2604, 0x2608, 0x260C))
            and sha256(rom[0x2C88:0x2C8E]).hexdigest() ==
            "7d3832b8f430c5417db6c990e110696d899ec78047c37be0539caa05fda1c4de",
            "Changed battle data words")
    require(lookalikes == {0x2604, 0x2608, 0x260C, 0x2C8A,
                           0x59E6, 0x60C6, 0x7A54, 0x7BAA, 0x7BB0, 0x7BB4, 0x7BB6,
                           0x7BC6, 0x7BCA, 0x7BCE, 0x7BD4, 0x7BD6, 0x7BD8, 0x8262,
                           0xD004, 0xD0E8, 0xD0EA, 0xD0EC, *range(0xE792, 0xE7A2, 2)},
            f"Changed direct-looking data words {sorted(lookalikes)}")


def callers(steps):
    """Trace inbound jumps through the table to the call that supplied the return."""
    sources = defaultdict(set)
    for pc, s in steps.items():
        for t in s.targets:
            sources[t].add(pc)
    result = defaultdict(set)
    for entry in [*GAMEPLAY, *([UPLOAD] if UPLOAD in steps else [])]:
        pending, seen = [entry], set()
        while pending:
            address = pending.pop()
            if address in seen:
                continue
            seen.add(address)
            for pc in sources[address]:
                resume = steps[pc].resumes(pc)
                if resume:
                    result[entry].update(resume)
                else:
                    pending.append(pc)
        require(result[entry], f"No caller for ${entry:X}")
    return result


def validate(steps, visits, *, probes=False):
    require(visits, "No executed edges")
    returns = callers(steps)
    unresolved = set()
    sound = sound_returns(steps) if DRIVER in steps else {}
    pairs = frame.return_pairs(steps) if 0x206 in steps else {}
    for pc, t in sorted(visits):
        error = f"Unexpected transition ${pc:X} -> ${t:X}"
        a, b = owner(pc), owner(t)
        require((pc not in RESERVED or pc in steps) and (t not in RESERVED or t in steps), error)
        if a in SOUND:
            require(pc in steps, error)
            if steps[pc].kind == "return":
                require(t in sound.get(pc, ()) or (probes and t == PROBE_END), error)
            else:
                require(t in steps[pc].targets, error)
            continue
        if a or b:
            require(pc in steps and (not b or t in steps), error)
        if pc not in steps:
            unresolved.add((pc, t))
        elif steps[pc].kind == "return":
            if a in GAMEPLAY or a == UPLOAD:
                require((probes and t == PROBE_END) or t in returns[a], error)
            elif a or b:
                require((pc, t) in RESUMES or (probes and t == PROBE_END) or t in pairs.get(pc, ()), error)
        elif steps[pc].kind == "interrupt return":
            require((pc == IRQ_RETURN and t in steps) or
                    (probes and pc in (IRQ_RETURN, 0x5C6A) and t == PROBE_END), error)
        elif t not in steps[pc].targets:
            require(not a and not b and steps[pc].kind.startswith("indexed "), error)
            unresolved.add((pc, t))
        elif b in LEGACY and a != b:
            require(t == b or pc in ENTRIES.get(b, {}).get(t, ()), error)
    return unresolved


def census(steps, visits, partial):
    unresolved = validate(steps, visits, probes=True)
    executed = {pc for pc, _ in visits}
    rows = []
    missing = (TRANSFERS | RESUMES) - visits
    for entry in GAMEPLAY:
        body = {pc for pc in steps if owner(pc) == entry}
        exits = {pc for pc in body if steps[pc].kind == "return" or
                 (steps[pc].kind == "jump" and owner(steps[pc].targets[0]) != entry)}
        branches = {(pc, t) for pc in body if steps[pc].kind == "conditional"
                    for t in steps[pc].targets}
        require(partial or (exits | {entry}) <= executed,
                f"Missing entry or exit at ${entry:X}: {sorted((exits | {entry}) - executed)}")
        require(partial or (body <= executed and branches <= visits),
                f"Incomplete conditional or site coverage at ${entry:X}")
        rows.append((entry, len(body & executed), len(body), len(branches & visits),
                     len(branches), len(exits & executed), len(exits)))
    if not partial:
        require(not missing, f"Missing calls, resumes or tail: {sorted(missing)}")
        # This is a set of edges. Check connectivity, but leave the exact
        # sequence and matching of individual calls to lockstep.
        graph = defaultdict(set)
        for pc, target in visits:
            if owner(pc) in GAMEPLAY:
                graph[pc].add(target)
                # A call to any other routine, converted or not, resumes here.
                if owner(target) != owner(pc):
                    graph[pc].update(steps[pc].resumes(pc))
        pending, reached = list(GAMEPLAY), set()
        while pending:
            pc = pending.pop()
            if owner(pc) in GAMEPLAY and pc not in reached:
                require(pc in graph, f"No instruction completion at ${pc:X}")
                reached.add(pc)
                pending.extend(graph[pc])
        require(reached == graph.keys(), "Disconnected visits in registered routine")
    return rows, len(unresolved)


def pairs(path):
    with path.open(encoding="ascii") as file:
        for i, line in enumerate(file, 1):
            fields = line.split()
            require(len(fields) == 2 and all(re.fullmatch("[a-fA-F0-9]{1,8}", f) for f in fields),
                    f"{path}:{i}: expected two hexadecimal addresses")
            a, b = (int(f, 16) for f in fields)
            require(not (a | b) & 1 and max(a, b) < 0x1000000,
                    f"{path}:{i}: unaligned or non-physical address")
            yield a, b


def check_registry(rows):
    ranges = list(rows)
    require(len(ranges) == len(BOUNDS) and dict(ranges) == BOUNDS,
            "Unexpected, missing, duplicate or incomplete registered routine")


def read_rom(path, name):
    rom = path.read_bytes()
    require(sha1(rom).hexdigest() == RELEASES[name], f"Expected {name} image")
    return rom


def balance(entry, row, starts, finishes, discarded, cancelled, active):
    """Keep cancellation, command discard and still-live work disjoint."""
    entered, _, exited, dropped, reset = row
    require(entered == starts, f"Unmatched entries at ${entry:X}")
    require(exited == finishes, f"Unmatched exits at ${entry:X}")
    require(dropped == discarded, f"Unmatched discarded call at ${entry:X}")
    require(reset == cancelled, f"Unmatched reset at ${entry:X}")
    require(entered == exited+dropped+reset+active, f"Unbalanced calls at ${entry:X}")


def check_retirements(visits, observed):
    require({(key,): (row[1],) for key, row in visits.items()} == observed,
            "Retirement totals disagree with original")


def restart_cancellations(owner, transfers):
    """One desk restart abandons the root, the room and its service.
    Count only registered owners. A fresh root starts on the jump.
    """
    n = transfers.get((0xB660, 0x206), 0)
    return {key: n for p in (0x206, 0x8266, 0xAEE4) if (key := owner(p))}


def counts(steps, folder, *, battle=False):
    """Validate the live inventory by stable owner and actual transfer."""
    edges = set(pairs(folder / "edges.txt"))
    if edges:
        require(not validate(steps, edges), "Unresolved registered transfer")

    def table(name, keys, fields):
        result = {}
        for line in (folder / name).read_text(encoding="ascii").splitlines():
            row = line.split()
            require(len(row) == keys + fields, f"Bad {name} row")
            key = tuple(int(n, 16) for n in row[:keys])
            values = tuple(int(n) for n in row[keys:])
            require(key not in result and min(values) >= 0, f"Bad {name} counts")
            result[key] = values
        return result

    visits = {key: values for (key,), values in table("executions.txt", 1, 5).items()}
    require(visits.keys() == OWNERS, "Missing owner counts")
    totals = {key: n for key, (n,) in table("transfers.txt", 2, 1).items()}
    frame.check_choices(steps, edges, totals, table("selectors.txt", 3, 1),
                        table("original-selectors.txt", 3, 1))
    expected = set()
    for p, t in edges:
        if not owner(p) and not owner(t):
            s = steps[p]
            require(s.kind == "conditional" and owner(s.targets[0]) and s.targets[1] == t,
                    "Unexpected original-only edge")
        elif not owner(p) or steps[p].kind in ("call", "indexed call", "return", "interrupt return") or p == 0xBA1FA:
            expected.add((p, t))
        elif steps[p].kind in ("jump", "conditional") and owner(p) != owner(t):
            expected.add((p, t))
    require(expected == totals.keys() and all(totals.values()), "Transfer inventory mismatch")
    starts, finishes = defaultdict(int), defaultdict(int)
    starts[0x200] = 1
    irqs = defaultdict(int)
    for (p, t), (n,) in table("interrupts.txt", 2, 1).items():
        require(p in steps and t == 0x5A90 and n > 0, "Invalid interrupt acceptance")
        irqs[p] += n
        starts[t] += n
    # A discarded command has either returned through the outer reader
    # or is suspended at its return instruction, even inside an interrupt.
    pending = totals.get((0xBA1FA, 0xBA1FC), 0) - sum(
        count for (pc, _), count in totals.items() if pc == 0xBA1FC)
    active = frame.active_calls(steps, owner, folder/"active.txt", irqs,
                                pending_discards=pending, transfers=totals)
    for (p, t), n in totals.items():
        kind = steps[p].kind
        if kind in ("call", "indexed call", "jump", "conditional") and owner(t):
            starts[owner(t)] += n
        if p != 0xB660 and kind in ("return", "jump", "conditional", "interrupt return") and owner(p):
            finishes[owner(p)] += n
        if kind == "interrupt return":
            irqs[t] -= n
    require(not any(irqs.values()), "Unmatched interrupt or wrong return")
    check_retirements(visits, table("observed.txt", 1, 1))
    resets = restart_cancellations(owner, totals)
    for entry, (entered, executed, exited, dropped, cancelled) in visits.items():
        observed = {p for p, _ in edges if owner(p) == entry}
        require(bool(executed) == bool(observed) and executed >= len(observed),
                f"Retirements disagree at ${entry:X}")
        # Hardware reset is outside the recording format. The service
        # restart is a normal recorded jump, with no ordinary exits.
        discarded = totals.get((0xBA1FA, 0xBA1FC), 0) if entry == COMMAND else 0
        balance(entry, visits[entry], starts[entry], finishes[entry], discarded, resets.get(entry, 0), active[entry])
        if battle and entry in LEGACY:
            require(entered == exited+dropped and executed >= entered > 0,
                    f"Missing battle conversion, completion or exit at ${entry:X}")
    if battle:
        require(visits[COMMAND][3] and sum(n for (p, _), n in totals.items() if p == 0xBA1FC)
                == visits[COMMAND][3], "Missing outer return")
    return visits


SOUND_PROBES = ("dispatch", "returns", "restore", "faults", "requests", "board", "systems")


def edge_identity(path, *programs):
    """Tie the edge file to the drivers and binaries which produced it."""
    return {Path(p).name: sha256(Path(p).read_bytes()).hexdigest() for p in (path, *programs)}


def frame_streams(folder):
    return [folder / (lane + "." + suffix) for suffix in ("bin", "path", "txt")
            for lane in ("reference", "native")]


def record_frame(path, checked, *programs):
    """Seal the in-memory observations actually compared by the producer."""
    identity = edge_identity(path, *programs)
    for file, data in zip(frame_streams(path.parent), checked, strict=True):
        require(data and file.read_bytes() == data, f"Changed frame output {file}")
        identity[file.name] = sha256(data).hexdigest()
    with path.with_suffix(".json").open("x", encoding="ascii") as f:
        json.dump(identity, f, indent=2)


def check_frame(path, *programs):
    files = frame_streams(path.parent)
    verified = check_edges(path, *programs, *files)
    for reference, native in zip(files[::2], files[1::2], strict=True):
        require(reference.stat().st_size and verified[reference.name] == verified[native.name],
                f"Different or empty frame pair at {reference}")
    return verified


def record_edges(path, *programs):
    with path.with_suffix(".json").open("x", encoding="ascii") as f:
        json.dump(edge_identity(path, *programs), f, indent=2)


def check_edges(path, *programs):
    saved = json.loads(path.with_suffix(".json").read_bytes())
    require(saved == edge_identity(path, *programs), f"Stale edge evidence at {path}")
    return saved


def check_console(steps, visits):
    """Check every regular outcome and at least one real caller per return."""
    require(not validate(steps, visits, probes=True), "Unknown sound probe transfer")
    sites = {p for p in steps if owner(p) in SOUND}
    reached = {p for p, _ in visits if p in sites}
    require(reached == sites, f"Sound sites only seen in isolation: {sorted(sites-reached)}")
    required = {(p, t) for p in sites for t in steps[p].targets}
    require(required <= visits, f"Missing console sound outcomes: {sorted(required-visits)}")
    returns = {p for p in sites if steps[p].kind == "return"}
    real = {p for p, t in visits if p in returns and t != PROBE_END}
    require(real == returns, f"Missing actual caller returns: {sorted(returns-real)}")
    require({t for p, t in visits if p == 0xBA1FC} == {0xB9962, 0xB9A34, 0xB9AAA, 0xB9B5E, 0xB9BB6},
            "Incomplete outer return observations")
    return (len(reached), sum(steps[p].kind == "conditional" for p, _ in required),
            len(real), sum(steps[p].kind.startswith("indexed") for p, _ in required))


def console_visits(folder, release):
    visits = set()
    for mode in SOUND_PROBES:
        path = folder / ("sound-" + mode) / release / "edges.txt"
        current = set(pairs(path))
        require(current and any(owner(p) in SOUND for p, _ in current), f"Missing {mode} probe edges")
        visits.update(current)
    return visits


def summarize(rom, steps):
    candidates = {address(rom, i) for i in range(4, 0x100, 4)}
    indexed_sites = 0
    slots = 0
    unbounded = 0
    for pc, s in steps.items():
        if s.kind == "call":
            candidates.update(s.targets)
        if not s.kind.startswith("indexed"):
            continue
        indexed_sites += 1
        slots += len(s.targets)
        require(s.targets, f"Unclassified dispatch at ${pc:X}")
        for target in s.targets:
            slot = steps[target]
            candidates.add(slot.targets[0] if slot.kind == "jump" else target)
        # Count as bounded only if an immediately preceding word mask on
        # the same register puts every index in the table. A conservative
        # count leaves the other cases for a later data-flow analysis.
        index = word(rom, pc + 2) >> 12
        if word(rom, pc) & 63 != 59 or word(rom, pc - 4) != 0x0240 + index:
            unbounded += 1
            continue
        base = pc + 2 + delta(word(rom, pc + 2), 8)
        mask = word(rom, pc - 2)
        if any(base + i not in s.targets for i in range(mask + 1) if i & mask == i):
            unbounded += 1

    sites = sum(bool(owner(pc)) for pc in steps)
    outside = sum(not owner(p) for p in candidates)
    returns = sum(s.kind.endswith("return") for s in steps.values())
    require(candidates >= GAMEPLAY.keys() | {DRIVER, REQUEST, READER}, "Missing registered entry in walk")
    return [
        "# 68000 conversion coverage",
        "",
        "Generated by [the coverage checker](../tools/coverage.py) for both US releases.",
        "",
        "## ROM static",
        "",
        f"The walk starts at the vectors and finds {len(steps):,} instruction sites.",
        f"The registry owns {sites:,} sites. The original processor still owns {len(steps)-sites:,}."
        if len(steps) > sites else f"The registry owns all {sites:,}. None is left to the original processor.",
        "The walk follows direct calls, return sites, conditional paths and executable",
        f"tables. It identifies {len(candidates):,} distinct destinations from vectors,",
        f"calls and table slots. {outside:,} are outside the registry." if outside else
        "calls and table slots. All are inside the registry.",
        "Several can belong to one routine.",
        "",
        f"The walk finds {indexed_sites} indirect calls and jumps with {slots} candidate targets.",
        "For example, the dispatch at `$EFDC` reaches the branches at `$EFF4` and",
        "`$EFF8` that lead to experience and money. The encounter and experience routines",
        "resume after calls at `$117D2` and `$F288`. The money routine continues at `$F4BE`,",
        "the shared battle cleanup.",
        "",
        f"**Unknown.** At {unbounded} dispatches the local mask check alone cannot prove",
        f"the full selector range. {returns:,} return sites read their targets from the stack.",
        "The walk cannot establish every stack value or rule out other code outside",
        "the two studied regions. Sound RAM has its own [walk](../tools/drum_walk.py).",
        "",
        "## ROM run",
        "",
        "Each pair counts distinct observed sites or outcomes against the walk.",
        "These totals cover directed probes and their immediate transfers only.",
        "The replay suite checks live edges touching the registry separately.",
        "A site can be visited many times.",
        "",
        "| Release | Entry | Work | Sites | Conditional outcomes | Exits |",
        "| --- | --- | --- | ---: | ---: | ---: |",
    ]


def report(images, registry, traces, partial=False):
    check_registry(pairs(registry))
    require(not traces[0].samefile(traces[1]), "Use separate visit files per release")
    work = ("Random draw", "Encounter check", "Experience", "Money")
    baseline = None
    gaps = []
    sound_rows = []
    frame_rows = []
    for name, path, trace in zip(RELEASES, images, traces, strict=True):
        rom = read_rom(path, name)
        steps = walk(rom)
        check_static(rom, steps)
        check_sites(steps, Path(str(registry)+".sites"))
        isolated = registry.parent.parent / ("isolated-" + name.replace(" ", "-") + ".edges")
        isolated_counts = check_sound(steps, set(pairs(isolated)))
        loader = registry.parent.parent / ("loader-" + name.replace(" ", "-") + ".edges")
        require(set(pairs(loader)) == {(pc, t) for pc in steps if owner(pc) == UPLOAD
                                       for t in (steps[pc].targets or (PROBE_END,))},
                "Missing isolated loader transition")
        console = console_visits(registry.parent.parent, name.replace(" ", "-"))
        live_counts = check_console(steps, console)
        require(live_counts == isolated_counts, "Incomplete console sound coverage")
        sound_rows.append((name, *isolated_counts))
        results = []
        for lot in frame.TOTALS:
            pc_set = frame.starts(steps, lot)
            expected = {(p, t) for p in pc_set for t in (steps[p].targets or (PROBE_END,))}
            proof = registry.parent.parent / ("frame-"+lot) / name.replace(" ", "-") / "visits.edges"
            actual = list(pairs(proof))
            require(len(actual) == len(expected) and set(actual) == expected, f"Incomplete {lot} evidence")
            outcomes = sum(len(steps[p].targets) for p in pc_set if steps[p].kind == "conditional")
            slots = sum(frame.DISPATCH.get(p, 0) for p in pc_set)
            exits = sum(steps[p].kind.endswith("return") for p in pc_set)
            results.append((lot, len(pc_set), outcomes, slots, exits, len(expected)))
        require(not frame_rows or frame_rows == results, "Frame proof differs by cartridge")
        frame_rows = results
        if baseline is None:
            baseline = steps
            lines = summarize(rom, steps)
        else:
            require(steps == baseline, "Control flow differs between releases")
        visits = set(pairs(trace))
        rows, unresolved = census(steps, visits, partial)
        for label, (pc, n, body, b, branches, e, exits) in zip(work, rows, strict=True):
            outcomes = f"{b}/{branches}" if branches else "None"
            lines.append(f"| {name} | `${pc:X}` | {label} | {n}/{body} | {outcomes} | {e}/{exits} |")
        gaps.append(f"{name} has {unresolved} unclassified edges in the directed probes.")
    if partial:
        lines.insert(2, "**Partial observation. No completeness check.**\n")
    lines.extend(["", *gaps, "An unclassified edge into a registered region fails the check.",
                  "The runtime separately checks the return address and interrupted call stack."])
    lines.extend(["", "## Sound", "",
                  "**ROM run.** The isolated loader at `$5DB8` covers all 20 sites, four",
                  "branch outcomes and the return on both releases. The [drum comparison](../tests/drum_trial.cpp)",
                  "checks the separate sound RAM program against the original processor.",
                  "The [static walk](../tools/drum_walk.py) starts at reset and checks",
                  "93 instruction starts and 106 edges independently of the 68000 count.", "",
                  "**ROM static.** The independent stack walk follows the declared tables, both",
                  "sides of each branch and actual return slots, including the discard at",
                  "`$BA1FA`. It reaches eleven concurrent sound calls including the driver",
                  "entry. This bound assumes intact return slots and the five stated tables.",
                  "The [registry](../src/game/registry.h) excludes eight gaps. Three look like",
                  "code without a mapped entry. Five contain data referenced by the driver.",
                  "", "**ROM run.** The [isolated pair](../tests/bounded.py) drives each sound",
                  "instruction with synthetic inputs and compares every strobe and CPU boundary.",
                  "It checks exit kind, target, resume and stack movement at every site.",
                  "The seven [console probes](../tests/music.cpp) must independently reach",
                  "the same totals, including one actual caller for each return and all five",
                  "outer resumes. No site is left to the isolated proof alone. These are",
                  "directed results, including forced flags and synthetic track states.",
                  "Live replays validate each observed transition against the walk.", "",
                  "**ROM static.** The [selector check](../tools/sound_selectors.py) follows",
                  "200 track records in 79 nonempty selections. Their streams use five",
                  "stereo modes. Directed checks exercise all seven slots in both tables.",
                  "The two control slots cover the values from the checked queue sources.",
                  "The comparisons alone would admit two more numbers. See the",
                  "[limits of this check](development.md#sound-selector-bounds).", "",
                  "| Release | Sites | Conditional outcomes | Returns | Selector slots |",
                  "| --- | ---: | ---: | ---: | ---: |"])
    for name, sites, branches, exits, slots in sound_rows:
        lines.append(f"| {name} | {sites}/{sites} | {branches}/{branches} | {exits}/{exits} | {slots}/{slots} |")
    lines.extend(["", "## Frames, display, startup, saves, menus, exploration, towns and battles", "",
                  "**ROM run.** Each US release must independently reach these exact totals in",
                  "the [isolated comparison](../tests/frame/check.py). Each outcome is a distinct",
                  "source and next address. A forced return to the test stop counts once.",
                  "The counts include both sides of each condition, every indexed slot and",
                  "paths outside normal play. They measure instruction behavior on a test bus.",
                  "The [directed console checks](../tests/frame/directed.cpp) and live routes",
                  "separately test callers, device waits, interrupts and saves.", "",
                  "The [local suite](development.md#final-verification) has 147 cases including",
                  "the 24 cartridge-free checks. All 50 groups below precede `gameplay`.",
                  "Text, window, layout, fields, dialogs, inventory, techniques and equipment",
                  "account for 4,494 sites, 1,206 conditional outcomes, 185 ordered slots",
                  "and 283 returns per release. Exploration adds 3,094 sites, 1,062",
                  "conditional outcomes, 69 choices and 179 returns. Towns and events add",
                  "3,567 sites, 852 outcomes, 273 slots and 422 returns. Battles, scene",
                  "figures and the ending add 4,067 sites, 1,058 outcomes, 190 slots and",
                  "233 returns. The [suite runner](../tools/test_suite.py)",
                  "checks both sets of proof files again before packaging. See the",
                  "[scheduling costs and dependencies](development.md#every-conversion-milestone).", "",
                  "| Group | Sites | Conditional outcomes | Indexed slots | Return sites | All outcomes |",
                  "| --- | ---: | ---: | ---: | ---: | ---: |"])
    totals = tuple(map(sum, zip(*(row[1:] for row in frame_rows))))
    for label, *row in [*frame_rows, ("Total per release", *totals)]:
        lines.append("| " + label.replace("_", " ").capitalize() + " | " + " | ".join(f"{n:,}" for n in row) + " |")
    lines.extend(["", "**ROM static.** The [independent walk](../tools/frame_walk.py) checks 77",
                  "indexed transfers, including seven modes spaced eight bytes apart, 69 object",
                  "slots with 64 landings, four irregular tile outputs and 117 panel slots",
                  "with 75 distinct handlers. The twelve field tables have 68 ordered",
                  "slots including the two discard branches. The 25 exploration tables",
                  "have 69 slots and 55 distinct landings. Towns and interactions add",
                  "24 tables, 273 slots and 255 unique landing addresses. Battles and scenes",
                  "add 39 tables, 190 slots and 160 unique landings. The active return",
                  "stack is bounded by ten foreground levels including startup plus twelve",
                  "interrupt levels including the sound driver. The count assumes the checked",
                  "table bounds and intact return slots. See [the limits](development.md#frame-verification).",
                  "", "**ROM run.** A recording can end in a wait or an interrupt. The checker",
                  "reconciles entries and exits with the frames still active at the last",
                  "instruction. It checks each observed selector against the data the game",
                  "read and each interrupt against the actual resume address."])
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("rev_a", "first", "registry", "rev_a_edges", "first_edges"):
        parser.add_argument(arg, type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--partial", action="store_true", help="Show incomplete development visits")
    args = parser.parse_args()
    try:
        text = report((args.rev_a, args.first), args.registry,
                      (args.rev_a_edges, args.first_edges), args.partial)
        if args.output:
            args.output.write_text(text, encoding="utf-8", newline="\n")
        else:
            print(text, end="")
    except (ValueError, OSError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
