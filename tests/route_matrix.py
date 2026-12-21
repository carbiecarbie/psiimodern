"""Run the original 18 routes plus the three frozen shared cases, without SDL."""
import argparse
from functools import partial
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import routes
from evidence import require
import recording
import coverage

SHARED = {
    "pause": ("7a7351755b9ec0c349ab7e539cd1f062f9cb6923970a15a120556688200ac886",
              "7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f"),
    "mid": ("e1160c22a13531d90d569fe98d717b16127c70c69ed0ce892d20e73e08fe7cc4",
            "0ee0e03698db55658696a0adb56064960a5eb543e650b15e5429649e20e9815c"),
    "late": ("46bd7af264b9986e5efe7e935a923211b5392d6a1b02acaabcb4ed217640594e",
             "076a5e4896755909d9d8e3dac256b4d2e5628b6dbf82efcbd345f03150f199ff"),
}


def shared(name, src):
    path = src / "inputs" / (name + ".rec")
    data = path.read_bytes()
    start = path.with_suffix(".sav").read_bytes()
    require((recording.sha(data), recording.sha(start)) == SHARED[name], f"{name}: shared inputs")
    return path, start, recording.parse(data, start)[0]


def expected_save(name, start):
    # A new game initializes all four blank pairs. A reload has no write.
    return routes.PINS["cold1"]["b"]["save"] if name == "pause" else recording.sha(start)


def capture(args, root, ready=None):
    def linked(name):
        path, start, count = shared(name, args.short)
        profile = root / name
        profile.mkdir()
        (profile / "psii.sav").write_bytes(start)
        subprocess.run([args.exe, args.rom, path, profile, "--reference"], check=True)
        require(recording.sha(routes.logical(profile)) == expected_save(name, start),
                f"{name}: incorrect final cartridge")
        print(name, count, "reference frames", flush=True)

    routes.capture(args.exe, args.rom, root, reference=True,
                   extra={name: partial(linked, name) for name in SHARED},
                   ready=ready, workers=4)
    routes.verify(root)


def matrix(args, root):
    root.mkdir()
    steps = coverage.walk(coverage.read_rom(args.rom, "Rev A"))

    def check(name):
        if name in SHARED:
            path, start, count = shared(name, args.short)
            end = expected_save(name, start)
        else:
            path, start, masks = routes.inputs(name, root)
            count = len(masks)
            end = routes.PINS[name]["b"]["save"]
        folder = root / name
        # One detailed pass uses the continuous single-phase implementation.
        # The accelerated pass compares every event, the player path every hash.
        cmd = [args.exe, args.rom, path, folder, "--control", "--spread"]
        if start != recording.BLANK:
            initial = root / (name + ".sav")
            initial.write_bytes(start)
            cmd.extend(["--initial", initial])
        print("Verifying", name, count, flush=True)
        subprocess.run(cmd, check=True)
        coverage.counts(steps, folder, battle=name == "battle")
        outputs = [routes.logical(folder / str(i)) for i in range(3)]
        require(outputs[0] == outputs[1] == outputs[2] and recording.sha(outputs[0]) == end,
                f"{name}: final cartridge")
        if outputs[0] != recording.BLANK:
            (folder / "psii.sav").write_bytes(outputs[0])
        with (folder / "ledger.txt").open("rb") as log:
            require(sum(1 for _ in log) == count, f"{name}: ledger size")
        return count

    counts = routes.schedule(check, 5, SHARED)
    total = sum(counts.values())
    require(total == 88600, "Incomplete route inventory")
    print("Verified", total, "frames per pass", flush=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("mode", choices=("capture", "matrix"))
    ap.add_argument("exe", type=Path)
    ap.add_argument("rom", type=Path)
    ap.add_argument("short", type=Path)
    ap.add_argument("--keep", type=Path)
    args = ap.parse_args()
    task = capture if args.mode == "capture" else matrix
    if not args.keep and os.environ.get("PSII_TEST_OUTPUT"):
        args.keep = Path(os.environ["PSII_TEST_OUTPUT"]) / args.mode
    if args.keep:
        require(routes.private_output(args.keep), "Evidence must stay outside Git")
        task(args, args.keep)
    else:
        with tempfile.TemporaryDirectory() as temp:
            task(args, Path(temp) / "cases")
