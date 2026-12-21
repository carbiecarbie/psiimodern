"""Trace the producers of the five indexed sound transfers in each approved ROM.

No score, sample or copy of a cartridge table is stored here. The checks
read the operands and data in the supplied image. The bounds describe the
game's own records, not arbitrary edits to work RAM or a save.
"""
from struct import unpack_from


def require(ok, message):
    if not ok:
        raise ValueError(message)


def word(rom, at):
    return unpack_from(">H", rom, at)[0]


def pointer(rom, at):
    return unpack_from(">I", rom, at)[0] & 0xFFFFFF


def relative(rom, at):
    return unpack_from("<h", rom, at)[0]


def track(rom, start, flags, drum, modes, posted):
    """Visit each cursor with its pattern returns, linked width and reader flags.

    Follow both outcomes of a counted loop. A stop discards the command's
    resume. A pattern call saves the address after its offset for the next
    return. $BA226 adds the offset relative to its second byte.
    """
    pending = [(start, (), 1, flags)]
    seen = set()
    while pending:
        pos, stack, width, flags = state = pending.pop()
        if state in seen:
            continue
        seen.add(state)
        require(0xB9000 <= pos < 0xB9886 or 0xBABA0 <= pos < len(rom),
                f"Track leaves sound data at ${pos:X}")
        require(len(stack) <= 3, "Pattern returns overlap the track counters")
        token = rom[pos]
        pos += 1
        if token >= 0xE0:
            if token in (0xE1, 0xF2):
                continue
            if token == 0xE2:
                posted.add(rom[pos])
            if token == 0xE3:
                modes.add(rom[pos])
            if token == 0xE5:
                width = max(1, rom[pos])
                require(width <= 6, "Linked track exceeds music group")
            if token in (0xFC, 0xFD):
                bit = 32 if token == 0xFC else 8
                flags = (flags & ~bit) | (bit if rom[pos] else 0)
            if token == 0xF7:
                require(rom[pos] <= 2, "Loop counter leaves the observed track fields")
                pos += 2
                pending.append((pos + 2, stack, width, flags))
            if token == 0xF8:
                stack += (pos + 2,)
            if token in (0xF6, 0xF7, 0xF8):
                pos += 1 + relative(rom, pos)
            elif token == 0xF9:
                require(stack, "Unmatched pattern return")
                pos, stack = stack[-1], stack[:-1]
            elif token not in (0xE6, 0xE7, 0xED, 0xF1):
                # $E8 may also terminate. Keep the returning path.
                pos += 2 if token == 0xE3 else 4 if token == 0xFE else 1
        elif drum:
            if token >= 128 and rom[pos] < 128:
                pos += 1
        elif flags & 8:
            # Direct pitch has a second byte, an optional slide and duration.
            pos += 2 + bool(flags & 32)
        elif flags & 32:
            pos += (width - 1 if token != 128 else 0) + 3
        elif token >= 128:
            if token != 128:
                pos += width - 1
            if rom[pos] < 128:
                pos += 1
        pending.append((pos, stack, width, flags))


def streams(rom):
    base = pointer(rom, 0xBA5DE)
    require(base == pointer(rom, 0xB9ED8) == 0xB8000, "Changed sound bank")
    song, effect, special = (pointer(rom, pc+2) for pc in (0xBA52E, 0xBA43C, 0xBA4B4))
    require(all(word(rom, p+2) == 8 for p in (0xBA546, 0xBA480, 0xBA4C4)),
            "Changed nine-byte track header")
    end = base + relative(rom, song)
    require((effect-song, special-effect, end-special) == (62, 112, 2), "Changed bank layout")
    modes, posted, installed = {0}, set(), set()
    total = 0
    for first, limit, request in ((song, effect, 0x81), (effect, special, 0xA0), (special, end, 0xD8)):
        for index, slot in enumerate(range(first, limit, 2)):
            header = base + relative(rom, slot)
            count = rom[header]
            if not count:
                continue
            require(count <= (6 if first == song else 3 if first == effect else 1),
                    "Too many tracks in header")
            installed.add(request+index)
            for i in range(count):
                at = header + 1 + 9*i
                track(rom, base + relative(rom, at+3), rom[at], rom[at+1] >= 128, modes, posted)
                total += 1
    require(total == 200 and len(installed) == 79, "Missing sound records")
    require(modes == set(range(5)), "Unknown stereo mode from a stream")
    require(posted and posted <= installed, "Stream posts an unknown request")
    return total, modes, posted, installed


def producers(rom, steps):
    """Collect queue values from direct instructions and their record sources."""
    def operand(at):
        return word(rom, at+2)

    def table(at):
        return pointer(rom, at+2)

    incoming = {p for p, s in steps.items() if 0x5E0A in s.targets}
    constant = {0xBC8, 0x72B4, 0x7406, 0x7594, 0x77D6, 0x7808, 0x899C, 0xD530, 0xE2AC}
    require(incoming == constant | {0x83B8, 0x869E, 0x9136}, "Unexamined request caller")
    loads = {p-4 for p in constant} | {0x8690, 0x869A}
    require(all(word(rom, p) in (0x103C, 0x303C) for p in loads), "Unknown request load")
    values = {operand(p) & 255 for p in loads}
    # The other two callers read scene choices and the last field of each
    # 20-byte map record. Include all entries, including unused records.
    require(operand(0x906E) == 20 and table(0x914E)-table(0x9064) == 101*20,
            "Map record extent changed")
    values.update(rom[table(0x9064)+19:table(0x914E):20])
    values.update(rom[table(0x83AC):table(0x83AC)+19])

    # All absolute queue operands, including the scan's address load.
    queue = table(0xBA368)
    require(queue == table(0xB9FE2) == 0xFFD004 and operand(0xBA37A) == 2, "Queue moved")
    writers = {p for p, s in steps.items() if s.size >= 4
               and word(rom, p+s.size-2) in range(queue & 65535, (queue & 65535)+3)}
    literals = {p for p in writers if word(rom, p) == 0x11FC}
    require(len(literals) == 71 and writers-literals ==
            {0x2AA2, 0x2C8E, 0x361A, 0x5E10, 0xC866, 0xB9FE2, 0xBA368},
            "Unexamined queue source")
    values.update(operand(p) & 255 for p in literals)
    # The sound menu has 22 pairs. Enemy records supply the low bytes of
    # two words written at $98C and $992 and read at $2AA2 and $2C8E.
    require(operand(0xC83A) == 44 and table(0x2A12)-table(0x8D4) == 126*64,
            "Changed menu or enemy record extent")
    values.update(rom[table(0xC80E):table(0xC80E)+44:2])
    for src, dest, field in ((0x98C, 0x2AA2, 56), (0x992, 0x2C8E, 57)):
        require(operand(dest) == operand(src)+1, "Unexpected enemy sound field")
        values.update(rom[table(0x8D4)+field:table(0x2A12):64])

    # $361A forwards a work byte. $1F30 has consumed two bytes from a
    # 12-byte record and $2540 one from a 10-byte technique record.
    require(operand(0x1F30) == operand(0x2540) == operand(0x361A) == 0xF642
            and operand(0x1DBA) == 12 and operand(0x1FBC) == 10, "Unexpected combat sound source")
    values.add(operand(0x2A58) & 255)
    values.update(rom[table(0x1D9E)+2+12*i] for i in range(operand(0x1DAE)+1))
    values.update(rom[table(0x1FB0)+1+10*i] for i in range(len(steps[0x1FE6].targets)))
    return values


def check(rom, steps):
    """Verify the relevant immediates and the range admitted by the producers."""
    for p in (0xB9C42, 0xB9CF0, 0xB9EE2, 0xBA410):
        require(pointer(rom, p+2) == 255 and word(rom, p+2) == 0, "Changed index mask")
    require(all(word(rom, p) == 0x0285 for p in (0xB9C42, 0xB9CF0, 0xB9EE2)) and
            word(rom, 0xBA410) == 0x0280, "Changed masked register")
    require(all(word(rom, p-2) == (0xE548 if p == 0xBA418 else 0xE54D)
                for p in (0xB9C4A, 0xB9CF8, 0xB9EEA, 0xBA418, 0xBA8B8)), "Changed slot stride")
    require(word(rom, 0xB9FEC) == word(rom, 0xB9C40) == word(rom, 0xB9CEE) == 24,
            "Mode writer and readers disagree")
    require(word(rom, 0xBA8B4) == 7, "Voice algorithm escapes the eight slots")
    first = word(rom, 0xB9EE0)
    readers = {p for p, s in steps.items() if 0xB9EDE in s.targets}
    require(256-first == 32 and len(readers) == 5 and
            all(word(rom, p-6) == first and word(rom, p-4) >> 8 == 0x65 and
                steps[p-4].targets == (p+6, p) for p in readers), "Changed command lower bound")
    selected = pointer(rom, 0xBA3DC)
    require(selected == pointer(rom, 0xBA3A8) == pointer(rom, 0xBA3B8) == 0xFFD003
            and word(rom, 0xBA37E) == 0x1010 and word(rom, 0xBA380) == 0x3400
            and word(rom, 0xBA3A6) == word(rom, 0xBA3B6) == 0x13C2,
            "Selection is no longer forwarded from the queue")
    levels = [word(rom, p+2) for p in (0xBA3E0, 0xBA3E8, 0xBA3F0, 0xBA3F8, 0xBA400)]
    require(levels == [0xA0, 0xD8, 0xD8, 0xE0, 0xE4] and word(rom, 0xBA40E) == levels[-2]
            and all(word(rom, p) >> 8 == 0x65 for p in (0xBA3E4, 0xBA3EC, 0xBA3F4, 0xBA3FC, 0xBA404)),
            "Changed request thresholds")
    # The original has a duplicate threshold. Check the exact branch
    # destinations instead of treating the four numeric values as slots.
    for p, t in ((0xBA3E4, 0xBA4E8), (0xBA3EC, 0xBA428), (0xBA3F4, 0xBA5BE),
                 (0xBA3FC, 0xBA4B0), (0xBA404, 0xBA40C)):
        require(steps[p].targets == (t, p+4), "Unexpected control path")
    count, modes, posted, installed = streams(rom)
    values = producers(rom, steps) | posted
    controls = {v-levels[-2] for v in values if levels[-2] <= v < levels[-1]}
    require(controls == {0, 1}, "Request can enter code beyond the two control slots")
    require(all(v in installed for v in values if 0x81 <= v < levels[-2]),
            "Request selects a missing stream")
    return count, len(modes), len(controls)
