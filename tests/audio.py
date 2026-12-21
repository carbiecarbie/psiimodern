"""Run the two renderers on exactly the same timed port strobes."""
from pathlib import Path
import argparse
import os
import time
import struct
import subprocess
import tempfile

STROBE = struct.Struct("<QBB")


def fixture(path, psg):
    events = [(0, 8, 0)]
    # Start with silence. Exercise both banks, both sides, DAC extremes
    # and a write crossing every operator slot. No reads by the observer.
    tick = 200 * 84

    def register(reg, data, interval=99):
        nonlocal tick
        port = (reg >> 8) * 2
        events.extend([(tick, port, reg & 255), (tick + 5 * 84, port + 1, data)])
        tick += interval * 84

    register(0x2B, 128)
    for i in range(48):
        if i % 12 == 0:
            register(0x1B6, (i // 12) << 6)
        events.extend([(tick + delta * 84 + 1, 5, 0) for delta in (6, 7, 38, 39)])
        register(0x2A, (i * 103) & 255, 73)
        tick += 1
    register(0x2B, 0)
    events.extend([(tick, 7, 0), (tick + 532, 8, 0)])
    tick += 532 + 200 * 84
    for c in range(6):
        off = c % 3 + 256 * (c // 3)
        for op, multiplier in enumerate([1, 3, 2, 2]):
            index = off + 4 * op
            register(0x30 + index, multiplier)
            register(0x40 + index, [1, 3, 10, 3][op])
            register(0x50 + index, 31)
        register(0xB0 + off, 7)
        register(0xB4 + off, (c % 3 + 1) << 6)
        register(0xA4 + off, 34)
        register(0xA0 + off, 98)
        register(0x28, 240 + c % 3 + 4 * (c // 3))
        register(0xB0 + off, 47)
        register(0x28, 240 + c % 3 + 4 * (c // 3))
    tick += 12000 * 84
    for c in range(6):
        register(0x28, c % 3 + 4 * (c // 3))
    # Hold-and-invert transition at attenuation 512. A direction change
    # reaches the output latch on the next operator scan.
    events.extend([(tick, 7, 0), (tick + 17000, 8, 0)])
    tick += 20000
    for reg, data in [(0xB0, 7), (0x30, 1), (0x50, 31), (0x60, 31), (0x80, 0xE8),
                      (0x90, 15), (0xA4, 0x26), (0xA0, 0x22), (0x28, 0x10)]:
        register(reg, data)
    tick += 3000 * 84
    register(0x28, 0)
    if psg:
        # Include all attenuation steps, periods, latch/data pairs, fixed
        # and tone-clocked noise and a coincident FM/PSG edge.
        for delay, byte in enumerate((0x85, 2, 0xA4, 0, 0xC1, 1, 0xE4, 0xF0)):
            events.append((delay * 480, 4, byte))
        for c in range(3):
            for level in range(16):
                events.append(((8 + 27 * (level + 16*c))*480, 4, 0x90 + c*32 + level))
        for mode in range(8):
            events.append(((1400 + 2600*mode)*480, 4, 0xE0 + mode))
        tick += 24000 * 480
    events.extend([(tick, 7, 0), (tick + 74000, 8, 0), (tick + 100000, 6, 0)])
    with path.open("xb") as f:
        for row in sorted(events):
            f.write(STROBE.pack(*row))


def compare(reference, player, path, pcm=None):
    with subprocess.Popen([reference, path], stdout=subprocess.PIPE) as source:
        try:
            subprocess.run([player, path, *([pcm] if pcm else [])], stdin=source.stdout, check=True)
        finally:
            source.stdout.close()
        if source.wait():
            raise RuntimeError(f"Offline renderer failed with exit code {source.returncode}")


def follow_controls(reference, player, folder):
    # A short independent signal with one write and one status read. Extract
    # only the stereo pairs from the reference's FM / PSG / status stream.
    path, mix, closed = (folder / k for k in ("timed", "mix", "closed"))
    end = 400 * 84
    read = 350 * 84
    data = b"".join(STROBE.pack(*row) for row in
                    [(0, 8, 0), (200 * 84, 0, 43), (read, 5, 0), (end, 6, 0)])
    path.write_bytes(data)
    ref = subprocess.check_output([reference, path], timeout=15)
    pcm = bytearray()
    offset = 0
    for at in sorted([*range(84, end+1, 84), *range(480, end+1, 480), read]):
        if len(pcm)//4 < at*320//715909:
            pcm.extend(ref[offset:offset+4])
            offset += 4
        offset += 4
    if offset != len(ref) or len(pcm)//4 != end*320//715909:
        raise RuntimeError("Unexpected reference pair layout")
    follow = ["--follow", closed]
    cmd = [player, path, mix, *follow]
    pairs_path = folder / "pairs"
    pairs_path.write_bytes(ref)

    def while_waiting(argv, position, change, marker, expected=None):
        log = folder / "reader.log"
        with pairs_path.open("rb") as pairs, log.open("wb") as trace, subprocess.Popen(
                [*argv[:-1], marker], stdin=pairs, stdout=subprocess.PIPE, stderr=trace,
                env=dict(os.environ, PSII_TRACE_AUDIO_WAIT="1")) as reader:
            try:
                deadline = time.monotonic()+15
                while position not in log.read_bytes():
                    if reader.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError(f"Reader did not reach {position}: {log.read_bytes()!r}")
                    time.sleep(0.005)
                change()
                marker.touch(exist_ok=False)
                reader.communicate(timeout=15)
                if expected is None:
                    if reader.returncode:
                        raise RuntimeError(f"Split PCM pair rejected: {log.read_bytes()!r}")
                elif reader.returncode not in (1, 3) or expected not in log.read_bytes():
                    raise RuntimeError(f"Wrong final length diagnostic: {log.read_bytes()!r}")
            finally:
                if reader.poll() is None:
                    reader.kill()

    def append_tail():
        with mix.open("ab") as writer:
            writer.write(pcm[-3:])

    mix.write_bytes(pcm[:-3])
    while_waiting(cmd, b"waiting at partial record", append_tail, closed)

    def verdict(argv, stream, field=None):
        result = subprocess.run(argv, input=stream, capture_output=True, timeout=15)
        if field is None:
            result.check_returncode()
        elif result.returncode not in (1, 3) or field.encode() not in result.stderr:
            raise RuntimeError(f"Expected {field}, got {result.returncode} {result.stderr!r}")

    verdict(cmd, ref)
    samples = len(pcm)//4
    for extra in range(1, 5):
        mix.write_bytes(pcm + bytes(extra))
        verdict(cmd, ref, f"Invalid PCM length after sample {samples}")
    for missing in (1, 4):
        mix.write_bytes(pcm[:-missing])
        verdict(cmd, ref, f"Incomplete live stereo sample {samples-1} at half tick")
    mix.write_bytes(bytes([pcm[0] ^ 1]) + pcm[1:])
    verdict(cmd, ref, "Live stereo mismatch at sample 0")
    mix.write_bytes(pcm)
    last = len(ref)//4-1
    tail = f"for Native PSG at pair {last}, half tick {end}"
    verdict(cmd, ref[:-4], "Missing reference pair " + tail)
    verdict(cmd, ref[:-1], "Partial reference pair " + tail)
    verdict(cmd, ref + b"x", f"Extra reference data for end at pair {last+1}, half tick {end}")
    wrong = bytes([ref[0] ^ 1]) + ref[1:]
    for stream in (wrong, wrong[:-1]):
        verdict(cmd, stream, "Native FM / busy at half tick 84, FM step 1, mix index 0")
    for bad in (data[:-1], data[:-10], data + b"x"):
        path.write_bytes(bad)
        reason = ("Missing command end after 30 bytes" if len(bad)<len(data)
                  else "Invalid command length after 40 bytes")
        for args in ([reference, path, *follow], cmd):
            verdict(args, ref, reason)

    # Withhold publication, then shorten a consumed file before releasing
    # the reader. Test command length in both processes and PCM independently.
    for i, (file, args) in enumerate(((mix, cmd), (path, cmd), (path, [reference, path, *follow]))):
        path.write_bytes(data)
        mix.write_bytes(pcm)
        marker = folder / f"publish-{i}"

        def shorten():
            with file.open("r+b") as writer:
                writer.truncate(file.stat().st_size-1)

        reason = b"Invalid PCM length after" if file == mix else b"Invalid command length after"
        while_waiting(args, b"waiting at end of stream", shorten, marker, reason)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("reference")
    p.add_argument("player")
    p.add_argument("--psg", action="store_true")
    p.add_argument("--stream", type=Path)
    args = p.parse_args()
    if args.stream:
        compare(args.reference, args.player, args.stream)
        return
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder) / "strobes"
        fixture(path, args.psg)
        compare(args.reference, args.player, path)
        if args.psg:
            follow_controls(args.reference, args.player, path.parent)


if __name__ == "__main__":
    main()
