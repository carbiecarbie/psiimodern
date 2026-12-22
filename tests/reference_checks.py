"""ROM-free controls for the v3 comparison and optional native stream reader."""
import argparse
from pathlib import Path
from types import SimpleNamespace
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import reference_compare as compare
import route_matrix
import verify_saves
from evidence import EVENT, mix


class ScheduleTests(unittest.TestCase):
    def test_keep_captures_private(self):
        self.assertFalse(compare.routes.private_output(compare.ROOT / "profile"))
        with tempfile.TemporaryDirectory() as directory:
            parent = Path(directory)
            profile = parent / "output" / "profile"
            self.assertTrue(compare.routes.private_output(profile))
            (parent / ".git").touch()
            self.assertFalse(compare.routes.private_output(profile))
            self.assertFalse(compare.routes.private_output(parent))
            (parent / ".git").unlink()
            (parent / ".git").mkdir()
            self.assertFalse(compare.routes.private_output(profile))

    def test_isolated_boots(self):
        routes = compare.routes
        extra = ("pause", "mid", "late")
        for workers in (1, 3, 4, 5):
            done, delivered = set(), []

            def boot(name):
                if name in routes.CONTINUE:
                    self.assertTrue({"cold1", "save-revised"} <= done)
                done.add(name)
                return name

            def ready(name):
                self.assertIn(name, done)
                if name in ("save", "save-revised"):
                    self.assertIn("cold1", done)
                delivered.append(name)

            results = routes.schedule(boot, workers, extra, ready)
            self.assertCountEqual(delivered, (*routes.NAMES, *extra))
            self.assertEqual(results, {n: n for n in delivered})
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            routes.schedule(boot, 1, ["load"])

    def test_failed_boot_never_delivered(self):
        for failed in ("cold1", "save-revised", "town", "mirror", "mid"):
            started, delivered = [], []

            def boot(name):
                started.append(name)
                if name == failed:
                    raise RuntimeError(failed)

            with self.assertRaisesRegex(RuntimeError, failed):
                compare.routes.schedule(boot, 3, ["mid"], delivered.append)
            self.assertNotIn(failed, delivered)
            if failed in ("cold1", "save-revised"):
                self.assertFalse(set(started).intersection(compare.routes.CONTINUE))

    def test_branched_schedule(self):
        # A stand-in for the family's process. It reports every route, then waits.
        names = [row[0] for row in route_matrix.FAMILY]

        def run(alone, script, finish=lambda name, text: None):
            finished, delivered, begin = set(), [], time.monotonic()

            def done(name, text):
                finish(name, text)
                finished.add(name)

            def deliver(name):
                # Both save endpoint checks also read cold1.
                self.assertTrue({name, "cold1"} <= finished if name.startswith("save") else name in finished)
                delivered.append(name)

            def together(report, watch):
                route_matrix.follow([sys.executable, "-I", "-S", "-c", script], "verified", report, watch)
            try:
                route_matrix.branched(alone, together, done, deliver)
            finally:
                self.assertLess(time.monotonic() - begin, 30, "Waited for a stopped program")
            return delivered

        def ready(name):
            started.append(name)
        reports = "".join(f"print('{name}: verified', flush=True)\n" for name in names)
        started = []
        delivered = run(ready, reports)
        self.assertCountEqual(delivered, (*compare.routes.NAMES, *route_matrix.SHARED))
        self.assertCountEqual(started, ("opening", *(row[0] for row in route_matrix.OTHERS)))
        with self.assertRaisesRegex(ValueError, "family failed"):
            run(ready, reports + "raise SystemExit(1)")

        slow = "print('battle: verified', flush=True)\nimport time\ntime.sleep(60)\nprint('town: verified')"
        reported = threading.Event()

        def fail(name):
            started.append(name)
            if name == "mid":
                self.assertTrue(reported.wait(20))
                raise RuntimeError("mid stopped")
        started = []
        seen = []

        def finish(name, _):
            seen.append(name)
            if name == "battle":
                reported.set()
        with self.assertRaisesRegex(RuntimeError, "mid stopped"):
            run(fail, slow, finish)
        self.assertEqual(sorted(started), ["mid", "opening"])
        self.assertNotIn("town", seen)

        def refuse(name, _):
            if name == "battle":
                raise RuntimeError("battle refused")
        with self.assertRaisesRegex(RuntimeError, "battle refused"):
            run(lambda name: None, slow, refuse)

        # Another boot finishes while the refused route's program still closes.
        refused, started, delivered = threading.Event(), [], []

        def closing(report, _):
            try:
                report("battle", "")
            finally:
                refused.set()
                time.sleep(1)

        def boot(name):
            started.append(name)
            if name == "mid":
                self.assertTrue(refused.wait(20))
        with self.assertRaisesRegex(RuntimeError, "battle refused"):
            route_matrix.branched(boot, closing, refuse, delivered.append)
        self.assertNotIn("mid", delivered)
        self.assertNotIn("late", started)

    def test_capture_inventory_and_scanner_failure(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        args = SimpleNamespace(capture=("binary", "cart"), local=Path(tmp.name)/"root")
        names = ("a", "b")

        def check(order, fail=None):
            def auxiliary(_, name):
                if fail == name+"-repeat":
                    raise RuntimeError("repeat failed")
                source = "other" if fail == name+"-source" else name
                return source, {tag: {"pass2": name+tag} for tag in "bh"}

            def scan(_, name, ready):
                self.assertEqual((name, None), ready)
                if name == fail:
                    raise RuntimeError("scanner failed")
                return {"references": {compare.V3[t]["reference"]: {"artifacts": {"pass1": name}}
                                       for t in "bh"}}

            def deliver(_, root, ready):
                for name in order:
                    ready(name)
            with patch("route_matrix.capture", deliver), patch.object(compare, "run_case", scan), \
                    patch.object(compare, "inputs", lambda _, key: key), \
                    patch.object(compare, "repeats", auxiliary):
                return compare.compare_cases(args, names)

        cases = check(["b", "a"])
        self.assertEqual(list(cases), list(names))
        for name in names:
            for tag in "bh":
                self.assertEqual(cases[name]["references"][compare.V3[tag]["reference"]]["artifacts"],
                                 {"pass1": name, "pass2": name+tag})
        for bad in (["b"], ["a", "a", "b"], ["b", "a", "c"]):
            with self.assertRaises(ValueError):
                check(bad)
        with self.assertRaisesRegex(ValueError, "b: scanner failed"):
            check(["b", "a"], "b")
        with self.assertRaisesRegex(ValueError, "a: repeat failed"):
            check(["b", "a"], "a-repeat")
        with self.assertRaisesRegex(ValueError, "a: Different primary and repeat inputs"):
            check(["b", "a"], "a-source")

    def test_abort_unstarted_jobs(self):
        started = []

        def boot(name):
            started.append(name)
            if name == "cold1":
                raise RuntimeError(name)

        with self.assertRaisesRegex(RuntimeError, "cold1"):
            compare.routes.schedule(boot, 1)
        self.assertEqual(started, ["opening", "cold1"])
        started.clear()
        with self.assertRaisesRegex(RuntimeError, "cold1"):
            compare.routes.schedule(lambda name: name, 1, ready=boot)
        self.assertEqual(started, ["opening", "cold1"])
        with tempfile.TemporaryDirectory() as directory, patch.object(compare, "repeats") as repeat:
            args = SimpleNamespace(capture=("binary", "cart"), local=Path(directory))
            with self.assertRaisesRegex(ValueError, "new private capture"):
                compare.compare_cases(args, ["a"])
            repeat.assert_not_called()

    def test_save_dependencies(self):
        def exercise(fail=None):
            runs = {}

            def boot(exe, rom, root, name, save=None, *, blank_buttons=None):
                runs[name] = (save, blank_buttons)
                if name == fail:
                    raise RuntimeError(name)
                return name.encode()

            with patch.object(verify_saves, "buttons", return_value=b"input") as read, \
                    patch.object(verify_saves, "run", boot), \
                    patch.object(verify_saves, "corrupt", lambda data, mirror: data+bytes([mirror])):
                verify_saves.controls("exe", "rom", "root")
            read.assert_called_once_with("save-revised", verify_saves.recording.BLANK)
            return runs

        cases = {"cold1": (None, None), "cold2": (b"cold1", None),
                 "save-revised": (None, b"input"), "cancel": (None, b"input"),
                 "load": (b"save-revised", None), "primary": (b"save-revised\x00", None),
                 "mirror": (b"save-revised\x01", None)}
        self.assertEqual(exercise(), cases)
        for name in cases:
            with self.assertRaisesRegex(RuntimeError, name):
                exercise(name)

    def test_reject_mismatched_save_start(self):
        with tempfile.TemporaryDirectory() as folder:
            for name in ("save-revised", "cancel"):
                with self.assertRaisesRegex(ValueError, "empty cartridge"):
                    verify_saves.run("exe", "rom", Path(folder), name, b"x", blank_buttons=b"x")


class PrefixTests(unittest.TestCase):
    def setUp(self):
        self.rows = [compare.event("R", i//2, 2*i, pc=7, port=0, value=10+i) for i in range(5)]
        self.rows[1]["tick"] = 0

    def test_clean_and_unpaired_tail(self):
        a = self.rows
        self.assertIsNone(compare.prefix(a, a)["first"])
        for changed, index in ((a[1:], 0), (a[:-1], 4), (a+[a[-1]], 5),
                               ([a[1], a[0], *a[2:]], 0), ([a[0], *a[2:]], 1)):
            delta = compare.prefix(a, changed)
            self.assertEqual(delta["equal"], index)
            self.assertEqual(delta["last"]["local"] if index else delta["last"], a[index-1] if index else None)

    def test_field_time_and_frame(self):
        for key in self.rows[2]:
            other = [r.copy() for r in self.rows]
            other[2][key] = "W" if key == "kind" else other[2][key]+1
            delta = compare.prefix(self.rows, other)
            self.assertEqual((delta["equal"], delta["fields"]), (2, [key]))
            self.assertEqual(delta["first"]["local"], self.rows[2])
            self.assertEqual(delta["first"]["reference"], other[2])
            self.assertEqual(compare.prefix(self.rows, other, False)["first"] is None, key == "tick")

    def test_pins(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "proof"
            path.write_bytes(b"{}")
            expected = compare.sha(b"{}")
            self.assertEqual(compare.read_json(path, expected), {})
            path.write_bytes(b"{ }")
            for check in (compare.read_json, compare.verified):
                with self.assertRaises(ValueError):
                    check(path, expected)

    def test_frame_is_not_seed(self):
        a = [dict(frame=4, tick=8, seed=3), dict(frame=5, tick=10, seed=4)]
        b = [dict(frame=3, tick=6, seed=3), dict(frame=5, tick=10, seed=5)]
        changes = compare.diagnostics(a, b, ("frame", "seed"))
        self.assertEqual(changes["frame"]["ordinal"], 0)
        self.assertEqual(changes["seed"]["ordinal"], 1)
        self.assertEqual(compare.ordered([a[0], b[0], a[0]]), [b[0], a[0], a[0]])

    def test_reference_table(self):
        stop = compare.evidence.boundary(0, False)
        events = [(1, "V"), (2, "A", 0, 6, 0x48), (3, "H", 0x5a90, 0x48, 0x2500, 17, 123),
                  (3, "K", 0x5a90, 0x800, 0x2600, 0, 1),
                  (4, "R", 0x5c98, 0xa10003, 1, 51), (5, "R", 0x5ca8, 0xa10003, 1, 127),
                  (6, "R", 0x5c98, 0xa10005, 1, 63), (7, "R", 0x5ca8, 0xa10005, 1, 127),
                  (8, "T", 0x5b1a, 0x48), *((stop, kind) for kind in "LMNXYF")]

        def read(rows):
            return compare.external_table((EVENT.unpack(record(*r)) for r in rows), [], b"\0", False)
        frames, entries, _, _, _, _ = read(events)
        self.assertEqual(frames[0]["tick"], stop*2)
        self.assertEqual(entries[0], dict(frame=0, tick=6, assertion=2, ack=4,
                                          pc=0x48, sr=0x2500, selector=17, seed=123, mode=0, pause=1))
        for j in range(len(events)):
            with self.subTest(removed=j), self.assertRaises(ValueError):
                read(events[:j]+events[j+1:])
        for j, bad in ((1, (2, "A", 0, 6, 0x4a)), (3, (4, "K", 0x5a90)),
                       (4, (4, "R", 0x5c98, 0xa10003, 1, 50)), (9, (stop+1, "L")),
                       (14, (stop, "F", 0, 0, 0, 1))):
            with self.subTest(changed=j), self.assertRaises(ValueError):
                read(events[:j]+[bad]+events[j+1:])

    def test_controlled_reload(self):
        start = bytearray(8192)
        for j in (0, 4096):
            start[j+0x39c] = start[j+0x39f] = 1
        step = 1700
        spec = dict(step=step, direction=2, map=4, before=[20, 10], final=[20, 26], frames=step+20)
        frames = []
        for i in range(step+20):
            d = max(0, min(16, i-step+1))
            frames.append(dict(mode=12, map=4, x=20, y=10+d, remaining=(16-d)%16,
                               buttons=2 if i == step else 0, pad=514 if i == step else 0,
                               demo=0, script=0, event=0, window_1=0, window_2=0))
        markers = dict(control=[step], save_and_battle=[(1673, 1, 0xd71e, 0), (1673, 2, 0xd75c, 0)])
        table = frames, [], {step: []}, markers, (0,), []
        self.assertEqual(compare.short_endpoint("mid", spec, start, start, table)["settled"], step+15)
        for i, key in ((step-1, "x"), (step, "pad"), (step+8, "remaining"),
                       (step+15, "buttons"), (step+16, "y")):
            frames[i][key] ^= 1
            with self.assertRaises(ValueError):
                compare.short_endpoint("mid", spec, start, start, table)
            frames[i][key] ^= 1


def record(t, k, pc=0, a=0, b=0, c=0, d=0):
    return EVENT.pack(t, ord(k), pc, a, b, c, d)


def image_hash(data):
    # The entire synthetic image has an even number of 64-bit words per
    # row. Calculate independently in the order specified by the observer.
    h = 0
    for i in range(0, len(data), 1024):
        h ^= 1024
        for x, in struct.iter_unpack("<Q", data[i:i+1024]):
            h = (h ^ x) * 0x9e3779b185ebca87 & ((1 << 64)-1)
            h = ((h << 29) | (h >> 35)) & ((1 << 64)-1)
    return h


def synthetic(folder, tag, count=2):
    """Three independently encoded source windows with no game assets."""
    hawk = tag == "h"
    picture = 147688+320
    memory = bytearray((picture+320*224*2+127)//128*128)
    memory[13], memory[65536], memory[73728+3] = 17, 33, 61
    memory[139264:139266] = bytes((0x42, 0xe))  # R=1, G=2, B=7
    memory[139392], memory[139472], memory[139496], memory[147688] = 8, 9, 10, 13
    memory[picture:picture+2] = bytes((0x42, 0xe))
    ram = bytearray(65536)
    ram[12] = 17
    video = bytearray(65536)
    video[2 if hawk else 3] = 61
    palette = bytes((0xd1, 1) if hawk else (0x42, 0xe)) + bytes(126)
    parts = [ram, b"\x21"+bytes(8191), video, palette, b"\x08"+bytes(79),
             b"\x09"+bytes(23), b"\x0a"+bytes(8191)]
    black = b"\0\0\0\xff"
    first = bytes((238, 68, 34, 255) if hawk else (49, 87, 255, 255))
    pixels = first + black*(256*192-1)
    vector = [0]*64
    vector[16] = 0x206
    vector[42:44] = [192, 133]
    cpu = struct.pack("<64I", *vector)
    hashes = [mix(cpu), *map(mix, parts), image_hash(pixels), 0, 0, 0]
    primary = cpu+bytes(76+48)+b"\x0d"+bytes(319)+b"".join(parts)+pixels
    frames, events, local = bytearray(), bytearray(), bytearray(b"PSIIF\x02\0\0")
    indices = {}
    for i in range(-1, count):
        t, k, width, height = (0, "S", 0, 0) if i < 0 else (100*(i+1), "F", 256, 192)
        if i == 0:
            bus = [record(4, "R", 7, 0xa10001, 1, 0xa0),
                   record(9, "W", 0x6bb8, 0xfff636, 2, 0x1234),
                   record(10, "W", 0x6bb8, 0xfff638, 2, 0x5678),
                   record(11, "z", 8, 0x4000, 1, 0x55), record(12, "V")]
            if not hawk:
                bus.append(record(13, "G", 0, 1))
            bus.append(record(14, "K", 0x5a90, 0xfe00, 0x2600, 12, 1))
            for pos, item in enumerate(bus):
                indices[("bus", pos)] = len(local)
                local += struct.pack("<Q", 2*EVENT.unpack(item)[0])+item[8:]
                if pos == 5 and not hawk:
                    local[-8:-4] = struct.pack("<I", 1)
                if hawk and pos in (1, 2):
                    if pos == 1:
                        events += record(9, "W", 0x6bb8, 0xfff636, 4, 0x12345678)
                else:
                    events += item
        idx = max(i, 0)
        events += record(t, k, idx, width, height, 0, 0x206)
        for p in range(0, 64, 4):
            events += record(t, "C", p, *vector[p:p+4])
        for p, h in enumerate(hashes):
            events += record(t, "#", p, h & 0xffffffff, h >> 32, idx)
        if i < 0:
            for j in range(0, 24, 4):
                events += record(t, "v", j)
        else:
            frames += primary
        indices[("frame", i)] = len(local)
        local += record(t*2, k, idx, width, height, 0, 0x206) + cpu[:192]
        if i < 0:
            for offset in range(0, len(memory), 128):
                data = memory[offset:offset+128]
                if any(data):
                    local += struct.pack("<H", offset//128)
                    indices[("page", offset//128)] = len(local)
                    local += data
        local += b"\xff\xff"
    (folder / "events.raw").write_bytes(events)
    if not hawk:
        (folder / "frames.raw").write_bytes(frames)
    return local, indices


class StreamTests(unittest.TestCase):
    def read(self, tag, raw):
        path = self.root / "local.bin"
        path.write_bytes(raw)
        result = subprocess.run([scanner, tag, self.root, path], capture_output=True, text=True)
        if result.returncode:
            raise ValueError(result.stderr)
        tracks = dict(compare.native_prefix(line.split()[1:]) for line in result.stdout.splitlines()
                      if line.startswith("P "))
        self.assertEqual(set(tracks), compare.NATIVE | (compare.PRIMARY if tag == "b" else set()))
        return tracks

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def test_primary_byte_identity(self):
        for tag in "bh":
            # The last snapshot spans a second native read buffer.
            synthetic(self.root, tag, 13)
            files = {"events": self.root / "events.raw"}
            if tag == "b":
                files["snapshots"] = self.root / "frames.raw"
                self.assertGreater(files["snapshots"].stat().st_size, 4 << 20)
            pins = {name: compare.sha(path.read_bytes()) for name, path in files.items()}

            def read():
                text = subprocess.check_output([scanner, tag, self.root], text=True)
                return text.splitlines()

            lines = read()
            self.assertEqual(compare.primary(lines.copy(), tag, pins), pins)
            for invalid in ([], lines[:-2]+lines[-1:], lines[:-2]+["SHA256"]+lines[-1:]):
                with self.assertRaises(ValueError):
                    compare.primary(invalid, tag, pins)
            if tag == "b":
                swapped = lines.copy()
                swapped[-2] = "SHA256 " + " ".join(reversed(swapped[-2].split()[1:]))
                with self.assertRaises(ValueError):
                    compare.primary(swapped, tag, pins)
            for name, path in files.items():
                raw = path.read_bytes()
                # Change only a payload byte. The shape remains readable.
                offsets = ([raw.index(record(4, "R", 7, 0xa10001, 1, 0xa0))+24]
                           if name == "events" else [(4 << 20)-1, 4 << 20, len(raw)-1])
                for i in offsets:
                    path.write_bytes(raw[:i] + bytes([raw[i]^1]) + raw[i+1:])
                    with self.assertRaisesRegex(ValueError, name+" digest mismatch"):
                        compare.primary(read(), tag, pins)
                path.write_bytes(raw)
            self.assertEqual(compare.primary(read(), tag, pins), pins)

    def test_exact_read_boundary(self):
        synthetic(self.root, "h")
        path = self.root / "events.raw"
        data = path.read_bytes()
        read = record(4, "R", 7, 0xa10001, 1, 0xa0)
        pos = data.index(read)

        def scan(raw, expected):
            path.write_bytes(raw)
            text = subprocess.check_output([scanner, "h", self.root], text=True)
            return compare.primary(text.splitlines(), "h", {"events": compare.sha(expected)})

        # EOF on the buffer boundary and one more valid record. The
        # extra record cannot be lost even when it projects no fields.
        for limit in (1 << 20, 4 << 20):
            padding, remainder = divmod(limit-len(data), len(read))
            self.assertEqual(remainder, 0)
            full = data[:pos] + read*padding + data[pos:]
            longer = full[:pos] + read + full[pos:]
            for stream in (full, longer):
                self.assertEqual(scan(stream, stream), {"events": compare.sha(stream)})
                path.write_bytes(stream[:-1])
                broken = subprocess.run([scanner, "h", self.root], capture_output=True)
                self.assertEqual(broken.returncode, 1)
            for stream, expected in ((full, longer), (longer, full)):
                with self.assertRaisesRegex(ValueError, "events digest mismatch"):
                    scan(stream, expected)

    def test_packed_projections(self):
        for tag in "bh":
            raw, idx = synthetic(self.root, tag)
            clean = self.read(tag, raw)
            self.assertEqual({k: v["fields"] for k, v in clean.items() if v["first"]}, {})
            self.assertEqual(clean["seedWords"]["equal"], 2)
            for address, field in ((13, "workRam"), (65536, "z80Ram"), (73731, "videoRam"),
                                   (139264, "palette"), (139392, "verticalScroll"), (139472, "videoRegisters"),
                                   (139496, "logicalSave"), (148008, "pixels"), (147688, "spriteCache")):
                if tag == "h" and field == "spriteCache":
                    continue
                with self.subTest(tag=tag, field=field):
                    corrupt = raw.copy()
                    corrupt[idx["page", address//128]+address%128] ^= 2
                    delta = self.read(tag, corrupt)[field]
                    self.assertEqual(delta["fields"], ["value"])
                    self.assertEqual(delta["first"]["reference"]["frame"], 0)

    def test_native_mutations(self):
        raw, idx = synthetic(self.root, "b")
        first, second, third = (idx["bus", j] for j in range(3))
        for field, offset, expected in (
            ("completed", second, "tick"), ("main", first+12, "pc"),
            ("main", first+16, "address"), ("main", first+24, "value"),
            ("completed", first+28, "beam"), ("sound", idx["bus", 3]+24, "value"),
            ("grant", idx["bus", 5]+16, "request"), ("vertical", idx["bus", 4], "tick"),
            ("entryContext", idx["bus", 6]+16, "stack"),
            ("entryContext", idx["bus", 6]+20, "status"),
            ("ownership", idx["frame", 0]+32+45*4, "value"),
            ("startup", idx["frame", -1]+32+46*4, "value"),
            ("cpuView", idx["frame", 0]+32+4, "value"),
            ("beam", idx["frame", 0]+32+43*4, "value")):
            with self.subTest(field=field, offset=offset):
                corrupt = raw.copy()
                corrupt[offset] ^= 1
                delta = self.read("b", corrupt)[field]
                self.assertEqual(delta["fields"], [expected])
        missing = self.read("b", raw[:third]+raw[third+32:])["main"]
        self.assertEqual((missing["equal"], missing["fields"]), (2, ["missing"]))
        self.assertEqual(missing["last"]["reference"]["tick"], 18)
        self.assertEqual(missing["first"]["reference"]["tick"], 20)
        changed = raw.copy()
        changed[second:third+32] = (struct.pack("<Q", 18)+raw[third+8:third+32]
                                    + struct.pack("<Q", 20)+raw[second+8:third])
        self.assertEqual(self.read("b", changed)["main"]["equal"], 1)
        # A grant with the same pins belongs to the next frame. Do not
        # accept it even when it is the only grant on the recording.
        g, f = idx["bus", 5], idx["frame", 1]
        crossed = raw[:g]+raw[g+32:f]+struct.pack("<Q", 202)+raw[g+8:g+32]+raw[f:]
        self.assertEqual(self.read("b", crossed)["grant"]["fields"], ["missing"])
        for bad in (raw[1:], raw[:-1], raw+b"x", raw[:first]+raw[second:third]+raw[first:]):
            with self.assertRaises(ValueError):
                self.read("b", bad)

    def test_truncated_primary(self):
        raw, _ = synthetic(self.root, "b")
        for name in ("frames.raw", "events.raw"):
            path = self.root / name
            data = path.read_bytes()
            for change in (data[1:], data[:-1], data+b"x"):
                path.write_bytes(change)
                with self.assertRaises(ValueError):
                    self.read("b", raw)
            path.write_bytes(data)

    def test_version_is_not_inferred(self):
        raw, idx = synthetic(self.root, "b")
        local = self.root / "local.bin"
        command = [scanner, "b", self.root, local]
        for legacy in (False, True):
            data = raw.copy()
            if legacy:
                data[5] = 1
                start = idx["bus", 6]
                del data[start:start+32]
            local.write_bytes(data)
            for old_mode in (False, True):
                result = subprocess.run(command + (["--preliminary-v1"] if old_mode else []),
                                        capture_output=True)
                self.assertEqual(result.returncode == 0, old_mode == legacy)
                if result.returncode == 0:
                    self.assertEqual(b"P entryContext " in result.stdout, not legacy)

    def test_overlap(self):
        # Big-endian input. Only the third byte is the selector. The
        # observer must retain this longword even when the writer begins
        # two bytes before the field.
        synthetic(self.root, "h")
        path = self.root / "events.raw"
        original = path.read_bytes()
        position = original.index(record(4, "R", 7, 0xa10001, 1, 0xa0))
        for address, width, pc, retained in ((0xfff628, 4, 0x286, True), (0xfff628, 2, 0x286, False),
                                            (0xfff62a, 1, 0x5b10, False), (0xfff62a, 2, 0x286, True)):
            path.write_bytes(original[:position]+record(3, "W", pc, address, width, 0x12345678)
                             +original[position:])
            result = subprocess.run([scanner, "h", self.root], capture_output=True, check=True)
            self.assertEqual(b"E 3 87 " in result.stdout, retained)
        self.assertEqual(compare.measure.overlap(0xfff628, 4, 0x12345678, 0xfff62a), 0x56)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--scanner", required=True, type=Path)
    scanner = parser.parse_args().scanner
    unittest.main(argv=[sys.argv[0]], verbosity=2)
