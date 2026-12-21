"""Extract timed sound inputs from an already qualified v3 event file."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from evidence import records, require

STROBE = struct.Struct("<QBB")


def extract(path, target, digest):
    with path.open("rb") as f:
        require(hashlib.file_digest(f, "sha256").hexdigest() == digest, "Wrong source stream")
    previous, last_frame = 0, None
    counts = [0] * 9
    with target.open("xb") as out:
        for t, kind, pc, address, width, data, beam in records(path):
            if kind == 70:
                last_frame = t
                continue
            z = kind in (90, 122)
            if not z and kind not in (82, 87):
                continue
            write = kind in (87, 90)
            if address & ~3 == (0x4000 if z else 0xA04000):
                require(width == 1 and data <= 255, "Unexpected FM port width")
                if write:
                    command, value = address & 3, data
                else:
                    # Re-read status at the given time. Never feed a reference
                    # response back into the synthesizer.
                    command, value = 5, address & 3
            elif write and (0x7F10 <= address < 0x7F18 if z else 0xC00010 <= address < 0xC00018):
                command, value = 4, data & 255
            elif not z and write and address == 0xA11200:
                require(width in (1, 2), "Unexpected reset width")
                command, value = 7 + ((data >> (8 if width == 2 else 0)) & 1), 0
            else:
                continue
            require(t >= previous, "Nonmonotonic chip inputs")
            previous = t
            counts[command] += 1
            out.write(STROBE.pack(2*t, command, value))
        require(last_frame is not None and last_frame >= previous, "Missing final frame")
        out.write(STROBE.pack(2*last_frame, 6, 0))
    print(path.parent.name, counts, last_frame)


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("captures", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("cases", nargs="+")
    args = p.parse_args()
    pins = json.loads(Path(__file__).with_name("reference-hashes.json").read_text())
    for case in args.cases:
        name, source = case.rsplit("-", 1)
        extract(args.captures / case / "events.raw", args.output / (case + ".audio"),
                pins[name][source]["events"])
