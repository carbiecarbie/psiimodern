"""Play the public recordings on Android phones and compare them with Windows.

Copies `console_run`, the cartridges and the recordings to one new folder on
each phone, compares the picture, raw sound, filtered sound and save of every
recording, and deletes that folder, also after an error. Installs nothing and
changes no setting. Ends with code 1 after any difference, missing recording or
result, interrupted recording, lost connection or leftover file.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import secrets
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import checks
import recording

AWAY = "/data/local/tmp/psiimodern-console-"
MODES = ("check", "heard")
FIRST = ("opening", "town", "battle")
OLD = "fcd032ded2235171f51db316ad1b7688fbbdafe4"
FIELDS = ("picture", "sound", "save")


def inventory(limits):
    """Exactly the pinned recordings and the three of the first US release."""
    pinned = set(json.loads((ROOT / "tools/reference-hashes.json").read_text())) - {"mapping"}
    if len(pinned) != 18 or set(limits) != pinned | {f"first-{name}" for name in FIRST}:
        raise RuntimeError(f"Recordings missing or not pinned: {sorted(set(limits) ^ pinned)}")
    return {(mode, name) for mode in MODES for name in limits}


def outputs(text, mode):
    """Digests and frame count of one complete run in this mode, and nothing else."""
    found = re.fullmatch(r"Outputs ([0-9a-f]{64}) ([0-9a-f]{64}) ([0-9a-f]{64})\n"
                         rf"{mode} (\d+) frames \d+\.\d+ s \d+\.\d+ frames/s, processor \d+\.\d+ s\n", text)
    if not found:
        raise RuntimeError("No complete result: " + text.strip()[-300:])
    return (*found.groups()[:3], int(found[4]))


def compare(name, expected, actual, limit):
    """An error for each field that differs. A short run is never equal."""
    errors = [f"{name}: {field} DIFFERENT" for field, a, b in zip(FIELDS, expected, actual) if a != b]
    if expected[3] != limit or actual[3] != limit:
        errors.append(f"{name}: {expected[3]} and {actual[3]} of {limit} frames")
    return errors


def command(args, limit):
    done = subprocess.run([str(a) for a in args], capture_output=True, text=True, timeout=limit)
    if done.returncode:
        raise RuntimeError(f"{Path(str(args[0])).name} ended with {done.returncode}: {(done.stderr or done.stdout).strip()[-300:]}")
    return done.stdout.replace("\r", "")


def prepare(folder):
    """Every recording, with the first US release under its own name."""
    limits = {}
    for path in sorted((ROOT / "recordings").glob("*.rec")):
        raw = path.read_bytes()
        (folder / path.name).write_bytes(raw)
        limits[path.stem] = int(raw.decode("ascii").rstrip().rsplit(" ", 1)[1])
        if path.stem in FIRST:
            head = (f"psiimodern-input 1\nrom {OLD}\ncart {recording.sha(recording.BLANK)}\n"
                    "timing ntsc-v1\npower 0\noptions normal 1 1\n")
            (folder / f"first-{path.stem}.rec").write_bytes(head.encode() + raw.split(b"power 0\n", 1)[1])
            limits["first-" + path.stem] = limits[path.stem]
    return limits


def reference(tool, roms, folder, limits, jobs):
    """Run everything on this computer. Two recordings make the saves of four others."""
    results = {}

    def play(name, mode):
        start = folder / f"{name}.sav"
        out = folder / f"{name}.end" if mode == "check" else "-"
        text = command([tool, mode, roms["first" if name.startswith("first-") else "rom"], folder / f"{name}.rec",
                        start if start.exists() else "-", 0, out], 900)
        (folder / f"{mode}-{name}.txt").write_text(text)
        results[mode, name] = outputs(text, mode)

    makers = ("cold1", "save-revised")
    users = ("cold2", "load", "primary", "mirror")
    with ThreadPoolExecutor(jobs) as pool:
        early = [pool.submit(play, n, m) for m in MODES for n in limits if n not in users and n not in makers]
        list(pool.map(lambda n: play(n, "check"), makers))
        first, save = ((folder / f"{n}.end").read_bytes() for n in makers)
        starts = dict(zip(users, (first, save, checks.corrupt(save, False), checks.corrupt(save, True))))
        for name, data in starts.items():
            (folder / f"{name}.sav").write_bytes(data)
        late = [pool.submit(play, n, "heard") for n in makers] + [pool.submit(play, n, m) for m in MODES for n in users]
        for job in early + late:
            job.result()
    return results


def phone(adb, serial, tool, roms, folder, limits, expected, spins):
    def remote(*args, limit=1800):
        return command([adb, "-s", serial, *args], limit)

    # A name of its own, so that nothing else is ever deleted.
    away = AWAY + secrets.token_hex(4)
    say, errors = [], []
    try:
        model = remote("shell", "getprop ro.product.model").strip()
        abi = remote("shell", "getprop ro.product.cpu.abi").strip()
        say.append(f"{model} ({abi})")
        if abi != "arm64-v8a":
            raise RuntimeError("Not a 64-bit ARM phone")
        if old := remote("shell", f"ls -d {AWAY}* 2>/dev/null || true").strip():
            raise RuntimeError(f"{old} already exists. Look at it first")
    except Exception as error:
        return "\n".join(say + [f"{serial}: FAILED {error}"]), True
    made = False
    try:
        remote("shell", f"mkdir {away}")
        made = True
        remote("push", tool, f"{away}/console_run")
        for kind, path in roms.items():
            remote("push", path, f"{away}/{kind}.bin")
        for name in limits:
            remote("push", folder / f"{name}.rec", f"{away}/{name}.rec")
            if (folder / f"{name}.sav").exists():
                remote("push", folder / f"{name}.sav", f"{away}/{name}.sav")
        remote("shell", f"chmod 700 {away}/console_run")

        def play(name, mode):
            rom = "first" if name.startswith("first-") else "rom"
            start = f"{name}.sav" if (folder / f"{name}.sav").exists() else "-"
            text = remote("shell", f"cd {away} && ./console_run {mode} {rom}.bin {name}.rec {start} {spins} 2>&1")
            (folder / f"{serial}-{mode}-{name}.txt").write_text(text)
            return outputs(text, mode)

        def job(item):
            mode, name = item
            try:
                return compare(f"{mode} {name}", expected[item], play(name, mode), limits[name])
            except Exception as error:
                return [f"{mode} {name}: FAILED {error}"]

        # Results do not depend on speed, so these share the processor.
        items = sorted(((mode, name) for mode in MODES for name in limits), key=lambda i: -limits[i[1]])
        with ThreadPoolExecutor(3) as pool:
            for found in pool.map(job, items):
                errors += found
        say.append(f"{len(items)} runs of {len(limits)} recordings, {2 * sum(limits.values())} frames, {len(errors)} differences")
    except Exception as error:
        errors.append(f"FAILED {error}")
    finally:
        try:
            if made:
                remote("shell", f"rm -rf {away}")
            left = remote("shell", f"ls -d {away} 2>/dev/null || true").strip()
            errors += [f"STILL ON THE PHONE {left}"] if left else []
            say += [] if left else ["Removed from the phone"]
        except Exception as error:
            errors.append(f"NOT REMOVED {away}: {error}")
    return "\n".join(say + errors), bool(errors)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("output", type=Path, help="new folder outside the checkout")
    parser.add_argument("--adb", required=True)
    parser.add_argument("--windows", required=True, type=Path, help="console_run.exe")
    parser.add_argument("--phone", required=True, type=Path, help="console_run for arm64-v8a")
    parser.add_argument("--rom", required=True, type=Path, help="US/Europe Rev A")
    parser.add_argument("--first", required=True, type=Path, help="first US release")
    parser.add_argument("--serial", action="append", help="only this phone")
    parser.add_argument("--spins", type=int, default=0)
    parser.add_argument("--jobs", type=int, default=8)
    args = parser.parse_args()
    if not 0 <= args.spins <= 1000000:
        parser.error("--spins is from 0 to 1000000")
    if args.output.resolve().is_relative_to(ROOT):
        parser.error("Keep the output outside the checkout")
    listed = [line.split() for line in command([args.adb, "devices"], 60).splitlines()[1:] if line.strip()]
    asked = [r for r in listed if not args.serial or r[0] in args.serial]
    ready = [r[0] for r in asked if r[1] == "device"]
    if not ready or len(ready) != len(asked) or len(ready) < len(args.serial or ()):
        sys.exit(f"Not every phone is ready: {listed}")
    args.output.mkdir()
    limits = prepare(args.output)
    wanted = inventory(limits)
    roms = {"rom": args.rom, "first": args.first}
    expected = reference(args.windows, roms, args.output, limits, args.jobs)
    if set(expected) != wanted:
        raise RuntimeError("Missing results on this computer")
    print(f"{len(expected)} runs on this computer", flush=True)
    with ThreadPoolExecutor(len(ready)) as pool:
        reports = list(pool.map(lambda s: phone(args.adb, s, args.phone, roms, args.output, limits, expected, args.spins), ready))
    for text, _ in reports:
        print(text + "\n")
    (args.output / "result.json").write_text(json.dumps({s: {"passed": not bad, "report": text}
                                                         for s, (text, bad) in zip(ready, reports)}, indent=2))
    sys.exit(any(bad for _, bad in reports))


if __name__ == "__main__":
    main()
