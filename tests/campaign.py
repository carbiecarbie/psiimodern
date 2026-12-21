"""Reproduce four sealed Rev A input tapes on a single build, using real disk handoffs."""
import argparse
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import recording
from evidence import require

# Only identities and lengths. The three private recordings and the four
# reference files are supplied outside the checkout. No checkpoint decoder.
FRAMES = (5150, 24461, 100000, 3639104)
TAPES = (
    "95971a40256103e3f7ebaba0942d454f60225f565c19b8c8642ddf5854c693e8",
    "d62d1c0d8cd51835cee8601c1fda19611e62780a77f1725074a529a5b72f34b5",
    "4c23140566734df7264eb7402e69ebba89c4e338d04581ccfef3bb883573c1d3",
    "ad19cdbb7991b42474b8d3a906f8bf6d985337e2a8388cc15746bc3f042818c1",
)
PREVIOUS = (
    "6c66eca482a67691e77105170fbc5f88041268ecd3a4d03023d621c14cda24ec",
    "bed315686b285a9882d0bd63581be35387ccdd945498f299d1bf7417770f057d",
    "af5005ea0dc58f005befde46b3d652e9c910b36e5d4b8ad83e50cf8e3e85be83",
    "928e558dc8950b4cc281dca055ce34b1302ced619816db3016c84c3402257afc",
)
SAVES = (
    "06b4588893b6db1ed91d5dbcce1affed12af781e2a5e192784fa8f1f470eb50f",
    "f6eb53bd655da33f165ce972f93ddff70e4b7bd5ddde297f92a2b61d97a6a909",
    "4848d2d424923e7f2800532946963ea608da616d0ff45ac9d1b11ecede5ccbda",
    "4848d2d424923e7f2800532946963ea608da616d0ff45ac9d1b11ecede5ccbda",
)


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def outputs(root, expected):
    saves = [(root / str(n) / "psii.sav").read_bytes() for n in range(3)]
    require(saves[0] == saves[1] == saves[2] and len(saves[0]) == 8192
            and recording.sha(saves[0]) == expected, "Cartridge handoff mismatch")
    return saves[0]


def audit(ledger, path, start, index):
    raw = path.read_bytes()
    require(recording.sha(raw) == TAPES[index], "Recording changed")
    n, changes = recording.parse(raw, start)
    require(n == FRAMES[index], "Unexpected route length")
    # The final transition releases all buttons. Expand separately from C++.
    pad = b"".join(recording.expand(n, changes)) + bytes(1)
    events = samples = last = 0
    with ledger.open("rb") as f:
        for i in range(1, n+1):
            row = f.readline().split()
            require(len(row) == 23 and int(row[0]) == i and int(row[13]) == pad[i-1]
                    and int(row[14]) == pad[i], f"Missing frame or input at {i}")
            require(last < int(row[1]) <= int(row[2])
                    and events + int(row[6]) == int(row[5])
                    and samples + int(row[7]) == int(row[4])
                    and int(row[3]) == int(row[1])*48000//107386350
                    and (int(row[4]), int(row[18])) == divmod(int(row[17])*48000, 107386350),
                    f"Missing event, audio or time at {i}")
            last, events, samples = int(row[2]), int(row[5]), int(row[4])
        require(not f.read(1), "Trailing history")
    result = digest(ledger)
    if index == 3:
        require(result == PREVIOUS[3] and events == 211057221481 and samples == 2915036724,
                "Ending differs from sealed history")
    return dict(frames=n, events=events, samples=samples, half_ticks=last, ledger=result)


def verify(args):
    exe = args.exe.resolve(strict=True)
    player = exe.with_name("native_history.exe").resolve(strict=True)
    native_id = digest(player)
    rom = args.rom.resolve(strict=True)
    directory = args.output.resolve()
    require(not directory.exists() and not directory.is_relative_to(ROOT)
            and not any((p / ".git").exists() for p in directory.parents),
            "Use a new private output directory outside Git")
    require(shutil.disk_usage(directory.parent).free >= 11*1024**3, "Insufficient space for run and reserve")
    tapes = [ROOT / "recordings/save-revised.rec", *args.tapes]
    binary = digest(exe)
    require(hashlib.sha1(rom.read_bytes()).hexdigest() == recording.ROM, "Unexpected cartridge")
    for i, (rec, history) in enumerate(zip(tapes, args.history, strict=True)):
        require(digest(rec) == TAPES[i] and digest(history) == PREVIOUS[i],
                f"Incorrect tape or comparison input at link {i+1}")
    directory.mkdir()
    start = recording.BLANK
    links = []
    for i, (rec, history) in enumerate(zip(tapes, args.history, strict=True)):
        begin = time.monotonic()
        folder = directory / str(i+1)
        require(digest(exe) == binary, "Build changed between boots")
        require(recording.parse(rec.read_bytes(), start)[0] == FRAMES[i], "Invalid linked input")
        command = [exe, rom, rec, folder, "--expected", history]
        if args.dedicated:
            command.append("--dedicated")
        if i:
            previous = directory / str(i)
            require(outputs(previous, SAVES[i-1]) == start, "Previous cartridge changed")
            command.extend(["--initial", previous / "0/psii.sav"])
        print("Cold boot", i+1, "of 4", flush=True)
        subprocess.run(command, check=True)
        require(digest(exe) == binary and digest(history) == PREVIOUS[i], "Comparison inputs changed")
        end = outputs(folder, SAVES[i])
        result = audit(folder / "ledger.txt", rec, start, i)
        # Cold-boot the actual player libraries, independent of the verifier.
        # Only a disk image can connect consecutive player runs.
        require(digest(player) == native_id, "Native player changed between boots")
        native = [player, rom, rec, folder / "ledger.txt", folder / "native"]
        if i:
            handoff = previous / "native/psii.sav"
            require(handoff.read_bytes() == start, "Native handoff changed")
            native.append(handoff)
        subprocess.run(native, check=True)
        require(digest(player) == native_id and digest(rec) == TAPES[i]
                and digest(folder / "ledger.txt") == result["ledger"]
                and (folder / "native/psii.sav").read_bytes() == end,
                "Native history or handoff mismatch")
        result.update(native=native_id, native_frames=FRAMES[i])
        if i == 3:
            require(start == end, "Final link changed the save")
        result.update(link=i+1, boot=recording.sha(start), saved=recording.sha(end),
                      tape=TAPES[i], comparison=PREVIOUS[i], exe=binary,
                      seconds=round(time.monotonic()-begin, 3))
        with (folder / "checked.json").open("x") as f:
            json.dump(result, f, sort_keys=True, indent=2)
        print(result, flush=True)
        links.append(result)
        start = end
    require(sum(item["frames"] for item in links) == 3768715, "Incomplete campaign")
    with (directory / "connected.json").open("x") as f:
        json.dump(links, f, sort_keys=True, indent=2)
    print("All four links verified", flush=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("exe", type=Path)
    ap.add_argument("rom", type=Path)
    ap.add_argument("output", type=Path)
    ap.add_argument("--tapes", nargs=3, type=Path, required=True, help="Links two, three and four")
    ap.add_argument("--history", nargs=4, type=Path, required=True, help="Three frame hash lists and one full ledger")
    ap.add_argument("--dedicated", action="store_true")
    verify(ap.parse_args())
