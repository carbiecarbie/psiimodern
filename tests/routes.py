"""Run the physical recordings from cold power in independent disposable profiles."""
import argparse
import bisect
from collections import Counter, deque
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import checks
from evidence import require
import qualify
import recording
import timing

PINS = json.loads((ROOT / "tools/reference-hashes.json").read_text())
POLLS = ("qualify", *("poll-" + name for name in qualify.CONTROLS))
FIRST = (*checks.ROUTES, "save-revised", "save", "cold1", *POLLS)
CONTINUE = ("cold2", "load", "primary", "mirror")
NAMES = FIRST + CONTINUE
PRIORITY = ("opening", "cold1", "save-revised", "battle", "town", "save", "transition")


def private_output(path):
    target = path.resolve()
    return not target.is_relative_to(ROOT) and not any(
        (p / ".git").exists() for p in (target, *target.parents))


def inputs(name, root):
    start = recording.BLANK
    if name == "cold2":
        start = (root / "cold1/psii.sav").read_bytes()
    if name in ("load", "primary", "mirror"):
        start = (root / "save-revised/psii.sav").read_bytes()
        if name != "load":
            start = checks.corrupt(start, name == "mirror")
    rec = ROOT / "recordings" / (name + ".rec")
    raw = rec.read_bytes()
    require(recording.sha(raw) == PINS[name]["input"] and recording.sha(start) == PINS[name]["initial"],
            f"{name}: v3 recording or starting cartridge mismatch")
    total, changes = recording.parse(raw, start)
    return rec, start, b"".join(recording.expand(total, changes))


def logical(folder):
    path = folder / "psii.sav"
    return path.read_bytes() if path.exists() else recording.BLANK


def schedule(run, workers, extra=(), ready=None):
    """Start long boots early. Only linked boots need the two new saves."""
    first = (*PRIORITY, *extra, *(n for n in FIRST if n not in PRIORITY))
    require(set(PRIORITY) <= set(FIRST) and len(set(first)) == len(first)
            and not set(first).intersection(CONTINUE),
            "Duplicate recording job")
    # Keep unstarted boots out of the executor. A failed writer or
    # reader then waits only for the other in-flight profiles to close.
    queue, running, results = deque(first), {}, {}
    with ThreadPoolExecutor(workers) as pool:
        while queue or running:
            while queue and len(running) < workers:
                name = queue.popleft()
                running[pool.submit(run, name)] = name
            done, _ = wait(running, return_when=FIRST_COMPLETED)
            for job in done:
                name = running.pop(job)
                results[name] = job.result()
                if name in ("cold1", "save-revised") and {"cold1", "save-revised"} <= results.keys():
                    queue.extendleft(reversed(CONTINUE))
                if ready:
                    deliver(name, results, ready)
    return results


def deliver(name, results, ready):
    """Pass on finished routes. Both save endpoint checks also read cold1."""
    if name == "cold1":
        for saved in ("save", "save-revised"):
            if saved in results:
                ready(saved)
    if name not in ("save", "save-revised") or "cold1" in results:
        ready(name)


def begin(root):
    require(len(set(NAMES)) == len(NAMES) == 18 and set(NAMES) == set(PINS) - {"mapping"}
            == {p.stem for p in (ROOT / "recordings").glob("*.rec")}, "Recording inventory changed")
    require(private_output(root), "Keep profiles outside Git")
    root.mkdir()


def ended(name, root, text):
    require(recording.sha(logical(root / name)) == PINS[name]["b"]["save"] == PINS[name]["h"]["save"],
            f"{name}: logical save differs from the pinned controls")
    print(name, text, flush=True)


def boot(exe, rom, root, name, reference=False):
    rec, before, _ = inputs(name, root)
    folder = root / name
    folder.mkdir()
    if before != recording.BLANK:
        (folder / "psii.sav").write_bytes(before)
    args = [exe, rom, rec, folder]
    if reference:
        args.append("--reference")
    result = subprocess.run(args, check=True, stdout=subprocess.PIPE, text=True)
    ended(name, root, result.stdout.strip())


def capture(exe, rom, root, *, reference=False, extra=None, ready=None, workers=4):
    begin(root)

    def run(name):
        return extra[name]() if extra and name in extra else boot(exe, rom, root, name, reference)

    schedule(run, workers, extra or (), ready)


FRAME = "frame tick buttons mode map x y window cursor message pad remaining demo script event window_1 window_2"
ENTRY = "frame tick pc sr selector seed assertion taken ack mode pause"


def port_value(mask, port, high):
    # Active-low pins 0..5. TH low grounds pins 2 and 3 on the connected pad.
    if port:
        return 127 if high else 63
    levels = 127 if high else 51
    for pin, button in enumerate("UDLRBC" if high else "UD--AS"):
        if button != "-" and mask & (1 << recording.KEYS.index(button)):
            levels &= ~(1 << pin)
    return levels


def read_table(path, pads, collect_events=False):
    frames, polls, entries, returns, queue = [], {}, [], [], []
    result = dict(marker_counts=Counter(), control=[], save_and_battle=[], calls=[])
    events = [] if collect_events else None
    frame_keys = FRAME.split()
    entry_keys = ENTRY.split()
    handler_keys = ("pc", "sr", "selector", "seed", "mode", "pause")
    end = None
    last = 0
    with path.open() as stream:
        for line in stream:
            kind, *fields = line.split()
            i, t, *data = map(int, fields)
            require(end is None and i == len(frames) and last <= t, f"Bad event order at {i}")
            last = t
            if kind == "F":
                row = dict(zip(frame_keys, (i, t, *data), strict=True))
                require(i < len(pads) and row["buttons"] == pads[i], f"Wrong input at {i}")
                frames.append(row)
                if collect_events:
                    events.append(dict(kind="F", **row))
            elif kind == "R":
                pc, port, direction, latch, value = data
                high = bool(latch & 64)
                require((direction, pc) == (64, 0x5ca8 if high else 0x5c98)
                        and value == port_value(pads[i], port, high), f"Wrong pad read at {i}")
                polls.setdefault(i, []).append((port, high))
                if collect_events:
                    events.append(dict(kind="R", frame=i, tick=t, pc=pc, port=port, value=value))
            elif kind == "H":
                row = dict(zip(entry_keys, (i, t, *data), strict=True))
                entries.append(row)
                if collect_events:
                    events.append(dict(kind="H", frame=i, tick=t, **{k: row[k] for k in handler_keys}))
            elif kind == "T":
                require(len(returns) + 1 == len(entries) and data == [entries[-1]["pc"]],
                        f"Missing return to interrupted work at {i}")
                returns.append(t)
                if collect_events:
                    events.append(dict(kind="T", frame=i, tick=t, pc=data[0]))
            elif kind == "W":
                pc, width, value = data
                queue.append((t, pc, width, value))
                if collect_events:
                    events.append(dict(kind="W", frame=i, tick=t, pc=pc, width=width, value=value))
            elif kind == "C":
                result["control"].append(i)
                if collect_events:
                    events.append(dict(kind="C", frame=i, tick=t))
            elif kind == "L":
                result["calls"].append((t, *data))
            elif kind == "I":
                result["marker_counts"][f"{data[0]:x}"] += 1
                result["save_and_battle"].append((i, t, *data))
                if collect_events:
                    events.append(dict(kind="I", frame=i, tick=t, pc=data[0], d0=data[1]))
            elif kind == "E":
                if collect_events:
                    require(t == frames[-1]["tick"] and len(data) == 2, "Wrong final local boundary")
                end = tuple(data)
            else:
                raise ValueError(f"Unknown event {kind}")
    require(len(frames) == len(pads) and len(entries) == len(returns) > 0 and end is not None,
            "Incomplete local run")
    require(polls and all(values == [(0, False), (0, True), (1, False), (1, True)]
                          for values in polls.values()), "Missing controller phase or port")
    if collect_events:
        return frames, polls, entries, returns, queue, result, end, events
    return frames, polls, entries, returns, queue, result, end


def classify(entries, returns, queue, calls):
    times = [item[0] for item in queue]
    dispatches = [item[0] for item in calls]
    counts, combat = Counter(), []
    for i, entry in enumerate(entries):
        row = entry.copy()
        j = bisect.bisect_right(times, row["tick"])
        for side, index in (("prev", j-1), ("next", j)):
            write = queue[index] if 0 <= index < len(queue) else (None,)*4
            row.update(zip((side + "_" + k for k in ("tick", "pc", "width", "value")), write))
        # Preserve local half ticks and PCs. v3 starts and stops elsewhere.
        category = timing.classify(row, returns[i-1] if i else None, returns[i],
                                   period=2*timing.PERIOD, object_pcs=(0x31a,), sprite_pcs=(0x516,))
        if category in ("entry effect", "object loop", "sprite loop"):
            require(row["prev_width"] == row["next_width"] == 1, "Expected a selector byte store")
            if category != "entry effect":
                k = bisect.bisect_right(dispatches, row["assertion"])
                require(0 < k < len(calls), "Missing combat call or completion")
                start, caller, stack = calls[k-1]
                finish, following, restored = calls[k]
                require(caller == (0x8768 if category == "object loop" else 0x876e)
                        and following == caller+6 and stack == restored
                        and returns[i-1] < start < row["assertion"]
                        and returns[i] < finish < row["next_tick"], "Combat call did not straddle IRQ")
                combat.append((row["frame"], category, hex(row["pc"])))
        counts[category] += 1
    return counts, combat


def check_polls(name, frames, polls, entries, returns, queue):
    require({445, 467, 468, 719, 720, 723, 724} <= polls.keys()
            and not set(range(446, 466)).intersection(polls), "Wrong poll gap")
    resume = min(i for i in polls if i > 445)
    # A later local read requires independent evidence of the intervening work.
    # Do not move the physical input, or count a missing read as a released pad.
    if resume != 466:
        index = next(i for i, r in enumerate(entries) if r["frame"] == 466)
        current, following = entries[index:index+2]
        writes = [(t, pc, width, value) for t, pc, width, value in queue
                  if current["tick"] < t < following["tick"]]
        require(resume == 467 and current["pc"] == 0x5f32 and not current["selector"]
                and len(writes) == 1 and writes[0][1:] == (0x620e, 1, 36)
                and returns[index] < writes[0][0] < following["assertion"]
                and following["selector"] == 36 and frames[466]["pad"] == frames[445]["pad"],
                "Unexplained delay in polling")
    for i in (445, resume, 467, 468, 719, 720, 723, 724):
        require(bool(frames[i]["pad"] & 0x1000) == bool(frames[i]["buttons"] & 32),
                f"B decoded incorrectly at {i}")
    if name == "poll-pulse":
        require(not any(row["pad"] & 0x1010 for row in frames[445:468]), "Pulse reached the game")
    return f"reads resume at {resume} (both v3 references at 466)"


def check_save(name, folder, before, after, result, frames):
    visits = result["save_and_battle"]
    saved = [i for i, _, pc, _ in visits if pc == 0xd610 and i > 4000]
    if name == "save":
        last = frames[-1]
        require(not saved and (last["mode"], last["window"], last["window_2"]) == (16, 36, 4)
                and after == (folder.parent / "cold1/psii.sav").read_bytes(),
                "Expected miss must leave the name window open and all slots empty")
        return "expected miss"
    key = "save" if name == "save-revised" else name
    checks.verify_save(key, before, after, result, frames)
    if name == "save-revised":
        require(saved == [4882] and (folder / "psii.sav.bak").read_bytes() ==
                (folder.parent / "cold1/psii.sav").read_bytes(), "Wrong first save or backup")
        return "slot 0 at 4882"
    if name == "load":
        require([pc for i, _, pc, _ in visits if i == 1673] == [0xd71e, 0xd75c],
                "Missing reload markers")
        require(2810 in result["control"] and all(checks.live(frames[i], 4)
                and (frames[i]["x"], frames[i]["y"]) == (280, 136+i-2809)
                for i in range(2809, 2826)) and not frames[2825]["remaining"],
                "Did not regain control and complete the step after the reload")
        return "slot 0 restored, step complete at 2825"
    if name in ("primary", "mirror"):
        require([pc for i, _, pc, _ in visits if i == 1442][-2:] == [0xd6d4, 0xd6fe],
                "Missing repair path")
    return "cartridge checked"


def cartridge_counts(name, before, after):
    """Byte writes and publications each route must make, set apart from any run."""
    expected = {"save-revised": (10240, 2), "primary": (1024, 1), "mirror": (1024, 1)}
    return expected.get(name, (0, 0) if before == after else (8192, 1))


def check(name, root, parsed=None):
    _, before, pads = inputs(name, root)
    folder = root / name
    frames, polls, entries, returns, queue, result, end = (
        read_table(folder / "route.txt", pads) if parsed is None else parsed)
    after = logical(folder)
    require(recording.sha(after) == PINS[name]["b"]["save"] == PINS[name]["h"]["save"],
            "Wrong final cartridge")
    require(end == cartridge_counts(name, before, after),
            f"Wrong cartridge write or publication counts {end}")
    counts, combat = classify(entries, returns, queue, result["calls"])
    if name in POLLS:
        endpoint = check_polls(name, frames, polls, entries, returns, queue)
    elif name in checks.ROUTES:
        endpoint = checks.endpoint(name, result, frames)
        if name in ("town", "new-game"):
            require((frames[3849]["x"], frames[3849]["y"]) == (728, 296), "Wrong first step")
        if name == "town":
            require(all(r["selector"] for r in entries if 3850 <= r["frame"] < 7450),
                    "Empty queue while walking")
        if name == "transition":
            require(frames[4185]["map"] == 4 and frames[4186]["map"] == 0 and endpoint[0] == 4350
                    and (frames[4349]["y"], frames[-1]["y"]) == (936, 952), "Wrong exit or step")
        if name == "battle":
            require(endpoint == (5837, 9349, 9558) and frames[6130]["buttons"] == 64
                    and any(i == 9559 and pc == 0xf428 for i, _, pc, _ in result["save_and_battle"]),
                    "Incomplete battle or field return")
            print("Local battle timing", dict(counts), combat)
            require([label for _, label, _ in combat] == ["object loop", "sprite loop"]
                    and counts["entry effect"] > 0, "Missing evidence of interrupted battle work")
    else:
        endpoint = check_save(name, folder, before, after, result, frames)
    print(name, "PASS", len(frames), "frames,", len(entries), "entries,",
          len(entries)-counts["queued"], "zero selectors,", endpoint, flush=True)
    return len(frames)


def verify(root):
    total = 0
    for name in NAMES:
        try:
            total += check(name, root)
        except Exception as error:
            raise ValueError(f"{name}: {error}") from error
    print(len(NAMES), "recordings verified,", total, "frames including shared prefixes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("rom", type=Path)
    parser.add_argument("--keep", type=Path, help="New private directory outside the repository")
    args = parser.parse_args()
    started = time.perf_counter()
    if args.keep:
        require(private_output(args.keep), "Use a separate private directory")
        capture(args.exe, args.rom, args.keep)
        verify(args.keep)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp) / "cases"
            capture(args.exe, args.rom, work)
            verify(work)
    print(f"Elapsed {time.perf_counter()-started:.3f} s")
