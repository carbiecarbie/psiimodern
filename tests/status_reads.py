"""Use the three individual cold-start clocks as independent chip stimuli."""
from pathlib import Path
import struct
import subprocess
import tempfile
from evidence import require

ROW = struct.Struct("<Q6I")
STROBE = struct.Struct("<QBB")
END = 180_000_000


def early(path, local):
    with path.open("rb") as f:
        if local:
            require(f.read(8) == b"PSIIF\x02\0\0", "Bad local stream version")
        while True:
            at, tag, pc, address, width, data, _ = ROW.unpack(f.read(ROW.size))
            if not local:
                at *= 2  # reference clocks are measured in whole master ticks
            if at > END:
                return
            tag = chr(tag)
            if tag in "RWzZ":
                yield at, tag, pc, address, width, data
            if local and tag in ("S", "F"):
                require(len(f.read(48*4)) == 48*4, "Short CPU vector")
                while struct.unpack("<H", f.read(2))[0] != 65535:
                    require(len(f.read(128)) == 128, "Short page")


def check(path, name, chip, render):
    local = name == "local"
    video, polls, strobes = [], [], []
    for at, tag, pc, address, width, value in early(path, local):
        z80 = tag in "Zz"
        if address & ~3 == (0x4000 if z80 else 0xa04000):
            require(width == 1 and value <= 255, "FM width")
            if tag in "WZ":
                cmd = address & 3
            else:
                polls.append((at, pc, value))
                cmd, value = 5, address & 3
        elif address == 0xc00004 and pc == 0x5d30 and tag == "R":
            video.append(value)
            continue
        elif tag == "W" and address == 0xa11200:
            cmd, value = 7 + ((value >> (8 if width == 2 else 0)) & 1), 0
            if local:
                # End of upper-byte strobe. The other two record only
                # their CPU access time, used as an isolated stimulus.
                at += 21
        elif tag == "W" and 0xc00010 <= address < 0xc00018:
            cmd, value = 4, value & 255
        else:
            continue
        strobes.append((at, cmd, value))
    require(video and all(v & 2 for v in video[:-1]) and not video[-1] & 2, "First fill failed to finish")
    # The six upper lines come from the host bus. Keep every original
    # word in the raw comparison even though the loop tests DMA busy.
    require(video[0] == {"local": 0x28a, "b": 0x3c8a, "h": 0x28e}[name], "First VDP status")
    require(all((v & 0x3ff) == 0x28a for v in video[1:3]), "Follow-up VDP status")
    strobes.append((END, 6, 0))
    with tempfile.TemporaryDirectory() as temp:
        stream = Path(temp) / "read.inputs"
        stream.write_bytes(b"".join(STROBE.pack(*s) for s in strobes))
        result = subprocess.run([chip, stream], check=True, stdout=subprocess.PIPE).stdout
        subprocess.run([render, stream], input=result, check=True)
    require(len(polls) == {"local": 178, "b": 162, "h": 161}[name], "Incomplete FM poll stream")
    for i, (at, pc, expected) in enumerate(polls):
        # Decode the independent renderer. Each FM edge, PSG edge, mixed
        # sample and previous read emits one pair. Never feed a read value in.
        j = at//84 + at//480 + at*48000//107386350 + i
        status, marker = struct.unpack_from("<hh", result, 4*j)
        require(marker == -5 and status == expected, f"{name} FM read {i} at {at}, PC {pc:x}")
    first = next(i for i, row in enumerate(polls) if row[1] == 0xbaa36)
    group = []
    for _, pc, status in polls[first:]:
        if pc != 0xbaa36:
            break
        group.append(status)
    require(group == [128]*(6 if local else 5) + [0], "Busy release changed")
    print(name, len(video), "video reads,", len(polls), "FM statuses checked")


def run(local, captures, chip, render):
    check(local / "cold1/equivalent.bin", "local", chip, render)
    for tag in "bh":
        check(captures / f"cold1-{tag}/events.raw", tag, chip, render)
