"""Compare local cold starts with the *existing* v3 captures. No emulator launch.

A nonzero exit means divergence (1) or missing/invalid evidence (2). Historical
route tables can be inspected with --tables-only, never used for acceptance.
"""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor, as_completed
from itertools import zip_longest
import json
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import routes
import catalog
import checks
import evidence
from evidence import require
import measure
from recording import BLANK, expand, parse, sha
from reference import digest

ROOT = routes.ROOT
CASES = dict(catalog.cases())
SHORT = ("pause", "mid", "late")
SHORT_INDEX = "ee349e9b098c1e05365d26d575bf0185a34078309fb6fadb063f5be8f3840400"
V3 = json.loads((ROOT / "tools/v3.json").read_text())
FRAME = tuple(routes.FRAME.split())
HANDLER = ("pc", "sr", "selector", "seed", "mode", "pause")
NATIVE = {"startup", "geometry", "cpuView", "beam", "ownership", "workRam", "z80Ram",
          "videoRam", "palette", "verticalScroll", "videoRegisters", "logicalSave", "pixels",
          "main", "sound", "seedWords", "cartridge", "chip", "vertical", "sourceWindow", "entryContext"}
PRIMARY = {"spriteCache", "completed", "soundTime", "grant", "dmaSetup"}
MARKERS = {0x8a92, 0xd700, 0xd610, 0xd712, 0xd71e, 0xd75c, 0xd280, 0xd288, 0xd28c,
           0xd6d4, 0xd6fe, 0xf428}


def verified(path, expected):
    require(digest(path) == expected, f"Digest mismatch for {path}")
    return expected


def read_json(path, expected):
    raw = path.read_bytes()
    require(sha(raw) == expected, f"Digest mismatch for {path}")
    return json.loads(raw)


def inputs(args, name):
    if name in SHORT:
        root = args.short
        index = read_json(root / "results.json", SHORT_INDEX)
        item, = (i for i in index["cases"] if i["case"] == name)
        spec = read_json(root / "plan.json", index["plan"])["cases"][name]
        raw = (root / "inputs" / (name + ".rec")).read_bytes()
        start = (root / "inputs" / (name + ".sav")).read_bytes()
        require(sha(raw) == item["input"] and sha(start) == item["save"], "Changed short input")
        pins = {}
        for tag, tool in (("b", "blastem"), ("h", "hawk")):
            proof = item["passes"][tool]
            doc = read_json(root / "checks" / f"{name}-{tool}.json", proof["data"])
            first, repeat, reduced = doc["result"]["artifacts"]
            pins[tag] = dict(first, reduced=reduced["events"])
            require(all(first.get(k) == repeat.get(k) for k in ("events", "save", "snapshots")),
                    "Short full passes were not identical")
            require(doc["name"] == name and doc["tool"] == tool and doc["plan"] == index["plan"]
                    and pins[tag]["save"] == proof["final"], "Invalid short evidence chain")
        prefix = name
    else:
        root, prefix, spec = args.m1, CASES[name], None
        pins = routes.PINS[name]
        raw = (ROOT / "recordings" / (name + ".rec")).read_bytes()
        start = BLANK
        if name == "cold2":
            start = (root / "captures/cold1-b/logical.raw").read_bytes()
        elif name in ("load", "primary", "mirror"):
            start = (root / "captures/save-revised-b/logical.raw").read_bytes()
            if name != "load":
                start = checks.corrupt(start, name == "mirror")
        require(sha(raw) == pins["input"] and sha(start) == pins["initial"], "Changed v3 input")
    total, changes = parse(raw, start)
    pads = b"".join(expand(total, changes))
    if spec:
        require(total == spec["frames"] <= 5000 and sha(pads) == spec["pad"], "Short case changed")
    require(not pads[0], "Expected a released pad at power-on")
    return root / "captures" / prefix, raw, start, pads, pins, spec


def provenance(folder, tag, raw, start, pads, pins, scanner, suffixes):
    # The v3 catalog pins two identical full passes and one distinct
    # reduced stream. Never trust the digests in the capture directory.
    hashes = {}
    for suffix in suffixes:
        source = Path(str(folder) + suffix)
        require(evidence.identity(source)["reference"] == V3[tag]["reference"], "Reference swapped")
        evidence.check_family(source, V3, start, len(pads), raw, suffix == "3")
        evidence.start(evidence.records(source / "events.raw"), tag == "h", start)
        require((source / ("pad.raw" if tag == "b" else "host/pad.raw")).read_bytes() == pads,
                "Reference input bytes changed")
        files = {"reduced": "events.raw"} if suffix == "3" else {
            "events": "events.raw", "save": "logical.raw"}
        if tag == "b" and suffix != "3":
            files["snapshots"] = "frames.raw"
        for key, file in files.items():
            if scanner and not suffix and key in ("snapshots", "events"):
                # The full native read below returns these exact digests.
                continue
            name = key + ("2" if suffix == "2" else "")
            hashes[name] = verified(source / file, pins[key])
    return hashes


def difference(left, right, timed=True):
    if left is None or right is None:
        return ["missing"]
    return [k for k in sorted(left.keys() | right.keys())
            if (timed or k != "tick") and left.get(k) != right.get(k)]


def prefix(left, right, timed=True):
    last = None
    for i, (x, y) in enumerate(zip_longest(left, right)):
        fields = difference(x, y, timed)
        if fields:
            return dict(equal=i, last=last, first=dict(local=x, reference=y), fields=fields)
        last = dict(local=x, reference=y)
    return dict(equal=len(left), last=last, first=None, fields=[])


def native_prefix(tokens):
    it = iter(tokens)
    name, timed, n, m, count = next(it), *(int(next(it)) for _ in range(4))

    def point():
        frame = next(it)
        if frame == "-":
            return None
        t, k, p, a, b, c, d = (int(next(it)) for _ in range(7))
        row = dict(frame=int(frame), tick=t, kind=chr(k))
        if k == ord("~"):
            row.update(equalBytes=p)
        elif k == ord("=") and p == 0xffffffff:
            row.update(width=a >> 16, height=a & 65535)
        elif k == ord("="):
            row.update(index=p, value=a + (b << 32))
        elif k in (ord("S"), ord("F")):
            row.update(width=a, height=b, buttons=c)
        elif k == ord("D"):
            row.update(source=a, destination=b, words=c & 65535, command=c >> 16)
        elif k == ord("G"):
            row.update(request=a, reset=b, granted=c)
        elif k == ord("K"):
            row.update(stack=a, status=b, mode=c, pause=d)
        elif k == ord("V"):
            row.update(beam=d)
        else:
            row.update(address=a, width=b, value=c)
            if k in (ord("R"), ord("W")):
                row.update(pc=p)
                if name in ("completed", "sourceWindow"):
                    row.update(beam=d)
        return row

    before, previous, x, y = (point() for _ in range(4))
    require(not list(it) and count <= min(n, m) and timed in (0, 1), "Invalid prefix summary")
    require((before is not None) == (previous is not None) == bool(count), "Missing last observation")
    require(not count or not difference(before, previous, timed), "Spurious last match")
    first = None if x is y is None else dict(local=x, reference=y)
    fields = difference(x, y, timed) if first else []
    require((not first and n == m == count) or (first and fields), "Inconsistent scanner prefix")
    return name, dict(timed=bool(timed), totals=[n, m], equal=count,
                      last=dict(local=before, reference=previous) if count else None,
                      first=first, fields=fields)


def primary(lines, tag, pins):
    fields = ("events", "snapshots") if tag == "b" else ("events",)
    require(len(lines) >= 2, "Incomplete scanner output")
    digest = lines.pop(-2).split()
    require(len(digest) == len(fields)+1 and digest[0] == "SHA256", "Missing primary digest")
    result = dict(zip(fields, digest[1:], strict=True))
    for name, value in result.items():
        require(value == pins[name], f"{tag}: primary {name} digest mismatch")
    return result


def scan(scanner, tag, folder, sidecar, local_frames, external_frames, tracks, legacy, pins, hashes):
    if not scanner:
        require(not sidecar, "A full comparison needs --scanner")
        yield from evidence.records(folder / "events.raw")
        return
    command = [scanner, tag, folder]
    if sidecar:
        command.append(sidecar)
    if legacy:
        command.append("--preliminary-v1")
    result = subprocess.run(command,
                            stdout=subprocess.PIPE, check=True)
    lines = result.stdout.decode("ascii").splitlines()
    # Authenticate before interpreting any projected observations.
    hashes.update(primary(lines, tag, pins))
    blocks = Counter()
    complete = False
    for line in lines:
        label, *row = line.split()
        require(not complete, "Record following scanner end")
        if label == "E":
            yield tuple(map(int, row))
        elif label in ("L", "B"):
            frames = local_frames if label == "L" else external_frames
            frame = dict(zip(FRAME, map(int, row), strict=True))
            require(frame["frame"] == blocks[label] < len(frames) and frames[blocks[label]] == frame,
                    f"{label} table differs from sampled memory at frame {blocks[label]}")
            blocks[label] += 1
        elif label == "P":
            name, data = native_prefix(row)
            require(name not in tracks, "Duplicate stream projection")
            tracks[name] = data
        else:
            require(label == "END" and row == [tag, str(len(local_frames))], "Scanner did not finish")
            complete = True
    require(complete and blocks["B"] == len(local_frames) * (tag == "b")
            and blocks["L"] == len(local_frames) * bool(sidecar), "Missing snapshot observations")
    wanted = NATIVE | (PRIMARY if tag == "b" else set())
    if legacy:
        wanted.remove("entryContext")
    require(set(tracks) == (wanted if sidecar else set()), "Missing scanner projection")


def event(kind, frame, tick, **values):
    return dict(kind=kind, frame=frame, tick=tick, **values)


def ordered(events):
    # A stable sort keeps the observed order of simultaneous records.
    return sorted(events, key=lambda row: row["tick"])


def read_local_table(folder, pads):
    table = folder / "route.txt"
    frames, polls, entries, returns, queue, markers, end, events = routes.read_table(
        table, pads, collect_events=True)
    require(all(0 <= h["assertion"] <= h["taken"] <= h["ack"] <= h["tick"] <= t
                for h, t in zip(entries, returns, strict=True)), "Local interrupt order")
    parsed = (frames, polls, entries, returns, queue, markers, end)
    return (frames, entries, polls, markers, end, ordered(events)), parsed


def local_table(folder, pads):
    return read_local_table(folder, pads)[0]

def external_table(rows, frames, pads, hawk):
    keys, entries, polls, events = {}, [], {}, []
    markers = dict(control=[], marker_counts=Counter(), save_and_battle=[])
    changes, interrupts, writes, returns = [], [], 0, 0
    clock = evidence.SourceClock()
    entry = ack = None
    for t, code, pc, a, b, c, d in rows:
        tag = chr(code)
        i, tick = len(frames), 2 * t
        if tag in "LMNXY":
            require(pc == i and tag not in keys and t == evidence.boundary(i, hawk), "Frame key order")
            keys[tag] = (a, b, c, d)
        elif tag == "F":
            require(i == pc < len(pads) and c == pads[i] and t == evidence.boundary(i, hawk)
                    and list(keys) == list("LMNXY"), f"Video boundary {i}")
            frames.append(dict(zip(FRAME, (i, tick, c, *keys["L"], *keys["M"][:3], *keys["N"],
                                          keys["X"][3], *keys["Y"][:2]), strict=True)))
            keys.clear()
            events.append(event("F", **frames[-1]))
        elif tag == "B":
            require(i and t == evidence.boundary(i-1, hawk) and (c, d) == (224, 165), "Pad change beam")
            changes.append((i, a, b))
        elif tag == "J":
            clock.adjust((t, code, pc, a, b, c, d))
        elif tag == "V":
            interrupts.append((tick, "V"))
        elif tag == "A" and a == 6:
            require(ack is None, "Nested acceptance")
            interrupts.append((tick, "A"))
            ack = tick, b
        elif tag == "H":
            require(pc == 0x5a90 and ack and ack[1] == a and ack[0] <= tick and not entry,
                    f"Missing stacked PC at {i}")
            entry = dict(frame=i, tick=tick, pc=a, sr=b, selector=c, seed=d, ack=ack[0])
            ack = None
        elif tag == "K":
            require(entry and entry["tick"] == tick and pc == 0x5a90, "Entry without context")
            entries.append(dict(entry, mode=c, pause=d))
            events.append(event("H", i, tick, **{k: entries[-1][k] for k in HANDLER}))
            entry = None
        elif tag == "T":
            require(returns < len(entries) and tick >= entries[returns]["tick"], "Orphan return")
            returns += 1
            events.append(event(tag, i, tick, pc=a))
        elif tag == "R" and a in (0xa10003, 0xa10005):
            port = (a - 0xa10003) // 2
            high = pc == 0x5ca8
            require(b == 1 and pc in (0x5ca8, 0x5c98) and c == routes.port_value(pads[i], port, high)
                    and evidence.boundary(i-1, hawk) <= t < evidence.boundary(i, hawk),
                    f"Port phase at {i}")
            polls.setdefault(i, []).append((port, high))
            events.append(event(tag, i, tick, pc=pc, port=port, value=c))
        elif tag == "W":
            if 0x200000 <= a < 0x204000:
                require(b == 1 and a & 1, "Wrong cartridge lane")
                writes += 1
            # The cold GPGX clear at $286 stores four bytes at $FFF628.
            # Project the word covering the selector, preserving its source
            # time. There is no independent time for its second bus half.
            value = measure.overlap(a, b, c, 0xfff62a)
            if value is not None and pc != 0x5b10:
                require(b in (1, 2) or (hawk and b == 4), "Unknown selector store width")
                events.append(event(tag, i, tick, pc=pc, width=min(2, b), value=value))
        elif tag == "I" and pc in MARKERS:
            markers["marker_counts"][f"{pc:x}"] += 1
            markers["save_and_battle"].append((i, tick, pc, a))
            events.append(event(tag, i, tick, pc=pc, d0=a))
        elif tag == "I" and pc == 0x38fc and b & 65535 == 0xe400:
            markers["control"].append(i)
            events.append(event("C", i, tick))
    require(len(frames) == len(pads) and len(entries) == returns > 0 and not keys and not entry and not ack,
            "Truncated frame or entry history")
    assertions, _, _ = measure.match_interrupts(interrupts)
    for h, when in zip(entries, assertions, strict=True):
        h["assertion"] = when
    require(changes == [(i, pads[i-1], pads[i]) for i in range(1, len(pads)) if pads[i-1] != pads[i]],
            "Missing physical changes")
    require(polls and all(p == [(0, False), (0, True), (1, False), (1, True)] for p in polls.values()),
            "Missing poll phase or port")
    return frames, entries, polls, markers, (writes,), ordered(events)


def short_endpoint(name, spec, start, after, table):
    frames, entries, polls, markers, end, _ = table
    step, direction, map_id = (spec[k] for k in ("step", "direction", "map"))
    x, y = spec["before"]
    dx, dy = {2: (0, 1), 4: (-1, 0)}[direction]
    require([x+16*dx, y+16*dy] == spec["final"] and len(frames) == spec["frames"], "Wrong step")
    visits = markers["save_and_battle"]
    require(len(after) == 8192 and after[:4096] == after[4096:]
            and all(checks.valid_slot(after[j:j+1024]) for j in range(0, 8192, 1024)), "Damaged slot")
    if name == "pause":
        paused = [h for h in entries if h["pause"]]
        require(start == BLANK and end[0] == 8192 and after != start
                and not any(after[j+0x39c] for j in range(0, 8192, 1024)), "Pause initialization")
        require([h["frame"] for h in paused] == list(range(3941, 4061))
                and all((h["selector"], h["mode"], h["pause"]) == (32, 12, 1) for h in paused)
                and not set(markers["control"]).intersection(range(3941, 4061))
                and all(i in polls and frames[i]["pad"] == 257 * frames[i]["buttons"]
                        for i in (3940, 3990, 4060))
                and any(4060 < h["frame"] <= step and not h["pause"] and h["selector"] == 16
                        for h in entries), "Pause, blocked pulse or resume missing")
        wait = 3939
    else:
        require(start == after and not end[0] and start[0x39c] and step > 1673
                and [(i, pc) for i, _, pc, _ in visits if pc in (0xd71e, 0xd75c)] ==
                [(1673, 0xd71e), (1673, 0xd75c)], "Cold reload failed")
        wait = step - 20
    require(step in markers["control"] and step in polls and not frames[step-1]["buttons"]
            and frames[step]["buttons"] == direction and frames[step]["pad"] == direction*257,
            "No controlled step")
    for i in range(wait, len(frames)):
        r = frames[i]
        d = max(0, min(16, i - step + 1))
        require(checks.live(r, map_id) and (r["x"], r["y"]) == (x + dx*d, y + dy*d)
                and r["remaining"] == ((16-d) if d else 0) and (d < 16 or not r["buttons"]),
                f"Movement at {i}")
    return dict(step=step, settled=step + 15)


def endpoint(name, spec, start, after, table, local):
    frames, entries, polls, markers, end, _ = table
    if spec:
        return short_endpoint(name, spec, start, after, table)
    if name in checks.ROUTES:
        return checks.endpoint(name, markers, frames)
    if name in routes.POLLS:
        resume = min(i for i in polls if i > 445)
        require((resume == 466 or local and resume == 467)
                and all(i in polls for i in (445, 467, 468, 719, 720, 723, 724)),
                "Missing expected poll gap")
        require(all(bool(frames[i]["pad"] & 0x1000) == bool(frames[i]["buttons"] & 32)
                    for i in (445, resume, 467, 468, 719, 720, 723, 724)), "B readback")
        if name == "poll-pulse":
            require(not any(f["pad"] & 0x1010 for f in frames[445:468]), "Missed pulse was read")
        return dict(resume=resume)
    if name == "save":
        f = frames[-1]
        require((f["mode"], f["window"], f["window_2"]) == (16, 36, 4)
                and not any(i > 4000 and pc == 0xd610 for i, _, pc, _ in markers["save_and_battle"])
                and not any(after[j+0x39c] for j in range(0, 8192, 1024)), "Expected save miss changed")
        return "expected miss"
    return checks.verify_save("save" if name == "save-revised" else name, start, after, markers, frames)

def diagnostics(left, right, fields):
    # Ordinal diagnostics after any disagreement are never a resumed match.
    result = {}
    for key in fields:
        def value(row):
            return None if row is None else event("field", row["frame"], row["tick"], value=row[key])
        for i, (x, y) in enumerate(zip_longest(left, right)):
            if x is None or y is None or x[key] != y[key]:
                result[key] = dict(ordinal=i, first=dict(local=value(x), reference=value(y)))
                break
    return result


def compare(local, external, tracks):
    left, right = local[-1], external[-1]
    timed = prefix(left, right)
    left_by = {tag: [] for tag in "FHTRCIW"}
    for row in left:
        if (bucket := left_by.get(row["kind"])) is not None:
            bucket.append(row)
    right_by = {tag: [] for tag in "FHTRCIW"}
    for row in right:
        if (bucket := right_by.get(row["kind"])) is not None:
            bucket.append(row)
    streams = {}
    for tag in "FHTRCIW":
        x, y = left_by[tag], right_by[tag]
        streams[tag] = dict(totals=[len(x), len(y)], timed=prefix(x, y), values=prefix(x, y, False))
    per_field = dict(frames=diagnostics(local[0], external[0], FRAME[2:]),
                     entries=diagnostics(local[1], external[1], ("frame", *HANDLER)))
    polls = [sorted(table[2].keys() - other[2].keys()) for table, other in
             ((local, external), (external, local))]
    # Counters after a discrepancy describe each machine separately. Sampling
    # the CPU mid-instruction is context, not a claim of equal CPU boundaries.
    unpaired = bool(timed["first"] or any(s["first"] for s in tracks.values()))
    return dict(diverged=unpaired, table=timed, projections=streams,
                native=tracks, byOrdinal=per_field, pollsOnly=polls)


def repeats(args, name):
    # Only the immutable input bytes and the two auxiliary qualifications
    # belong to this job. Re-read and hash every stream on every invocation.
    source = inputs(args, name)
    prefix, raw, start, pads, pins, _ = source
    checked = {tag: provenance(Path(str(prefix) + "-" + tag), tag, raw, start, pads,
                               pins[tag], args.scanner, ("2", "3")) for tag in ("b", "h")}
    return source, checked


def run_case(args, name, prepared):
    (prefix_path, raw, start, pads, pins, spec), auxiliary = prepared
    folder = args.local / name
    if args.local_short and name in SHORT:
        folder = args.local_short / name / "1"
    sidecar = None if args.tables_only else folder / "equivalent.bin"
    local, parsed = read_local_table(folder, pads)
    final = routes.logical(folder)
    case = dict(frames=len(pads), input=sha(raw), initial=sha(start), pad=sha(pads),
                local=dict(table=digest(folder / "route.txt"), save=sha(final)),
                endpoints={}, references={}, diverged=False)
    if sidecar:
        case["local"]["observations"] = digest(sidecar)
    def check_endpoint(tool, table, after):
        # Keep collecting evidence even if a valid recording misses its goal.
        try:
            if tool == "local":
                if name in SHORT:
                    require(local[4] == ((8192, 1) if name == "pause" else (0, 0)),
                            "Unexpected local publications")
                else:
                    routes.check(name, args.local, parsed=parsed)
            result = endpoint(name, spec, start, after, table, tool == "local")
            case["endpoints"][tool] = dict(passed=True, result=result)
        except (ValueError, StopIteration, IndexError) as e:
            case["endpoints"][tool] = dict(passed=False, error=str(e) or "Expected marker missing")
            case["diverged"] = True
    check_endpoint("local", local, final)
    for tag in ("b", "h"):
        source_dir = Path(str(prefix_path) + "-" + tag)
        tool = V3[tag]["reference"]
        hashes = provenance(source_dir, tag, raw, start, pads, pins[tag], args.scanner, ("",))
        if auxiliary is not None:
            hashes.update(auxiliary[tag])
        frames, tracks = [], {}
        rows = scan(args.scanner, tag, source_dir, sidecar, local[0], frames, tracks,
                    args.preliminary_v1, pins[tag], hashes)
        external = external_table(rows, frames, pads, tag == "h")
        after = (source_dir / "logical.raw").read_bytes()
        require(sha(after) == hashes["save"], "Primary save changed during comparison")
        check_endpoint(tool, external, after)
        result = compare(local, external, tracks)
        result["artifacts"] = hashes
        result["saveEqual"] = final == after
        result["writeCounts"] = [local[4][0], external[4][0]]
        result["diverged"] |= not result["saveEqual"] or local[4][0] != external[4][0]
        case["references"][tool] = result
        case["diverged"] |= result["diverged"]
        print(name, tool, "table prefix", result["table"]["equal"], "first fields",
              result["table"]["fields"], "endpoint", case["endpoints"][tool]["passed"], flush=True)
    return case


def compare_cases(args, names):
    def checked(name, separate=False):
        try:
            if not separate:
                return run_case(args, name, repeats(args, name))
            source = inputs(args, name)
            return source, run_case(args, name, (source, None))
        except Exception as e:
            raise ValueError(f"{name}: {e}") from e

    if not args.capture:
        return {name: checked(name) for name in names}

    # A completed capture owns its own files. Scan while other consoles
    # are still running and stream the largest repeat passes immediately
    # without letting scanner workers block on unrelated repeat futures.
    import route_matrix
    require(routes.private_output(args.local) and not args.local.exists(),
            "Use a new private capture directory outside Git")
    args.exe, args.rom = args.capture
    jobs = {}
    with ThreadPoolExecutor(2) as readers, ThreadPoolExecutor(2) as pool:
        early = ("opening", "battle", "town", "save-revised", "save", "transition",
                 "pause", "new-game", "mid", "late", "load", "cold1")
        order = sorted(names, key=lambda n: early.index(n) if n in early else len(early))
        prior = {name: readers.submit(repeats, args, name) for name in order}

        def ready(name):
            require(name in names and name not in jobs, f"Unexpected capture {name}")
            for key, task in prior.items():
                if task.done() and (error := task.exception()):
                    raise ValueError(f"{key}: {error}") from error
            for task in jobs.values():
                if task.done():
                    task.result()
            jobs[name] = pool.submit(checked, name, True)

        try:
            route_matrix.capture(args, args.local, ready)
            require(jobs.keys() == set(names), "Incomplete capture inventory")
            results = {}
            for name in names:
                source, case = jobs[name].result()
                try:
                    repeat_source, auxiliary = prior[name].result()
                    require(source == repeat_source, "Different primary and repeat inputs")
                except Exception as e:
                    raise ValueError(f"{name}: {e}") from e
                for tag in ("b", "h"):
                    case["references"][V3[tag]["reference"]]["artifacts"].update(auxiliary[tag])
                results[name] = case
        except BaseException:
            for task in (*jobs.values(), *prior.values()):
                task.cancel()
            raise
        return results


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for option in ("m1", "short", "local", "report"):
        p.add_argument("--" + option, type=Path, required=True)
    p.add_argument("--local-short", type=Path, help="Historical short root containing NAME/1/route.txt")
    p.add_argument("--case", choices=(*CASES, *SHORT))
    p.add_argument("--scanner", type=Path)
    p.add_argument("--capture", nargs=2, type=Path, metavar=("EXE", "ROM"),
                   help="Generate all fresh local v2 streams during the full comparison")
    mode = p.add_mutually_exclusive_group()
    mode.add_argument("--preliminary-v1", action="store_true",
                      help="Inspect obsolete local dumps without entry context. Cannot pass.")
    mode.add_argument("--tables-only", action="store_true",
                      help="Incomplete legacy diagnostics only. Cannot establish agreement.")
    args = p.parse_args()
    if args.capture and (args.local_short or args.case or args.tables_only or args.preliminary_v1):
        p.error("Capture requires a full comparison in one new directory")
    if not args.tables_only and not args.scanner:
        p.error("Full comparison requires --scanner")
    require(routes.private_output(args.report) and not args.report.exists(),
            "Use a new private report outside the repository")
    require(len(CASES) == 18 and set(CASES) == set(routes.NAMES) == set(routes.PINS)-{"mapping"},
            "Changed recording inventory")
    for file, wanted in V3["files"].items():
        verified(ROOT / file, wanted)
    names = [args.case] if args.case else [*CASES, *SHORT]
    cases = compare_cases(args, names)
    scope = "tables only" if args.tables_only else "preliminary v1" if args.preliminary_v1 else "full v2"
    report = dict(version=1, scope=scope,
                  units="Zero-based source windows and integer half master ticks. No phase shifts.",
                  sampling="Post-reset dispatch, first inactive line before pad change, handler dispatch. "
                           "BlastEm timestamps completed accesses. Local timestamps observe the data "
                           "strobe. GPGX accesses are instruction-level, split into logical high and "
                           "low words when long. No inferred bus completion times. The primary beam "
                           "packs line, R1 and horizontal slot. No shared GPGX horizontal beam.",
                  representation="Little-endian containers and host-order work RAM words. Byte offsets "
                                 "in primary arrays, RGB byte offsets in RGBA rows, vector indices "
                                 "for CPUs. Boot and GPGX compare native fingerprints. GPGX video RAM "
                                 "uses host words, packed 9-bit CRAM, and ARGB pixels.",
                  interpretation="Only prefixes from power-on. All per-field and per-device projections "
                                 "after a difference are diagnostics. Counts are stream lengths. "
                                 "Source windows compare S, F, V, plus BlastEm main, sound and grant. "
                                 "Endpoints are independent. "
                                 "CPU views can split instructions and do not prove CPU synchrony.",
                  cases=cases, diverged=any(case["diverged"] for case in cases.values()))
    with args.report.open("x", encoding="utf-8", newline="\n") as f:
        json.dump(report, f, indent=2, sort_keys=True)
        f.write("\n")
    print(len(cases), "cases,", sum(c["frames"] for c in cases.values()), "frames;",
          "report SHA-256", digest(args.report))
    return int(report["diverged"] or args.tables_only or args.preliminary_v1)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as error:
        print("Invalid external comparison:", error, file=sys.stderr)
        sys.exit(2)
