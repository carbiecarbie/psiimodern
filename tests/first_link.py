"""Measure the first unedited link separately, then power on from its exact disk save."""
import argparse
import subprocess
import time
from pathlib import Path

from routes import ROOT, PINS, check_save, inputs, read_table, recording, require


def size(directory):
    return sum(p.stat().st_size for p in directory.rglob("*") if p.is_file())


def measure(exe, route, rom, root):
    require(not root.exists() and not root.resolve().is_relative_to(ROOT),
            "Use a fresh private directory outside the repository")
    rec, start, buttons = inputs("save-revised", root)
    require(start == recording.BLANK and len(buttons) == 5150, "Wrong first link")
    begin = time.perf_counter()
    subprocess.run([exe, rom, rec, root], check=True)
    duration = time.perf_counter() - begin
    fingerprints = (root / "frames.sha256").read_bytes().splitlines()
    require(len(fingerprints) == len(buttons) and all(len(row) == 64 for row in fingerprints),
            "Incomplete frame history")
    saved = (root / "first/psii.sav").read_bytes()
    digest = recording.sha(saved)
    require(len(saved) == 8192 and digest == PINS["save-revised"]["b"]["save"]
            == PINS["save-revised"]["h"]["save"] == PINS["load"]["initial"], "Invalid handoff")
    for name in ("solo", "first", "second"):
        require((root / name / "psii.sav").read_bytes() == saved, "Unequal final saves")
        backup = (root / name / "psii.sav.bak").read_bytes()
        require(recording.sha(backup) == PINS["cold1"]["b"]["save"], "Wrong backup")
    print(f"First link including process startup {duration:.3f} s, {size(root)} bytes", flush=True)

    profile = root / "reload"
    profile.mkdir()
    path = profile / "psii.sav"
    path.write_bytes(saved)
    rec = ROOT / "recordings/load.rec"
    raw = rec.read_bytes()
    require(recording.sha(raw) == PINS["load"]["input"], "Unexpected reload recording")
    total, changes = recording.parse(raw, saved)
    pads = b"".join(recording.expand(total, changes))
    begin = time.perf_counter()
    subprocess.run([route, rom, rec, profile], check=True)
    frames, _, _, _, _, result, end = read_table(profile / "route.txt", pads)
    require(end == (0, 0) and path.read_bytes() == saved, "Reload changed cartridge data")
    print(check_save("load", profile, saved, path.read_bytes(), result, frames))
    print(f"Reload and check {time.perf_counter()-begin:.3f} s, {size(profile)} bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("route", type=Path)
    parser.add_argument("rom", type=Path)
    parser.add_argument("root", type=Path)
    args = parser.parse_args()
    measure(args.exe, args.route, args.rom, args.root)
