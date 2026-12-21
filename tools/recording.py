"""Input-only Rev A recordings. Frame zero begins at power-on."""
import hashlib
import re

ROM = "0711080e968490a6b8c5fafbb9db3e62ba597231"
BLANK = b"\xff"*8192
KEYS = "UDLRABCS"
TIMING = "ntsc-v1"
NUMBER = r"(0|[1-9][0-9]*)"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def parse(raw, save):
    if len(save) != 8192:
        raise ValueError("Expected 8192 logical cartridge bytes")
    lines = raw.decode("ascii").split("\n")
    header = ["psiimodern-recording 1", "rom "+ROM, "cart "+sha(save),
              "timing "+TIMING, "power 0"]
    if lines[:5] != header or len(lines)<7 or lines[-1]:
        raise ValueError("Recording identity, power or LF mismatch")
    end = re.fullmatch("end "+NUMBER, lines[-2])
    if not end or not 0 < int(end[1]) <= 2**32-1:
        raise ValueError("Invalid exclusive frame limit")
    total = int(end[1])
    prev, mask = -1, 0
    changes = []
    for n, line in enumerate(lines[5:-2],6):
        match = re.fullmatch("pad "+NUMBER+r" (-|U?D?L?R?A?B?C?S?)",line)
        if not match or not match[2]:
            raise ValueError(f"Line {n}: invalid pad or unsupported reset")
        at, keys = int(match[1]), match[2]
        value = sum(1<<i for i,k in enumerate(KEYS) if k in keys)
        if not prev < at < total or mask==value or "UD" in keys or "LR" in keys:
            raise ValueError(f"Line {n}: invalid change or direction")
        prev, mask = at, value
        changes.append((at,value))
    return total, changes


def expand(total, changes):
    at, buttons = 0, 0
    for nxt, value in changes + [(total,0)]:
        yield bytes([buttons])*(nxt-at)
        at, buttons = nxt,value


def encode(total, changes, save=BLANK):
    lines = ["psiimodern-recording 1", "rom "+ROM, "cart "+sha(save),
             "timing "+TIMING, "power 0"]
    lines.extend(f"pad {i} {keys}" for i, keys in changes)
    raw = ("\n".join(lines)+f"\nend {total}\n").encode("ascii")
    parse(raw,save)
    return raw


def packed(logical, hawk):
    if len(logical)!=8192:
        raise ValueError("Invalid logical save")
    if not hawk:
        return logical
    data=bytearray(b"\xff"*16384)
    data[1::2]=logical
    return bytes(data)


def unpacked(raw, hawk):
    if len(raw)!=(16384 if hawk else 8192):
        raise ValueError("Invalid save container size")
    return raw[1::2] if hawk else raw
