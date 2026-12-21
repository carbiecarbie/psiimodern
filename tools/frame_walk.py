"""Independent frame ownership and control-flow checks on the two US images."""
from functools import lru_cache
from collections import defaultdict

# Half-open ownership spans in cartridge space. The order of the records
# in the executable has no meaning. Exclude each data gap explicitly.
# Map from the cartridge. The mode loop shares its startup
# slot's owner. These ranges label decoded starts and grant no entry.
MAP_RANGES = ((0xA6E, 0x14EE), (0x36CC, 0x4CFC), (0x55A2, 0x58B2),
              (0x6D9C, 0x72B0), (0x7C14, 0x7E02), (0x7E02, 0x8266),
              (0x8BBA, 0x937A), (0x11808, 0x118F4))
MAP_TABLES = {
    0x36DE: 2, 0x3B00: 3, 0x3BC6: 3, 0x3D8A: 3, 0x3F4E: 3, 0x3F9A: 3,
    0x3FE6: 3, 0x4294: 3, 0x455A: 3, 0x47D6: 3, 0x4822: 3, 0x486E: 3,
    0x48BA: 3, 0x4906: 2, 0x4B2E: 3, 0x4BB6: 3, 0x4C3E: 3, 0x4CC6: 1,
    0x55AE: 2, 0x55EA: 2, 0x5622: 2, 0x5682: 2, 0x56CE: 4, 0x576A: 4, 0x5810: 3,
}


# Counts include every slot, even aliases. The saved service phase
# includes the opening request, so its first table handler uses raw 2.
TOWN_RANGES = ((0x8266, 0x84CC), (0xAEE4, 0xD13A), (0xD7BE, 0xDDB0), (0xDDD0, 0xEADA))
# Slots, mask, signed displacement. D1 holds phases, speakers and the last event type.
TOWN_TABLES = {
    0xAF24: (19, 124, 2), 0xAF7A: (4, 28, -2), 0xB01E: (11, 60, -2), 0xB0F6: (3, 12, 2),
    0xB3F8: (14, 60, 20), 0xB674: (8, 60, 20), 0xB836: (11, 60, 20), 0xBA62: (11, 60, 24),
    0xBBF8: (11, 60, 24), 0xBD8E: (17, 124, 24), 0xC04A: (6, 28, -2), 0xC144: (17, 124, 24),
    0xC3A4: (10, 60, 20), 0xC4FC: (5, 60, 20), 0xC64E: (15, 60, 20), 0xC8AE: (6, 60, -2),
    0xC96E: (7, 28, -2), 0xCA7C: (6, 60, 36), 0xCBD4: (4, 28, -2), 0xCC50: (10, 60, -2),
    0xCEEE: (6, 28, -2), 0xD86E: (4, 12, 6), 0xD8A2: (65, 508, 2), 0xE998: (3, 124, -2),
}
TOWN_READS = ((0xAEF6, 0xAEFC), (0xAF04, 0xAF08), (0xAF1A, 0xAF1E), (0xB0EC, 0xB0F0),
              (0xD862, 0xD868), (0xD88E, 0xD89C), (0xE986, 0xE992))


def town_first(pc):
    if pc in (0xAF24, 0xB0F6, 0xD86E, 0xD8A2):
        return 0
    # The four store exits fall through the branch at offset zero.
    # Its indexed form is exercised separately in isolation.
    return 1 if pc in (0xBA62, 0xBBF8, 0xBD8E, 0xC144, 0xE998) else 2


# Battle, scene and ending code. Each object phase reads its own word
# and shifts only the low byte. Other selections give the index
# register, slot count, mask, displacement and first raw index.
BATTLE_RANGES = ((0x796, 0x9BA), (0x180A, 0x36CC), (0x4CFC, 0x55A2), (0x7590, 0x79F2),
                 (0x84CC, 0x88E6), (0xDDB0, 0xDDD0), (0xEADA, 0xF270), (0xF328, 0xF5A4))
BATTLE_PHASES = {
    0x1810: 2, 0x1888: 2, 0x196A: 2, 0x1A02: 2, 0x1A62: 2, 0x1AD0: 4, 0x28A4: 2,
    0x28F8: 2, 0x2930: 2, 0x296A: 5, 0x316C: 2, 0x31C2: 2, 0x3224: 2, 0x3256: 2,
    0x4D02: 4, 0x4DE4: 1, 0x4E10: 5, 0x4F14: 7, 0x5052: 2, 0x50BA: 4, 0x51BC: 2,
    0x5272: 2, 0x52CE: 2, 0x5312: 5, 0x5414: 2, 0x5458: 2, 0x54A6: 2, 0x5500: 2,
    0x5538: 2, 0x5570: 2,
}
BATTLE_TABLES = {
    0x1D4C: (0, 4, 12, 2, 0), 0x1FE6: (0, 53, 252, 12, 0), 0x2C9E: (6, 18, 124, -6, 2),
    0xEB18: (0, 3, 12, 2, 0), 0xEB2E: (1, 5, 28, -2, 1), 0xEC70: (0, 4, 12, 28, 0),
    0xEFDC: (1, 9, 60, -2, 1), 0xF44C: (1, 4, 28, -2, 1),
}
# Item keys with the battle effect flag, in slot order at $2600.
ITEM_KEYS = (*range(17, 23), *range(32, 37))
# Money also owns the cleanup shared by every battle outcome.
SPAN_OWNER = {0xF4BE: 0xF308}


GROUPS = {
    "lineup": {0x796: 0x9BA},
    "choices": {0x180A: 0x195C, 0x1964: 0x19FC, 0x19FC: 0x1AC8},
    "fighters": {0x1AC8: 0x2604, 0x2610: 0x26EA},
    "strikes": {0x26EC: 0x2B7E, 0x2B86: 0x2C6E},
    "enemies": {0x2C8E: 0x34EE, 0x350A: 0x36CC},
    "cast": {0x4CFC: 0x51A0, 0x51B6: 0x55A2},
    "ending": {0x7590: 0x79F2},
    "combat": {0x84CC: 0x88E6, 0xDDB0: 0xDDD0},
    "turns": {0xEADA: 0xEC58, 0xEC5C: 0xF270},
    "levels": {0xF328: 0xF4BE, 0xF4BE: 0xF4E8, 0xF4E8: 0xF5A4},
    "room": {0x8266: 0x8440},
    "party_desk": {0xAEE4: 0xB3A4, 0xB3B0: 0xB666},
    "treatment": {0xB666: 0xBA54},
    "shops": {0xBA54: 0xC044},
    "storage": {0xC044: 0xC4E8},
    "travel": {0xC4EE: 0xC874, 0xC8A0: 0xCBBC},
    "departures": {0xCBCE: 0xCE06, 0xCE20: 0xCFFE},
    "transactions": {0xD006: 0xD0E8, 0xD108: 0xD13A},
    "interaction": {0xD7BE: 0xD872, 0xD876: 0xDA6C, 0xDA74: 0xDDB0},
    "story": {0xDDD0: 0xDEA6, 0xDEC6: 0xE464, 0xE47C: 0xE4F8},
    "contents": {0xE4F8: 0xE6B0, 0xE7C0: 0xE8C4, 0xE97E: 0xEADA},
    "population": {0xA6E: 0xC34},
    "actors": {0x36CC: 0x39E4, 0x3AEE: 0x454A, 0x454E: 0x47C6, 0x47CA: 0x4CFC},
    "obstacles": {0x55A2: 0x58AC},
    "movement": {0x6D9C: 0x718A, 0x71D0: 0x7278},
    "exploration": {0x7C14: 0x7E02},
    "triggers": {0x7E02: 0x825A},
    "terrain": {0x8BBA: 0x9060, 0x9064: 0x9342},
    "party_graphics": {0x11808: 0x118C8},
    "inventory": {0x99D2: 0xA42E}, "techniques": {0xA42E: 0xAA6E},
    "equipment": {0xAA6E: 0xAE1C, 0xAE24: 0xAEE4},
    "layout": {0xF5AC: 0xFFD8},
    "fields": {0xFFD8: 0x10618},
    "dialogs": {0x10618: 0x10FAE, 0x10FE0: 0x110EE},
    "window": {0x937A: 0x99D2},
    "text": {0x110EE: 0x113F2, 0x116A4: 0x116BA},
    "selection": {0xD13A: 0xD610},
    "naming": {0x14EE: 0x180A},
    "disk": {0xD610: 0xD75E},
    "opening": {0x58B2: 0x59E4, 0x59FA: 0x5A90, 0x72B0: 0x7590, 0x88E6: 0x8B1A},
    "objects": {0x304: 0x5C2, 0x682: 0x796},
    "boot": {0x200: 0x2B4, **{n: n+6 for n in range(0x2B6, 0x2E6, 8)}, 0x2E6: 0x304},
    "wait": {0x6B8C: 0x6B98},
    "copies": {0x6BBE: 0x6CD8, 0x6D18: 0x6D9C},
    "interrupt": {0x5A90: 0x5D3E, 0x5D64: 0x5DB8, 0x5E1A: 0x5E6A},
    "transfers": {0x5E6A: 0x60AC},
    "tiles": {0x60AC: 0x60BE, 0x60C8: 0x61EC},
    "fade": {0x61EC: 0x63C2},
    "palette": {0x63C2: 0x63F2, 0x6430: 0x65D8, 0x66F6: 0x6790, 0x67B8: 0x694C,
                0x6AE0: 0x6B10, 0x6B58: 0x6B8C, 0x118F4: 0x11978},
}
TOTALS = {
    "lineup": 171, "choices": 181, "fighters": 818, "strikes": 404, "enemies": 686,
    "cast": 514, "ending": 277, "combat": 260, "turns": 552, "levels": 204,
    "room": 119,
    "party_desk": 503,
    "treatment": 277,
    "shops": 405,
    "storage": 308,
    "travel": 425,
    "departures": 264,
    "transactions": 85,
    "interaction": 399,
    "story": 487,
    "contents": 295,
    "population": 120, "actors": 1297, "obstacles": 185, "movement": 373,
          "exploration": 121, "triggers": 287, "terrain": 639, "party_graphics": 72,
          "inventory": 732, "techniques": 471, "equipment": 359,
          "layout": 796, "fields": 504, "dialogs": 852,
          "window": 513, "text": 267, "wait": 4, "copies": 161, "interrupt": 210, "transfers": 202, "tiles": 125,
          "fade": 158, "palette": 343, "boot": 57, "objects": 282, "opening": 422,
          "disk": 127, "naming": 236, "selection": 314}
BOUNDS = {lo: hi for spans in GROUPS.values() for lo, hi in spans.items()}
ANCHORS = {
    "lineup": (0x796,), "choices": (0x180A, 0x19FC), "fighters": (0x1AC8,),
    "strikes": (0x1AC8,), "enemies": (0x1AC8,), "cast": (0x4CFC,), "ending": (0x7590,),
    "combat": (0x84CC, 0xDDB0), "turns": (0xEADA,), "levels": (0xEADA,),
    "room": (0x8266,),
    "party_desk": (0xAEE4,),
    "treatment": (0xAEE4,),
    "shops": (0xAEE4,),
    "storage": (0xAEE4,),
    "travel": (0xAEE4,),
    "departures": (0xAEE4,),
    "transactions": (0xAEE4,),
    "interaction": (0xAEE4,),
    "story": (0xAEE4,),
    "contents": (0xAEE4,),
    "population": (0xA6E,), "actors": (0x36CC,), "obstacles": (0x55A2,), "movement": (0x6D9C,),
    "exploration": (0x200,), "triggers": (0x7E02,), "terrain": (0x8BBA,), "party_graphics": (0x11808,),
    "inventory": (0x99D2,), "techniques": (0x99D2,), "equipment": (0x99D2,),
    "layout": (0xF5AC,), "fields": (0xF5AC,), "dialogs": (0xF5AC,),
    "window": (0x937A,),
    "text": (0x110EE,),
    "boot": (0x200,), "objects": (0x304,), "naming": (0x14EE,),
    "opening": (0x58B2, 0x72B0, 0x88E6), "interrupt": (0x5A90, 0x5E1A),
    "transfers": (0x5E6A,), "tiles": (0x5E6A,), "fade": (0x5E6A,),
    "palette": (0x5E6A, 0x118F4), "wait": (0x6B8C,), "copies": (0x6BBE,),
    "selection": (0xD13A,), "disk": (0xD610,)
}
BYTE_OWNER = {pc: SPAN_OWNER.get(start) or max(a for a in ANCHORS[k] if a <= start)
              for k, spans in GROUPS.items() for start, end in spans.items()
              for pc in range(start, end)}
OWNERS = set(BYTE_OWNER.values())
ENVELOPES = (*MAP_RANGES, *TOWN_RANGES, *BATTLE_RANGES, (0x99D2, 0xAEE4), (0xF5AC, 0x110EE), (0x110EE, 0x116BA), (0x200, 0x796), (0x58B2, 0x6D9C), (0x88E6, 0x8BBA), (0xD13A, 0xD7BE))
# Source read, work address, first valid raw value, slot count and mask.
FIELD = {
    0x9A2A: (0x9A20, 0xDE80, 0, 5, 28), 0x9A48: (0x99EA, 0xDE58, 1, 4, 28),
    0x9AB4: (0x9AAA, 0xDE88, 0, 3, 12), 0x9B36: (0x9B02, 0xDE68, 0, 23, 508),
    0xA34C: (0xA342, 0xDE8C, 0, 2, 12), 0xA3D8: (0xA3CE, 0xDE8C, 0, 2, 4),
    0xA434: (0x99EA, 0xDE58, 1, 2, 28), 0xA456: (0xA44C, 0xDE92, 0, 2, 12),
    0xA566: (0x99EA, 0xDE58, 1, 3, 28), 0xA624: (0xA614, 0xDE66, 39, 13, 252),
    0xAA74: (0x99EA, 0xDE58, 1, 4, 28), 0xAAC2: (0x99EA, 0xDE58, 1, 5, 28),
}


def left_shift_word(op, reg, count):
    return (op >> 12 == 14 and op >> 9 & 7 == count and op >> 8 & 1 and
            op >> 6 & 3 == 1 and op >> 3 & 7 == 1 and op & 7 == reg)


def scale_by_four(op, reg):
    return left_shift_word(op, reg, 2)


def mask_register(op, reg):
    return op >> 8 == 2 and op >> 6 & 3 == 1 and op & 63 == reg


def indexed_transfer(op, *, call):
    # PC-relative with index, distinguished from an absolute transfer.
    return op >> 8 == 78 and op >> 6 & 3 == (2 if call else 3) and (op >> 3 & 7, op & 7) == (7, 3)


def check_field_tables(steps, rom):
    """Check the original data path before comparing the executable registry."""
    from hashlib import sha256

    def word(p):
        return int.from_bytes(rom[p:p+2], "big")

    def expect(ok, pc, part):
        require(ok, f"Invalid field {part} at ${pc:X}")

    landings = []
    for pc, (read, key, first, count, mask) in FIELD.items():
        reg = int(key == 0xDE58)
        load = word(read)
        size = 1 if key in (0xDE68, 0xDE66) else 3
        expect(load >> 12 == size and load >> 9 & 7 == reg and load >> 6 & 7 == 0
               and (load >> 3 & 7, load & 7) == (7, 0) and word(read+2) == key, pc, "producer")
        expect(scale_by_four(word(pc-6), reg), pc, "scale")
        expect(mask_register(word(pc-4), reg) and word(pc-2) == mask, pc, "mask")
        expect(indexed_transfer(word(pc), call=False) and word(pc+2) >> 8 == 16*reg, pc, "register")
        base = pc + 2 + int.from_bytes(rom[pc+3:pc+4], "big", signed=True)
        expect(base == (pc if reg else pc+4), pc, "base")
        slots = tuple(base+4*(i+reg) for i in range(count))
        expect(steps[pc].kind == "indexed jump" and steps[pc].targets == slots, pc, "slots")
        for p in slots:
            dest = p+2+int.from_bytes(rom[p+2:p+4], "big", signed=True)
            expect(word(p) == 0x6000 and p in steps and steps[p].kind == "jump"
                   and steps[p].targets == (dest,) and BYTE_OWNER.get(dest) == 0x99D2, p, "landing")
            landings.append(dest)
    ordered = " ".join(f"{p:x}" for p in landings).encode("ascii")
    expect(len(set(landings)) == 62 and sha256(ordered).hexdigest() ==
           "485407e19be5f70c4ce946d1662a5bcdd18005d7ee752017c7b374f261e0588a", 0x9A2A, "order")
    expect(steps[0x99EE].targets == (0x9A20, 0x99F0), 0x99EA, "phase")
    # The discard mask admits just two offsets. The following slot-sized
    # instruction is the first branch's shared exit.
    expect({(v*4) & word(0xA3D6) for v in range(65536)} == {0, 4}, 0xA3D8, "range")
    expect(0xA3E4 in steps and steps[0xA3E4].kind == "jump" and
           steps[0xA3E4].targets == (0x110C0,), 0xA3E4, "tail")
    expect(word(0xA618) == 0x400 and word(0xA61A) == 39 and
           steps[0xA61C].targets == (0xA65C, 0xA61E), 0xA624, "borrow")
    # The eligibility bit alone admits two keys beyond the table.
    records = int.from_bytes(rom[0x9B0C:0x9B10], "big")
    expect(records == 0x12D74 and word(0x9B14) == 3 and
           steps[0x9B16].targets == (0x9B96, 0x9B18), 0x9B36, "item filter")
    admitted = {i for i in range(128) if rom[records+16*i] & 8}
    for p, key, handler in ((0x9B18, 108, 0xA200), (0x9B20, 124, 0xA250), (0x9B28, 125, 0xA25E)):
        expect(word(p+2) == key and steps[p+4].targets == (handler, p+8), p, "special key")
        expect(key in admitted, p, "item flag")
        admitted.remove(key)
    expect(admitted == set(range(1, 23)) | {126, 127}, 0x9B36, "item keys")
    expect(not any(p in steps for p in range(0xAE1C, 0xAE24)), 0xAE1C, "gap")


DISPATCH = {**BATTLE_PHASES, **{p: row[1] for p, row in BATTLE_TABLES.items()}, 0x2600: 11,
            **{p: row[0] for p, row in TOWN_TABLES.items()}, **MAP_TABLES, **{p: row[3] for p, row in FIELD.items()}, 0xF5DC: 117, 0x2A8: 7, 0x326: 69, 0x14F4: 2, 0x15DC: 2, 0x1786: 2,
            0x58B8: 2, 0x592E: 2, 0x596C: 2, 0x5A00: 3, 0x5AF4: 9, 0x6136: 4,
            0xD164: 2, 0xD176: 18, 0xD1CC: 4, 0xD4FE: 5}


def require(ok, what):
    if not ok:
        raise ValueError(what)


def starts(steps, lot):
    result = set()
    for lo, hi in GROUPS[lot].items():
        pc = lo
        while pc < hi:
            require(pc in steps and pc not in result, f"Missing or duplicate {lot} start at {pc:X}")
            result.add(pc)
            pc += steps[pc].size
        require(pc == hi, f"Overrun in {lot} at {hi:X}")
    require(len(result) == TOTALS[lot], f"Unexpected {lot} census")
    return result


def paths(steps, entry, *, stop=()):
    """Walk one stack level. Cross jumps and joins, only resume after calls.
    The software restart jumps back to boot without unwinding the old mode.
    """
    pending = [entry]
    sites, calls, ends, joins = set(), set(), set(), set()
    while pending:
        p = pending.pop()
        if p in sites:
            continue
        if p in stop:
            joins.add(p)
            continue
        sites.add(p)
        s = steps[p]
        if s.resumes(p):
            pending.extend(s.resumes(p))
            calls.update(s.targets)
        elif s.kind.endswith("return"):
            ends.add(p)
        elif p != 0xB660:
            pending.extend(s.targets)
    return sites, calls, ends, joins


# An address in one of these envelopes only labels an already decoded
# instruction. It never adds instructions, entries or executable bytes.
WINDOWS = ((0x110EE, 0x116BA), (0x937A, 0x99D2), (0xF5AC, 0x110EE), (0x99D2, 0xAEE4))

def check_map_tables(steps, rom):
    """The low byte shifts, but the unscaled high byte still affects the index."""
    from hashlib import sha256

    def word(p):
        return int.from_bytes(rom[p:p+2], "big")

    found = {p: len(s.targets) for p, s in steps.items()
             if (0x36CC <= p < 0x4CFC or 0x55A2 <= p < 0x58B2) and s.kind.startswith("indexed")}
    require(found == MAP_TABLES and len(found) == 25, "Incomplete map phase inventory")
    landings = []
    for p, n in MAP_TABLES.items():
        base = p + (14 if p in (0x36DE, 0x3B00) else 6)
        require(object_phase(word, p) and indexed_transfer(word(p), call=True)
                and word(p+2) == base-p-2 and steps[p].kind == "indexed call"
                and steps[p].targets == tuple(range(base, base+4*n, 4)),
                f"Invalid map phase at ${p:X}")
        for slot in steps[p].targets:
            target = slot+2+int.from_bytes(rom[slot+2:slot+4], "big", signed=True)
            require(word(slot) >> 8 == 96 and word(slot) & 255 == 0
                    and steps[slot].kind == "jump" and steps[slot].targets == (target,),
                    f"Invalid map landing at ${slot:X}")
            landings.append(target)
    order = " ".join(f"{t:x}" for t in landings).encode("ascii")
    require(len(landings) == 69 and len(set(landings)) == 55 and sha256(order).hexdigest() ==
            "3c2a211db2ab671c58b1e400b6bf074c332a5443ecea8d8bb26f0448b48eb58e",
            "Changed map phase order")


def check_town_tables(steps, rom):
    """Check each producer, selection and alias independently of the registry."""
    from hashlib import sha256

    def word(p):
        return int.from_bytes(rom[p:p+2], "big")

    reads = b"".join(rom[lo:hi] for lo, hi in TOWN_READS)
    require(sha256(reads).hexdigest() == "f64486169a304461cdc422feb27fd96c722818d955154b650b40ff20c986daa6",
            "Changed town producer or phase adjustment")
    found = {p: len(s.targets) for p, s in steps.items() if s.kind.startswith("indexed")
             and any(lo <= p < hi for lo, hi in TOWN_RANGES)}
    require(len(found) == 24 and found == {p: row[0] for p, row in TOWN_TABLES.items()},
            "Incomplete town dispatch inventory")
    landings = []
    for p, (count, mask, disp) in TOWN_TABLES.items():
        reg = int(p not in (0xAF24, 0xB0F6, 0xD86E))
        first = int(town_first(p) != 0 and disp != 24)
        require(scale_by_four(word(p-6), reg) and mask_register(word(p-4), reg) and word(p-2) == mask
                and indexed_transfer(word(p), call=False) and word(p+2) == (reg << 12 | (disp & 255)),
                f"Changed town index at ${p:X}")
        slots = tuple(p+2+disp+4*i for i in range(first, first+count))
        require(steps[p].kind == "indexed jump" and steps[p].targets == slots and
                all((4*i & mask) == 4*i for i in range(first, first+count)), f"Wrong town slots at ${p:X}")
        for t in slots:
            target = t + 2 + int.from_bytes(rom[t+2:t+4], "big", signed=True)
            require(word(t) == 0x6000 and t in steps and steps[t].kind == "jump" and
                    steps[t].size == 4 and steps[t].targets == (target,), f"Bad town landing at ${t:X}")
            landings.append(target)
    ordered = " ".join(f"{t:x}" for t in landings).encode("ascii")
    require(len(landings) == 273 and len(set(landings)) == 255 and sha256(ordered).hexdigest() ==
            "febbd1476815a7aeed353043fd20ee38b2effe2c51a602b211888a1583cfdcee", "Changed town slot order")


def check_battle_tables(steps, rom):
    """Decode each battle selection from the cartridge, independently of the registry."""
    from hashlib import sha256

    def word(p):
        return int.from_bytes(rom[p:p+2], "big")

    def signed(p):
        return int.from_bytes(rom[p:p+2], "big", signed=True)

    found = {p: len(s.targets) for p, s in steps.items() if s.kind.startswith("indexed")
             and any(lo <= p < hi for lo, hi in BATTLE_RANGES)}
    require(found == {**BATTLE_PHASES, **{p: row[1] for p, row in BATTLE_TABLES.items()}, 0x2600: 11},
            "Incomplete battle dispatch inventory")
    tables = {}
    for p, n in BATTLE_PHASES.items():
        require(object_phase(word, p) and indexed_transfer(word(p), call=True) and word(p+2) == 4,
                f"Invalid battle phase at ${p:X}")
        tables[p] = tuple(range(p+6, p+6+4*n, 4))
    for p, (reg, n, mask, disp, first) in BATTLE_TABLES.items():
        require(scale_by_four(word(p-6), reg) and mask_register(word(p-4), reg) and word(p-2) == mask
                and indexed_transfer(word(p), call=False) and word(p+2) == (reg << 12 | (disp & 255))
                and all((4*i & mask) == 4*i for i in range(first, first+n)),
                f"Changed battle index at ${p:X}")
        tables[p] = tuple(p+2+disp+4*i for i in range(first, first+n))
    # Items with the effect flag below key 32 use the first base, the
    # rest below 54 the second. The flag admits no other key below 54.
    items = int.from_bytes(rom[0x257C:0x2580], "big")
    keys = [k for k in range(54) if rom[items+16*k] & 16]
    # The jump adds D0 to A2 with no displacement.
    jump, extension = word(0x2600), word(0x2602)
    require(word(0x2582) == 0x0811 and word(0x2584) == 4 and word(0x2590) == 32 and word(0x259C) == 54
            and scale_by_four(word(0x25FA), 0) and mask_register(word(0x25FC), 0) and word(0x25FE) == 508
            and jump >> 3 == 0x4EF0 >> 3 and jump & 7 == 2 and not extension and
            keys == list(ITEM_KEYS), "Changed item effect selection")
    tables[0x2600] = tuple(int.from_bytes(rom[0x258A if k < 32 else 0x2596:][:4], "big") + 4*k
                           for k in keys)
    landings = []
    for p, slots in tables.items():
        require(steps[p].targets == slots, f"Wrong battle slots at ${p:X}")
        for t in slots:
            target = t + 2 + signed(t+2)
            require(word(t) == 0x6000 and steps[t].kind == "jump" and steps[t].targets == (target,),
                    f"Bad battle landing at ${t:X}")
            landings.append(target)
    ordered = " ".join(f"{t:x}" for t in landings).encode("ascii")
    require(len(landings) == 190 and len(set(landings)) == 160 and sha256(ordered).hexdigest() ==
            "1a5a1b1f87c3e0284bdcf18bd4e1038e17c7e3356ba26d2c324952f0f94de5d7", "Changed battle slot order")
    # Each object writes only phases inside its own table. Two slots each
    # of the objects at $4E10 and $4F14 are written only by event code
    # outside them, such as $EA0E.
    for p, n in BATTLE_PHASES.items():
        body = set().union(*(paths(steps, slot)[0] for slot in tables[p]))
        phases = {0} | {word(q+2) for q in body if word(q) == 0x317C and word(q+4) == 34}
        require(phases <= set(range(n)) and
                set(range(n)) - phases == {0x4E10: {1, 2}, 0x4F14: {1, 6}}.get(p, set()),
                f"Changed battle phase writers at ${p:X}")
    # Bind all operands, including every phase and status write.
    sites = sorted(q for lot in BATTLE_LOTS for q in starts(steps, lot))
    program = b"".join(rom[q:q+steps[q].size] for q in sites)
    require(len(sites) == 4067 and sha256(program).hexdigest() ==
            "b643987123c1996d735caab0130646bcc92db1cd77f110aa98dd25bd22e52ecf", "Changed battle program")


BATTLE_LOTS = ("lineup", "choices", "fighters", "strikes", "enemies", "cast", "ending", "combat",
               "turns", "levels")


def former(steps, owned):
    """Registered code before the battles. Earlier proofs of mixed
    paths keep their meaning on this part of the program.
    """
    return owned - {p for lot in BATTLE_LOTS for p in starts(steps, lot)}


def town_stack_safe(op, kind, *, pc=None, last=None):
    """Whitelist the addressing forms used here, independently of helper_stack.
    Calls and returns are accounted by the graph. No local use of A7
    may change the supervisor slot. Unknown families require review.
    """
    group, high, operation = op >> 12, op >> 9 & 7, op >> 6 & 7
    mode, low = op >> 3 & 7, op & 7
    if group == 6:
        branch = op >> 8 & 15
        return kind == {0: "jump", 1: "call"}.get(branch, "conditional")
    if group == 7:
        return not op & 0x100 and kind == "next"
    if group == 5 and operation == 7 and mode == 1:
        return kind == "conditional"  # loop counter is a data register
    if group == 4 and op == 0x4E75:
        return kind == "return"
    if 1 <= mode <= 6 and low == 7:
        return False
    if group == 4 and op >> 6 == 0x13A:
        return kind == "call"
    if group == 4 and op >> 6 == 0x13B:
        return kind in ("jump", "indexed jump")
    if kind != "next":
        return False
    if group in (1, 2, 3):
        # The destination extension follows the source's extensions.
        if operation == 6 and (last is None or last >> 12 == 15):
            return False
        return high != 7 or operation == 0
    if group == 4:
        if op & 0xF1C0 == 0x41C0:  # address calculation
            return high != 7
        if op >> 8 == 0x4A:
            return operation < 3
        if op >> 8 == 0x48:
            return mode == 0 and operation in (2, 3)  # sign extension only
        # Write the user pointer or the supervisor interrupt mask.
        if op >> 3 == 0x9CC:
            return pc == 0xB65E and low == 0
        return op >> 6 == 0x11B and op & 63 == 60 and last in (0x2500, 0x2700)
    if group == 5:
        return operation not in (3, 7)
    if group == 13 and operation == 3:
        return high != 7  # word added to an address register
    if group in (9, 13):
        return (operation in (1, 2, 5, 6) and mode != 1)
    if group in (8, 12):
        return operation == 3
    if group == 11:
        return operation in (0, 1)
    if group == 14:
        return operation in (1, 5) and mode == 1
    return group == 0 and mode != 1 and op & 63 != 60


def check_town_paths(steps, rom, owner):
    """All or none. The two calls must retain their own returns through the shared tail."""
    from hashlib import sha256

    labels = {p: 0x8266 if lo == 0x8266 else 0xAEE4
              for lo, hi in TOWN_RANGES for p in steps if lo <= p < hi}
    require(len(labels) == 3567 and sum(key == 0x8266 for key in labels.values()) == 119 and
            all(owner(p) == key for p, key in labels.items()),
            "Incomplete town ownership")
    projected = {p: labels.get(p, owner(p)) for p in steps}
    owned = {p for p, key in projected.items() if key}
    check_town_tables(steps, rom)
    calls = {p: (s.targets, s.resumes(p)) for p, s in steps.items() if s.resumes(p)}
    entries = {0x200, 0x206, 0x5A90, 0x5C6A} | {t for targets, _ in calls.values() for t in targets}
    require(steps[0x2CE].targets == (0x8266,) and steps[0x2CE].kind == "jump" and
            calls[0x83EC] == ((0xAEE4,), (0x83F0,)) and calls[0x7D8A] == ((0xD7BE,), (0x7D8E,)) and
            steps[0xDDA6].targets == (0xDDB0, 0xDDA8) and steps[0xDDA6].kind == "conditional" and
            steps[0xCF92].targets == (0xDDA2,) and not any(0xDDA2 <= t <= 0xDDA6 for t in entries),
            "Changed party transfer")
    same_slot = {e: paths(steps, e)[0] for e in entries}
    resumes = inherited(steps)
    require({e for e, body in same_slot.items() if 0xDDA6 in body} == {0xAEE4, 0xD7BE} and
            resumes[0xDDA6] == {0x83F0, 0x7D8E}, "Changed party callers")
    for p in labels:
        end = p + steps[p].size
        require(town_stack_safe(int.from_bytes(rom[p:p+2], "big"), steps[p].kind, pc=p,
                                last=int.from_bytes(rom[end-2:end], "big")),
                f"Changed town stack at ${p:X}")
    require({e for e, body in same_slot.items() if 0xB660 in body} == {0xAEE4} and
            resumes[0xB660] == {0x83F0} and steps[0xB660].targets == (0x206,) and
            steps[0xB660].kind == "jump" and sha256(rom[0xB654:0xB666]).hexdigest() ==
            "5d2a2c821aad3ff1830fe23d6b51a722e37b85084d2e5a3f8a44e5d4914f16db",
            "Changed service restart")
    owned = former(steps, owned)
    party, nested, ends, joins = paths(steps, 0xDDB0, stop=owned)
    require(party == {0xDDB0, 0xDDB4, 0xDDB8, 0xDDBC, 0xDDBE, 0xDDC2, 0xDDC4, 0xDDC8, 0xDDCA, 0xDDCE}
            and ends == {0xDDCE} and not nested and not joins, "Changed party search")
    # Bind all operands to the two independently read images as well.
    # This includes every phase producer and every status write.
    program = b"".join(rom[p:p+steps[p].size] for p in sorted(labels))
    require(sha256(program).hexdigest() == "3b5b15c2d3428308545603ee481553b73666c9cdfdec4b918f10b55f97245464",
            "Changed town program")
    tail_bound(steps, projected.get, entries)
    require(not helper_joins(steps, owned), "Unexpected original join after town registration")
    actions = {p: a for p in steps if p not in owned and (a := stack_action(rom, p))}
    require(len(actions) == 8 and helper_stack(steps, owned, actions) == (38, 156, 285, 5, 8),
            "Changed town helper stack paths")


def check_map_exit(steps, rom, owner):
    """Prove the mixed call graph independently of the executable declarations."""
    labels = {p: 0x200 if lo == 0x7C14 else lo for lo, hi in MAP_RANGES for p in steps if lo <= p < hi}
    require(len(labels) == 3094, "Changed map boundary")
    check_map_tables(steps, rom)
    projected = {p: labels.get(p, owner(p)) for p in steps}
    require(all(owner(p) == key for p, key in labels.items()), "Incomplete map ownership")
    owned = former(steps, {p for p, key in projected.items() if key})
    incoming = {(p, t) for p, s in steps.items() for t in s.targets+s.resumes(p)
                if t == 0x2C6 or (0x7C14 <= t < 0x7E02 and not 0x7C14 <= p < 0x7E02)}
    internal = {(p, t) for p, s in steps.items() if 0x7C14 <= p < 0x7E02 and s.resumes(p)
                for t in s.targets if 0x7C14 <= t < 0x7E02}
    require(not internal and owner(0x2C6) == 0x200 and
            incoming == {(0x2A8, 0x2C6), (0x2C6, 0x7C14)} and
            steps[0x2A8].resumes(0x2A8) == (0x2AC,) and steps[0x2C6].kind == "jump",
            "Changed field mode caller")
    tails = {p: steps[p].targets for p in owned if steps[p].kind == "conditional"
             and any(t not in owned for t in steps[p].targets)}
    require(tails == {0x7DF2: (0x87AC, 0x7DF6), 0xDDA6: (0xDDB0, 0xDDA8)} and
            inherited(steps)[0x7DF2] == {0x2AC},
            "Changed conditional helper exit")
    # Nested calls have their own returns. Only follow this slot here.
    sites, _, ends, joins = paths(steps, 0x87AC, stop=owned)
    require(ends == {0x88B2} and not joins and 0xB660 not in sites, "Wrong field helper return")
    require(not helper_joins(steps, owned), "Unexpected interaction joins")
    entries = {0x200, 0x206, 0x5A90, 0x5C6A}
    entries.update(t for p, s in steps.items() if s.resumes(p) for t in s.targets)
    tail_bound(steps, projected.get, entries)
    actions = {p: a for p in steps if p not in owned and (a := stack_action(rom, p))}
    require(len(actions) == 8 and helper_stack(steps, owned, actions) == (38, 156, 285, 5, 8),
            "Changed field helper stack paths")


def inherited(steps):
    """Forward proof, following resumes at this depth, not nested callees."""
    result = defaultdict(set)
    calls = defaultdict(set)
    for pc, s in steps.items():
        for resume in s.resumes(pc):
            for t in s.targets:
                calls[t].add(resume)
    for entry, resumes in calls.items():
        for p in paths(steps, entry)[0]:
            result[p].update(resumes)
    return result


def tail_bound(steps, owner, entries):
    """A frame starts at a call, root or IRQ. Original-to-native jumps
    start a registered frame at the inherited return. They are not exits
    from registered owners. Follow even the original helper after a tail
    and conservatively keep the used slot across joins.
    """
    seen = set()
    work = [(p, False) for p in entries]
    while work:
        p, used = work.pop()
        if (p, used) in seen or p == 0xB660:
            continue
        seen.add((p, used))
        s = steps[p]
        for t in s.resumes(p) or s.targets:
            # The sound stop pops a frame. Its separate stack walk
            # verifies which outer reader resumes at this instruction.
            change = p != 0xBA1FA and owner(p) and owner(p) != owner(t)
            if change:
                require(s.kind in ("jump", "conditional") and t == s.targets[0],
                        f"Invalid owner crossing at ${p:X}")
                require(not used, f"Second owner tail at ${p:X}")
            work.append((t, bool(used or change)))
    require({p for p, _ in seen} | ({0xB660} & steps.keys()) == steps.keys(),
            "Incomplete owner-tail walk")


def window_map(steps, owner):
    """Predict each integration from the cartridge, independently of the book."""
    labels = {p: lo for lo, hi in WINDOWS for p in steps if lo <= p < hi}
    require([sum(v == a for v in labels.values()) for a, _ in WINDOWS] == [267, 513, 2152, 1562],
            "Window boundary changed")
    entries = {0x200, 0x206, 0x5A90, 0x5C6A}
    entries.update(t for p, s in steps.items() if s.resumes(p) for t in s.targets)
    fixed = {p: owner(p) for p in steps if p not in labels}
    for stage in range(5):
        enabled = {a for a, _ in WINDOWS[:stage]}
        proposed = {p: f for p, f in labels.items() if f in enabled}
        tail_bound(steps, (fixed | proposed).get, entries)
    targets = inherited(steps)
    result = {}
    for p, s in steps.items():
        for t in s.targets:
            if labels.get(p) == labels.get(t):
                continue
            kind = {"call": 3, "jump": 5, "conditional": 9}.get(s.kind)
            require(kind and p not in result and t == s.targets[0], f"Invalid window transfer at ${p:X}")
            resume = s.resumes(p) or tuple(sorted(targets[p]))
            require(resume, f"Missing inherited return at ${p:X}")
            result[p] = (t, kind, p+s.size if kind == 9 else 0, *resume)
    return result


def helper_joins(steps, owned):
    """Enumerate physical same-slot triples. Include helper entries
    obtained via a converted tail. Nested calls own a different slot.
    """
    targets = inherited(steps)
    result = set()
    for source in owned:
        call = steps[source]
        for entry in call.targets:
            if entry in owned:
                continue
            resumes = call.resumes(source) or targets[source]
            sites, _, _, joins = paths(steps, entry, stop=owned)
            for p in sites:
                if not steps[p].resumes(p) and joins.intersection(steps[p].targets):
                    result.update((p, entry, t) for t in resumes)
    return result


def stack_bound(steps, rom):
    """A frame per call bounds even a mix that tracks every original call.
    Ignore the shortening due to the sound discard for the upper bound.
    """
    active = set()

    @lru_cache(None)
    def depth(pc):
        require(pc not in active, f"Recursive control path at {pc:X}")
        active.add(pc)
        sites, calls, _, _ = paths(steps, pc)
        levels = 1
        all_sites = set(sites)
        for t in calls:
            n, reached = depth(t)
            levels = max(levels, 1+n)
            all_sites.update(reached)
        active.remove(pc)
        return levels, all_sites

    foreground, fg = depth(0x206)
    handler, irq = depth(0x5A90)
    require((foreground, handler) == (10, 12), "Changed mixed call bound")
    require(steps[0xB660].targets == (0x206,), "Changed software restart")
    require({p for p in irq if steps[p].kind == "interrupt return"} == {0x5B1A},
            "Unexpected interrupt return")
    require(not any(steps[p].kind == "interrupt return" for p in fg), "Interrupt return in foreground")
    for p in irq:
        op = int.from_bytes(rom[p:p+2], "big")
        # No move to SR, immediate SR operation, STOP or RESET in the
        # level-six graph. Return is the only restoration of the mask.
        require(op & 0xFFC0 != 0x46C0 and op not in (0x7C, 0x27C, 0xA7C, 0x4E70, 0x4E72),
                f"Interrupt priority needs review at {p:X}")
    require(int.from_bytes(rom[0x78:0x7C], "big") == 0x5A90 and
            int.from_bytes(rom[0x70:0x74], "big") == 0x5C6A, "Changed vector pair")
    return foreground + handler


def stack_action(rom, pc):
    """Explicit supervisor stack operations in the remaining original code.
    Number registers D0..D7, A0..A7. Predecrement reverses the MOVEM mask.
    """
    op = int.from_bytes(rom[pc:pc+2], "big")
    if op in (0x48E7, 0x4CDF):
        mask = int.from_bytes(rom[pc+2:pc+4], "big")
        push = op == 0x48E7
        regs = tuple(15-i if push else i for i in range(16) if mask >> i & 1)
        require(regs and 15 not in regs, f"Unexpected register list at ${pc:X}")
        return push, regs
    if op & 0xFFF0 == 0x2F00:
        return True, (op & 15,)
    if op & 0xF1FF in (0x201F, 0x205F):
        return False, ((op >> 9 & 7) + (8 if op & 64 else 0),)
    return None


def helper_stack(steps, owned, actions):
    """Check each original callee above its own return word. A nested
    call gets a separate check. A tail into C++ inherits the same word.
    """
    pending = [t for p in owned for t in steps[p].targets if t not in owned]
    roots = set(pending)
    entries, reached, ends, joins = set(), set(), set(), set()
    largest = 0
    while pending:
        entry = pending.pop()
        if entry in entries:
            continue
        entries.add(entry)
        seen, work = {}, [(entry, ())]
        while work:
            pc, stack = work.pop()
            if pc in seen:
                require(seen[pc] == stack, f"Different saved registers at ${pc:X}")
                continue
            seen[pc] = stack
            if pc in owned:
                require(not stack, f"Local push at tail to ${pc:X}")
                joins.add((entry, pc))
                continue
            reached.add(pc)
            if pc in actions:
                push, regs = actions[pc]
                if push:
                    stack += regs
                    largest = max(largest, len(stack))
                else:
                    require(stack[-len(regs):] == regs[::-1], f"Wrong register restore at ${pc:X}")
                    stack = stack[:-len(regs)]
            s = steps[pc]
            if s.kind == "return":
                require(not stack, f"Unbalanced original return at ${pc:X}")
                ends.add((entry, pc))
            elif pc == 0xB660:
                require(not stack, "Unbalanced restart")
            elif s.resumes(pc):
                pending.extend(t for t in s.targets if t not in owned)
                work.extend((t, stack) for t in s.resumes(pc))
            else:
                require(s.targets, f"Missing original successor at ${pc:X}")
                work.extend((t, stack) for t in s.targets)
    require(reached == steps.keys() - owned, "Unvisited original stack path")
    return len(roots), len(entries), len(ends), len(joins), largest


def window_stack(steps, actions):
    """At each window call depth the saved row addresses belong
    to that caller alone. Calls must resume above the same words.
    """
    body = starts(steps, "window")
    entries = {0x937A} | {t for p in body if steps[p].resumes(p) for t in steps[p].targets}
    seen = {}
    pending = [(p, 0) for p in entries]
    while pending:
        p, depth = pending.pop()
        if p not in body:
            require(p == 0x6D38 and depth == 0, "Unbalanced window tail")
            continue
        if p in seen:
            require(seen[p] == depth, f"Changed window stack depth at ${p:X}")
            continue
        seen[p] = depth
        if p in actions:
            push, registers = actions[p]
            require(registers == (0,), f"Unexpected window save at ${p:X}")
            depth += 1 if push else -1
            require(0 <= depth <= 2, f"Invalid window stack depth at ${p:X}")
        step = steps[p]
        if step.kind == "return":
            require(depth == 0, f"Unbalanced window return at ${p:X}")
        pending.extend((t, depth) for t in (step.resumes(p) or step.targets))
    require(seen.keys() == body and len(actions) == 14 and max(seen.values()) == 2,
            "Incomplete window stack walk")


def check_helpers(rom, steps, owned):
    window_stack(steps, {p: a for p in starts(steps, "window") if (a := stack_action(rom, p))})
    require(owned == steps.keys(), "Unregistered instruction")
    owned = former(steps, owned)
    actions = {p: action for p in steps if p not in owned and (action := stack_action(rom, p))}
    require(len(actions) == 8, "Changed supervisor stack access count")
    require(helper_stack(steps, owned, actions) == (38, 156, 285, 5, 8),
            "Changed original helper stack paths")


def return_pairs(steps):
    """All ordinary-PC possibilities by callee, without conflating owners.
    The sound driver's explicit discard has a separate stack simulation.
    """
    callers = defaultdict(set)
    for p, s in steps.items():
        if s.resumes(p):
            for target in s.targets:
                callers[target].add(p+s.size)
    result = defaultdict(set)
    for entry, destinations in callers.items():
        for pc in paths(steps, entry)[2]:
            result[pc].update(destinations)
    return result


def discard_successor(steps, owner):
    """A command can drop its own return. Execution then continues at the
    discard's successor with the reader's original return still on top.
    """
    call, discard = 0xB9EEA, 0xBA1FA
    inner = steps[call]
    drop = steps[discard]
    require(inner.kind == "indexed call" and inner.resumes(call) == (0xB9EEE,) and
            drop.kind == "next" and drop.targets == (discard + drop.size,) and
            any(discard in paths(steps, slot)[0] for slot in inner.targets),
            "Unverified command discard")
    landing, = drop.targets
    require(owner(call) == owner(landing) != owner(discard) and steps[landing].kind == "return",
            "Wrong discard destination")
    return landing


def suspended_sites(steps, owner, entry):
    """Reachable PCs while this specific registered frame still owns its slot.
    A registered call suspends at the resume PC. An original helper also
    runs nested original calls without adding records to the owner stack.
    """
    key = owner(entry)
    seen = set()
    pending = [entry]
    while pending:
        p = pending.pop()
        if p in seen or p not in steps or owner(p) != key:
            continue
        seen.add(p)
        step = steps[p]
        if p == 0xB660 or step.kind.endswith("return"):
            continue
        resumes = step.resumes(p)
        pending.extend(resumes or step.targets)
        if p == 0xB9EEA:
            pending.append(discard_successor(steps, owner))
        if resumes and not key:
            pending.extend(step.targets)
    return seen


def active_calls(steps, owner, path, irqs, *, pending_discards=None, transfers=None):
    """A recording can finish inside a wait or even inside sound service."""
    # Each live caller needs its own observed transfer. A plausible
    # return address alone cannot identify which sound reader ran.
    claims = defaultdict(int)
    active = defaultdict(int)
    stack = []
    parent_sites = set()
    interrupted = False
    resumes = None
    for row in path.read_text(encoding="ascii").splitlines():
        i, key, kind, entry, pc, target, tail, caller = [int(x, 16) for x in row.split()]
        require(i == len(stack) < 22 and pc in steps and (owner(pc) or 0) == key,
                "Incorrect remaining frame or owner")
        require(kind in (0, 1, 2, 3) and (kind == 1) == (not key), "Wrong remaining frame type")
        if not i:
            require((key, kind, entry, target, tail, caller) == (0x200, 3, 0x206, 0, 0, 0),
                    "Missing real startup frame")
        else:
            require(target == stack[-1], "Wrong active resume PC")
            if kind == 2:
                # stack_bound verifies that the handler never lowers the mask.
                require(not interrupted, "Second active interrupt")
                interrupted = True
                require((caller, entry, key, tail) == (target, 0x5A90, 0x5A90, 0),
                        "Bad interrupt frame")
                require(irqs.get(target, 0) > 0, "Missing active interrupt")
                irqs[target] -= 1
            else:
                require(kind != 3 and caller in steps and entry in steps[caller].targets,
                        "Bad suspended entry")
                # Original-to-original calls use the helper's physical
                # stack. Only crossing a registered boundary adds a row.
                require(owner(caller) or owner(entry), "Extra internal helper frame")
                claims[caller, entry] += 1
                if steps[caller].resumes(caller):
                    require(target in steps[caller].resumes(caller), "Wrong suspended call")
                    require(caller in parent_sites, "Unreachable suspended caller")
                else:
                    if resumes is None:
                        resumes = inherited(steps)
                    require(steps[caller].kind in ("jump", "conditional") and
                            steps[caller].targets[0] == entry and target in resumes[caller],
                            "Unexpected inherited entry")
                    # A branch from original code inherits one particular
                    # nested call. Its resume must belong to this parent.
                    origins = (t for p in parent_sites if target in steps[p].resumes(p)
                               for t in steps[p].targets if not owner(t))
                    require(not owner(caller) and any(caller in paths(steps, t, stop=BYTE_OWNER)[0]
                                                     for t in origins), "Unreachable inherited caller")
                if tail:
                    require(tail in steps and owner(entry) and owner(tail) == owner(entry)
                            and steps[tail].kind in ("jump", "conditional")
                            and owner(steps[tail].targets[0]) != owner(tail), "Invalid active tail")
                    if resumes is None:
                        resumes = inherited(steps)
                    require(target in resumes[tail], "Wrong active tail return")
                    require(tail in suspended_sites(steps, owner, entry), "Unreachable active tail")
                    entry = steps[tail].targets[0]
                    claims[tail, entry] += 1
                require((owner(entry) or 0) == key, "Missing active owner")
        parent_sites = suspended_sites(steps, owner, entry)
        require(pc in parent_sites, "Unreachable suspended PC")
        if key:
            active[key] += 1
        stack.append(pc)
    require(stack, "No startup frame")
    if pending_discards is not None:
        require(stack.count(0xBA1FC) == pending_discards, "Unmatched pending sound discard")
    if transfers is not None:
        # Check the innermost call first. Preserve the original totals
        # for the separate balance of entries, exits and discards.
        for (p, t), n in reversed(claims.items()):
            require(transfers.get((p, t), 0) >= n, f"Missing active transfer ${p:X} -> ${t:X}")
    return active


def check_choices(steps, edges, transfers, choices, original):
    """Compare the producer's data read with the actual landing. For
    unobserved slots use the independent isolated and directed probes.
    """
    seen = defaultdict(int)
    for (pc, raw, dest), (count,) in choices.items():
        require(pc in DISPATCH and 0 <= raw <= 65535 and count > 0, "Invalid selector observation")
        if pc in TOWN_TABLES:
            if pc in (0xBA62, 0xBBF8, 0xBD8E, 0xC144):
                require(raw >= 2, "Shop opening cannot dispatch")
            index = raw - town_first(pc)
        elif pc in FIELD:
            index = raw - FIELD[pc][2]
        elif pc in (0x2A8, 0x5AF4):
            require(raw <= 255 and raw % 4 == 0, "Invalid mode or update request")
            index = raw // 4 - (pc == 0x5AF4)
        elif pc == 0x6136:
            # The mapped caller always loads the port address.
            index = raw >> 15
        elif pc in (0x326, 0xD176, 0xD4FE):
            index = raw - 1
        elif pc == 0xD164:
            index = raw & 1
        elif pc == 0xD1CC:
            index = raw & 3
        elif pc in BATTLE_PHASES or pc in BATTLE_TABLES or pc == 0x2600:
            # The index register after scaling: four bytes per slot.
            require(raw % 4 == 0, f"Unaligned battle selector at ${pc:X}")
            if pc == 0x2600:
                index = ITEM_KEYS.index(raw // 4) if raw // 4 in ITEM_KEYS else -1
            else:
                index = raw // 4 - (BATTLE_TABLES[pc][4] if pc in BATTLE_TABLES else 0)
        else:
            index = raw
        require(0 <= index < DISPATCH[pc] and steps[pc].targets[index] == dest,
                f"Bad live selector at ${pc:X} for {raw:X}")
        seen[pc, dest] += count
    require(seen.keys() == {(p, t) for p, t in edges if p in DISPATCH}, "Missing selector observations")
    for (p, t), count in seen.items():
        if steps[p].kind == "indexed call":
            require(transfers.get((p, t)) == count, "Missing indexed call")
        else:
            require(steps[p].kind == "indexed jump", "Unexpected selector kind")
    require(original == choices, "Selector counts disagree with original")


def check_panel_table(steps, rom):
    """The mask admits more values than the handlers. Verify the raw
    producer, displacement, slot order and actual branch destinations.
    """
    from hashlib import sha256

    def word(p):
        return int.from_bytes(rom[p:p+2], "big")

    def expect(ok, p):
        require(ok, f"Invalid layout selector at ${p:X}")

    # Decode the effective addresses and sizes. A data-register
    # destination and an absolute short destination encode the mode
    # and register in different positions.
    def move(pc, src, dest):
        op = word(pc)
        expect(op >> 12 == 3 and (op >> 3 & 7, op & 7) == src and
               (op >> 6 & 7, op >> 9 & 7) == dest, pc)

    def branch(pc, condition, target):
        op = word(pc)
        expect(op >> 12 == 6 and op >> 8 & 15 == condition and
               pc + 2 + int.from_bytes(rom[pc+1:pc+2], "big", signed=True) == target and
               steps[pc].targets == (target, pc+2), pc)

    request, panel, phase = 0xDE10, 0xDE54, 0xDE56
    short, immediate, key, stage = (7, 0), (7, 4), (0, 0), (0, 1)
    test = word(0xF5AC)
    expect(test >> 8 == 74 and test >> 6 & 3 == 1 and (test >> 3 & 7, test & 7) == short, 0xF5AC)
    expect(word(0xF5AE) == request, 0xF5AE)
    branch(0xF5B0, 7, 0xF5CE)  # Empty queue reuses the previous panel.
    branch(0xF5B2, 11, 0xF5EC)  # Closing takes no new selection.
    claim = word(0xF5B4)
    expect(claim >> 8 == 8 and claim >> 6 & 3 == 3 and (claim >> 3 & 7, claim & 7) == short, 0xF5B4)
    expect(word(0xF5B6) == 0, 0xF5B6)
    expect(word(0xF5B8) == request, 0xF5B8)
    branch(0xF5BA, 6, 0xF5EC)  # Already claimed.
    move(0xF5BC, short, key)
    expect(word(0xF5BE) == request, 0xF5BE)
    move(0xF5C4, key, short)
    expect(word(0xF5C6) == panel, 0xF5C6)
    move(0xF5C8, immediate, short)
    expect(word(0xF5CA) == 0, 0xF5CA)
    expect(word(0xF5CC) == phase, 0xF5CC)
    move(0xF5CE, short, stage)
    expect(word(0xF5D0) == phase, 0xF5D0)
    move(0xF5D2, short, key)
    expect(word(0xF5D4) == panel, 0xF5D4)
    shift = word(0xF5D6)
    expect(scale_by_four(shift, key[1]), 0xF5D6)
    # Both masks preserve the same eight-bit key, before and after scaling.
    for pc, scale in ((0xF5C0, 1), (0xF5D8, 4)):
        expect(mask_register(word(pc), key[1]), pc)
        expect(word(pc+2) == scale * 255, pc+2)
    expect(indexed_transfer(word(0xF5DC), call=True), 0xF5DC)
    ext = word(0xF5DE)
    expect(ext >> 8 == key[1] << 4 and 0xF5DE + (ext & 255) == 0xF5EE, 0xF5DE)
    slots = tuple(range(0xF5EE, 0xF7C2, 4))
    call = steps[0xF5DC]
    expect(call.resumes(0xF5DC) == (0xF5E0,) and call.targets == slots, 0xF5DC)
    landings = []
    for p in slots:
        dest = p+2+int.from_bytes(rom[p+2:p+4], "big", signed=True)
        step = steps[p]
        expect(word(p) == 0x6000 and step.size == 4 and step.kind == "jump" and
               step.targets == (dest,) and BYTE_OWNER.get(dest) == 0xF5AC, p)
        landings.append(dest)
    # Digest of ordered handler addresses only. Repeated handlers
    # count once per slot, even if the very next slot has the same PC.
    ordered = " ".join(f"{p:x}" for p in landings).encode("ascii")
    expect(len(set(landings)) == 75 and sha256(ordered).hexdigest() ==
           "4190685ca1a2a3c948fe372102225be8e27c9c466f114a0afc745baf0e32fbb4", 0xF5EE)
    expect(not any(p in steps for p in range(0x10FAE, 0x10FE0, 2)), 0x10FAE)


def move_fields(op, size, source, dest):
    return (op >> 12 == size and (op >> 3 & 7, op & 7) == source
            and (op >> 6 & 7, op >> 9 & 7) == dest)


def object_phase(word, pc):
    # Read a word at offset 34 from A0, then shift just its low byte.
    op = word(pc-2)
    return (move_fields(word(pc-6), 3, (5, 0), (0, 0)) and word(pc-4) == 34
            and op >> 12 == 14 and op >> 9 & 7 == 2 and op >> 8 & 1 and op & 255 == 0)


def check_startup_inputs(word):
    """Decode the producers of mode, display, tile and menu selections."""
    short, immediate = (7, 0), (7, 4)

    def selection(pc, address, mask):
        require(move_fields(word(pc), 1, short, (0, 0)) and word(pc+2) == address
                and mask_register(word(pc+4), 0) and word(pc+6) == mask,
                f"Invalid byte selection at ${pc:X}")

    selection(0x29E, 0xF600, 28)
    require(left_shift_word(word(0x2A6), 0, 1), "Invalid mode stride")
    selection(0x5AEC, 0xF62A, 60)

    # Read a header through the advancing source pointer. Shifting
    # its high bit into carry selects a ten-byte adjustment to A3.
    require(move_fields(word(0x60CC), 3, (3, 0), (0, 2)) and left_shift_word(word(0x60CE), 2, 1),
            "Invalid tile header")
    skip, add = word(0x60D0), word(0x60D2)
    require(skip >> 12 == 6 and skip >> 8 & 15 == 4 and skip & 255 == 4
            and add >> 12 == 13 and add >> 9 & 7 == 3 and add >> 6 & 7 == 3
            and (add >> 3 & 7, add & 7) == immediate and word(0x60D4) == 10,
            "Invalid tile output adjustment")

    phase = 0xDE58
    require(move_fields(word(0x8976), 3, immediate, short) and word(0x8978) == 1 and word(0x897A) == phase,
            "Invalid initial menu phase")


def check_layout(steps, rom):
    """Classify literal references and check the producers separately
    from the walk's discovery of table lengths. Bytes stay in the ROM.
    """
    from hashlib import sha256

    def word(p):
        return int.from_bytes(rom[p:p+2], "big")

    def address(p):
        return int.from_bytes(rom[p:p+4], "big") & 0xFFFFFF

    def expect(test, p):
        require(test, f"Invalid selector producer at ${p:X}")

    require(len(OWNERS) == 37 and sum(TOTALS.values()) == 17863 and
            {p for name in GROUPS for p in starts(steps, name)} == BYTE_OWNER.keys() & steps.keys(),
            "Incorrect frame assignment")
    for lo, hi in ENVELOPES:
        require(all(pc in BYTE_OWNER or 0x5DB8 <= pc < 0x5E1A or 0x6B98 <= pc < 0x6BBE
                    for pc in steps if lo <= pc < hi), f"Unexpected code in gap near ${lo:X}")

    # Separate aligned literal lookalikes from calls and vectors. A short
    # number in a table or a word straddling two operands is not an edge.
    indirect = defaultdict(int)
    for entry in OWNERS:
        value = entry.to_bytes(4, "big")
        at = rom.find(value)
        while at != -1:
            insn = steps.get(at-2)
            direct = (insn and insn.kind in ("jump", "call") and insn.size == 6
                      and insn.targets == (entry,))
            if not direct and not (at < 256 and at % 4 == 0):
                indirect[entry, at % 2] += 1
            at = rom.find(value, at+1)
    # One six-byte record in a data table at $98712 holds a word pair
    # that reads as the scene cast entry. It is not a pointer.
    require(indirect == {(0x200, 0): 32, (0x200, 1): 51, (0x304, 0): 2, (0x304, 1): 3,
                         (0x4CFC, 0): 1}
            and sha256(rom[0x98710:0x98718]).hexdigest() ==
            "577ce722260a5f5a1b2bfca78c0929350712acf13439d09fa15a5b06416ee765",
            "Changed literal pointer census")

    found = {p: len(s.targets) for p, s in steps.items()
             if p in BYTE_OWNER and s.kind.startswith("indexed")}
    require(found == DISPATCH and sum(found.values()) == 850, "Invalid frame dispatch inventory")
    check_field_tables(steps, rom)
    check_map_tables(steps, rom)
    check_town_tables(steps, rom)
    check_battle_tables(steps, rom)
    for pc, size in DISPATCH.items():
        if pc in FIELD or pc in MAP_TABLES or pc in TOWN_TABLES or pc in BATTLE_PHASES \
                or pc in BATTLE_TABLES or pc == 0x2600:
            continue
        if pc == 0xF5DC:
            check_panel_table(steps, rom)
            continue
        if pc == 0x6136:
            expect(word(pc) == 0x4ED3 and steps[pc].targets == (0x616E, 0x6178, 0x6184, 0x618E), pc)
            continue
        # Only a signed word index, with no scale. The object table
        # uses A1. Every other relative table uses its own extension PC.
        kind = 0x4EB1 if pc == 0x326 else 0x4EFB if pc >= 0xD000 else 0x4EBB
        index = 1 if pc in (0xD176, 0xD1CC, 0xD4FE) else 0
        ext = word(pc+2)
        expect(word(pc) == kind and ext >> 8 == index << 4, pc)
        base = 0x67E if pc == 0x326 else pc+2+int.from_bytes(rom[pc+3:pc+4], "big", signed=True)
        stride = 8 if pc == 0x2A8 else 4
        first = 1 if pc in (0x326, 0x5AF4, 0xD176, 0xD4FE) else 0
        slots = tuple(base+stride*i for i in range(first, first+size))
        expect(steps[pc].targets == slots and all(steps[t].kind == "jump" for t in slots), pc)
        if pc == 0x326:
            expect(len({steps[t].targets[0] for t in slots}) == 64, pc)
    # Enumerate every literal byte writer, including the original scenes.
    # $1C has an update landing but no direct nonzero writer in the walk.
    for addr, n, allowed in ((0xF600, 32, set(range(0, 25, 4))),
                             (0xF62A, 37, set(range(0, 37, 4)) - {28})):
        stores = [word(p+2) for p in steps if word(p) == 0x11FC and word(p+4) == addr]
        expect(len(stores) == n and set(stores) == allowed, addr)
    check_startup_inputs(word)
    expect(word(0x5A96) == word(0x5AEE) and steps[0x5A98].targets[0] == 0x5B06, 0x5AF4)

    # Zero bypasses the object call. The loop length and record stride
    # come from different instructions than the behavior table index.
    expect(word(0x306) == 0xE000 and word(0x30A) == 63 and word(0x310) == 64
           and steps[0x312].targets[0] == 0x30C and word(0x318) == 0x3010
           and steps[0x31A].targets == (0x3DA, 0x31E) and address(0x320) == 0x67E
           and word(0x324) == 0xE548, 0x326)
    # A direct type store addresses the first word of one of the
    # 64 records. Indexed construction is checked at the consumer
    # and against the observed type reads in each replay.
    direct = {p: word(p+2) for p in steps if word(p) == 0x31FC and word(p+4) & 0xF03F == 0xE000}
    expect(len(direct) == 17 and all(n <= DISPATCH[0x326] for n in direct.values()), 0x318)
    for producer, base in ((0x751E, 0x58B2), (0x7524, 0x5928), (0xC5D8, 0x5966),
                           (0x803E, 0x59FA), (0x8050, 0x59FA)):
        kind = direct.get(producer, 0)
        expect(kind and steps[steps[0x326].targets[kind-1]].targets == (base,), producer)
    for pc in (0x14F4, 0x15DC, 0x1786, 0x58B8, 0x592E, 0x596C, 0x5A00):
        expect(object_phase(word, pc), pc)
        body = set().union(*(paths(steps, slot)[0] for slot in steps[pc].targets))
        phases = {0} | {word(p+2) for p in body if word(p) == 0x317C and word(p+4) == 34}
        expect(phases == set(range(DISPATCH[pc])), pc)

    # Header bit 15 adds the same displacement to either output base.
    # The second base is in an unlinked fragment tested in isolation.
    expect(address(0x60B2) == 0x616E and steps[0x60BC].targets == (0x60C8,)
           and address(0x60C4) == 0x6184 and steps[0x60D0].targets == (0x60D6, 0x60D2), 0x6136)

    for pc, read, reg, mask, source in ((0xD164, 0xD15A, 0, 4, 0xF760),
                                       (0xD176, 0xD14C, 1, 124, 0xDE58),
                                       (0xD1CC, 0xD1C2, 1, 12, 0xDE5C),
                                       (0xD4FE, 0xD14C, 1, 28, 0xDE58)):
        expect(move_fields(word(read), 3, (7, 0), (0, reg)) and word(read+2) == source
               and scale_by_four(word(pc-6), reg) and mask_register(word(pc-4), reg)
               and word(pc-2) == mask, pc)
    expect(steps[0xD150].targets == (0xD15A, 0xD152), 0xD14C)
    menu_states(steps, word)


def menu_states(steps, word):
    """Follow each state's own updates, including the optional decrement
    in the original window close. Other callees are checked separately.
    """
    for table in (0xD176, 0xD4FE):
        for state, slot in enumerate(steps[table].targets, 1):
            seen, pending, results = set(), [(slot, state)], set()
            while pending:
                p, n = pending.pop()
                if (p, n) in seen:
                    continue
                seen.add((p, n))
                require(len(seen) < 512, "Unbounded menu update")
                op, s = word(p), steps[p]
                if word(p+s.size-2) == 0xDE58:
                    if op == 0x478:
                        n -= word(p+2)
                    elif op & 0xF0FF == 0x5078:
                        n += (-1 if op & 256 else 1)*((op >> 9) & 7 or 8)
                    else:
                        raise ValueError(f"Unknown menu update at ${p:X}")
                if s.kind == "return":
                    results.add(n)
                else:
                    pending.extend((t, n) for t in (s.resumes(p) or s.targets))
            require(results and min(results) >= 1 and max(results) <= DISPATCH[table],
                    f"Menu state {state} escapes ${table:X}")
