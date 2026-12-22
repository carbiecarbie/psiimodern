"""Run the original 18 routes plus the three frozen shared cases, without SDL."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from functools import partial
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading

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


# Fourteen routes start from the same blank cartridge and the same first
# inputs. Each resumes from its parent after the last frame that both inputs
# determine. The verifier derives that frame again from the recordings. The
# listed order is the priority: saves first, because others wait for them.
# `opening` repeats 1,299 of these frames on purpose, as a complete control.
FAMILY = (("battle", "-", 0), ("town", "battle", 3849), ("save", "town", 3929),
          ("save-revised", "save", 4781), ("cold1", "battle", 1559),
          ("transition", "battle", 4349), ("pause", "town", 3854), ("new-game", "town", 3854),
          ("qualify", "battle", 719), ("poll-resume", "battle", 465), ("poll-after", "battle", 446),
          ("poll-on", "battle", 445), ("poll-pulse", "battle", 445), ("poll-before", "battle", 444))
# The other boots, in order, with the route whose cartridge each one needs.
OTHERS = (("load", "save-revised"), ("cold2", "cold1"), ("primary", "save-revised"),
          ("mirror", "save-revised"), ("mid", None), ("late", None))
# SHA-256 of each complete history of the original program. A state lost by
# every lane at a branch would pass the lane comparison and fail here. Take new
# values only from a --cold run whose difference has been explained.
LEDGERS = json.loads(Path(__file__).with_name("route-ledgers.json").read_text())


def shared(name, src):
    path = src / "inputs" / (name + ".rec")
    data = path.read_bytes()
    start = path.with_suffix(".sav").read_bytes()
    require((recording.sha(data), recording.sha(start)) == SHARED[name], f"{name}: shared inputs")
    return path, start, recording.parse(data, start)[0]


def expected_save(name, start):
    # A new game initializes all four blank pairs. A reload has no write.
    return routes.PINS["cold1"]["b"]["save"] if name == "pause" else recording.sha(start)


def capture(args, root, ready=None, cold=False):
    def linked(name):
        path, start, count = shared(name, args.short)
        profile = root / name
        profile.mkdir()
        (profile / "psii.sav").write_bytes(start)
        subprocess.run([args.exe, args.rom, path, profile, "--reference"], check=True)
        ended(name, start, count)

    def ended(name, start, count, inherited=0):
        require(recording.sha(routes.logical(root / name)) == expected_save(name, start),
                f"{name}: incorrect final cartridge")
        print(name, count, "reference frames,", inherited, "inherited", flush=True)

    def alone(name):
        linked(name) if name in SHARED else routes.boot(args.exe, args.rom, root, name, reference=True)

    parents, inherited = {name: frame for name, _, frame in FAMILY}, {}

    def finish(name, text):
        if not text:
            return  # a boot of its own is already checked
        inherited[name] = int(text.split()[-2])
        require(text.endswith(" inherited") and inherited[name] == parents[name], f"{name}: frames executed")
        if name in SHARED:
            _, start, count = shared(name, args.short)
            ended(name, start, count, inherited[name])
        else:
            routes.ended(name, root, text)

    if cold:
        routes.capture(args.exe, args.rom, root, reference=True,
                       extra={name: partial(linked, name) for name in SHARED},
                       ready=ready, workers=4)
    else:
        # Four producers: `opening`, two routes of the family and one other.
        routes.begin(root)
        branched(alone, partial(family, args, root, [], " frames, "), finish, ready)
    routes.verify(root)
    total = sum(prepare(args, root, name)[2] for name in (*routes.NAMES, *SHARED))
    shared_rows = sum(inherited.values())
    require(total == 88600 and shared_rows == (0 if cold else 29139), "Incomplete route inventory")
    print("Captured", total, "frames of 21 routes,", total - shared_rows, "executed and",
          shared_rows, "inherited", flush=True)


def prepare(args, root, name):
    if name in SHARED:
        path, start, count = shared(name, args.short)
        return path, start, count, expected_save(name, start)
    path, start, masks = routes.inputs(name, root)
    return path, start, len(masks), routes.PINS[name]["b"]["save"]


def history(folder, name, count, digest, published):
    """Compare a finished history with values that no lane of this run supplied."""
    require((folder / "publications.txt").read_text().split() == [str(published)] * 3,
            f"{name}: save publications")
    ledger = (folder / "ledger.txt").read_bytes()
    require(ledger.count(b"\n") == count, f"{name}: ledger size")
    require(recording.sha(ledger) == digest,
            f"{name}: history {recording.sha(ledger)} differs from the pinned complete boot")


def lineage(root, name, count):
    """Check where a history's first rows came from. Return the rows it executed."""
    donor, frame, digest, own = (root / name / "lineage.txt").read_text().split()
    frame, own = int(frame), int(own)
    require(frame + own == count and own > 0, f"{name}: frames executed")
    if donor == "power-on":
        require((frame, digest) == (0, "-"), f"{name}: origin")
        return own
    # The donor may still be writing, but these rows were already checked.
    def first(folder):
        with (root / folder / "ledger.txt").open("rb") as log:
            return [next(log, b"") for _ in range(frame)]
    rows = first(name)
    require(rows == first(donor) and recording.sha(rows[-1].rstrip(b"\n")) == digest,
            f"{name}: inherited rows differ from {donor}")
    return own


def inspect(args, root, steps, name, origin=("-", 0)):
    """Check one finished route. Return its frames and how many it executed."""
    _, start, count, end = prepare(args, root, name)
    folder = root / name
    coverage.counts(steps, folder, battle=name == "battle")
    outputs = [routes.logical(folder / str(i)) for i in range(3)]
    require(outputs[0] == outputs[1] == outputs[2] and recording.sha(outputs[0]) == end,
            f"{name}: final cartridge")
    history(folder, name, count, LEDGERS[name], routes.cartridge_counts(name, start, outputs[0])[1])
    own = lineage(root, name, count)
    require(count - own == origin[1] and (folder / "lineage.txt").read_text().split()[0]
            == ("power-on" if origin[0] == "-" else origin[0]), f"{name}: wrong donor")
    if outputs[0] != recording.BLANK:
        (folder / "psii.sav").write_bytes(outputs[0])
    return count, own


def boot(args, root, name):
    """Run one route from power-on in its own process."""
    path, start, count, _ = prepare(args, root, name)
    # One detailed pass uses the continuous single-phase implementation.
    # The accelerated pass compares every event, the player path every hash.
    cmd = [args.exe, args.rom, path, root / name, "--control", "--spread"]
    if start != recording.BLANK:
        initial = root / (name + ".sav")
        initial.write_bytes(start)
        cmd.extend(["--initial", initial])
    print("Verifying", name, count, flush=True)
    subprocess.run(cmd, check=True)


def follow(command, ending, done, watch):
    """Run one program that reports several routes. Pass on each finished one."""
    finished = []
    with subprocess.Popen(command, stdout=subprocess.PIPE, text=True, encoding="utf-8") as process:
        watch(process)
        try:
            for line in process.stdout:
                name, _, text = line.strip().partition(": ")
                if ending in text:
                    finished.append(name)
                    done(name, text)
                else:
                    print(line, end="", flush=True)
        except BaseException:
            process.kill()
            raise
    require(process.returncode == 0, "The route family failed")
    return finished


def family(args, root, options, ending, done, watch):
    """Run the related routes in one process. Report each one as it finishes."""
    lines = []
    for name, donor, frame in FAMILY:
        path, start, _, _ = prepare(args, root, name)
        require(start == recording.BLANK, f"{name}: a family shares one blank cartridge")
        lines.append(f"{name} {donor} {frame} {path}\n")
    listing = root / "family.txt"
    listing.write_text("".join(lines), encoding="utf-8", newline="\n")
    finished = follow([args.exe, args.rom, listing, root, "--family", *options], ending, done, watch)
    require(sorted(finished) == sorted(name for name, _, _ in FAMILY), "Missing family route")


def branched(alone, together, finish, ready=None):
    """Run one permanent complete boot, one family and one queue of other boots.

    The first failure ends the family's process, starts no other boot and
    delivers nothing more. A boot already running alone ends by itself.
    """
    results, changed, broken, programs = {}, threading.Condition(), [], []

    def stop(error):
        with changed:
            broken.append(error)
            for process in programs:
                process.kill()
            changed.notify_all()

    def watch(process):
        with changed:
            programs.append(process)
            if broken:
                process.kill()

    def done(name, text=""):
        try:
            value = finish(name, text)
            with changed:
                require(not broken, f"{name}: finished after another route failed")
                require(name not in results, f"{name}: finished twice")
                results[name] = value
                if ready:
                    routes.deliver(name, results, ready)
                changed.notify_all()
        except BaseException as error:
            stop(error)  # before its program has closed
            raise

    def guard(task):
        try:
            task()
        except BaseException as error:
            stop(error)

    def boot(name):
        alone(name)
        done(name)

    def queue():
        waiting = list(OTHERS)
        while waiting:
            def ready_item():
                return next((x for x in waiting if x[1] is None or x[1] in results), None)
            with changed:
                changed.wait_for(lambda: broken or ready_item())
                if broken:
                    return
                item = ready_item()
            waiting.remove(item)
            boot(item[0])

    with ThreadPoolExecutor(3) as pool:
        jobs = [pool.submit(guard, task) for task in
                (partial(boot, "opening"), partial(together, done, watch), queue)]
        for job in jobs:
            job.result()
    if broken:
        raise broken[0]  # the others only follow from it
    return results


def matrix(args, root):
    root.mkdir()
    steps = coverage.walk(coverage.read_rom(args.rom, "Rev A"))
    names = {*routes.NAMES, *SHARED}
    require(names == LEDGERS.keys() == {"opening", *(row[0] for row in (*FAMILY, *OTHERS))}
            and len(names) == 1 + len(FAMILY) + len(OTHERS), "Route inventory changed")

    def check(name):
        boot(args, root, name)
        return inspect(args, root, steps, name)

    if args.cold:
        results = routes.schedule(check, 5, SHARED)
    else:
        origins = {name: (donor, frame) for name, donor, frame in FAMILY}

        def finish(name, text):
            if text:
                print(f"{name}: {text}", flush=True)
            return inspect(args, root, steps, name, origins.get(name, ("-", 0)))
        # The family runs at most three routes, so at most five run at once.
        results = branched(partial(boot, args, root),
                           partial(family, args, root, ["--control", "--spread"], "verified "), finish)
    require(results.keys() == names, "Incomplete route inventory")
    total, own = (sum(column) for column in zip(*results.values()))
    require(total == 88600 and total - own == (0 if args.cold else 29139), "Incomplete route inventory")
    print("Verified", total, "frames per pass,", own, "executed and", total - own, "inherited", flush=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("mode", choices=("capture", "matrix"))
    ap.add_argument("exe", type=Path)
    ap.add_argument("rom", type=Path)
    ap.add_argument("short", type=Path)
    ap.add_argument("--keep", type=Path)
    ap.add_argument("--cold", action="store_true", help="Boot every route from power-on")
    args = ap.parse_args()
    task = partial(capture, cold=args.cold) if args.mode == "capture" else matrix
    if not args.keep and os.environ.get("PSII_TEST_OUTPUT"):
        args.keep = Path(os.environ["PSII_TEST_OUTPUT"]) / args.mode
    if args.keep:
        require(routes.private_output(args.keep), "Evidence must stay outside Git")
        task(args, args.keep)
    else:
        with tempfile.TemporaryDirectory() as temp:
            task(args, Path(temp) / "cases")
