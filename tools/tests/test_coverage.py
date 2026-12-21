"""Cartridge-free controls for the control-flow walk and coverage gate."""
from pathlib import Path
import ast
import inspect
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import coverage as cov
import frame_walk as frame
import sound_selectors
import test_suite


class WalkTests(unittest.TestCase):
    def test_selector_code_stays_on_cartridge(self):
        # Detect a return to storing adjacent address/word expectations.
        # This structural control needs no program image.
        def embedded(source):
            addresses = set()

            def literal(node):
                return isinstance(node, ast.Constant) and type(node.value) is int

            def record(a, value):
                if not literal(value):
                    return
                if literal(a):
                    addresses.add(("", a.value))
                elif (isinstance(a, ast.BinOp) and isinstance(a.left, ast.Name) and literal(a.right)
                      and isinstance(a.op, (ast.Add, ast.Sub))):
                    sign = -1 if isinstance(a.op, ast.Sub) else 1
                    addresses.add((a.left.id, sign*a.right.value))

            for node in ast.walk(ast.parse(source)):
                if isinstance(node, (ast.Tuple, ast.List)) and len(node.elts) == 2:
                    record(*node.elts)
                if isinstance(node, ast.Dict):
                    for key, value in zip(node.keys, node.values):
                        record(key, value)
                if (isinstance(node, ast.Compare) and len(node.ops) == 1
                        and isinstance(node.ops[0], ast.Eq) and isinstance(node.left, ast.Call)
                        and isinstance(node.left.func, ast.Name) and node.left.func.id == "word"
                        and len(node.left.args) == 1):
                    record(node.left.args[0], node.comparators[0])
            return any((base, p+2) in addresses and (base, p+4) in addresses for base, p in addresses)

        self.assertTrue(embedded("checks = [(18, 7), (20, 5), (22, 1)]"))
        self.assertTrue(embedded("word(18) == 7 and word(20) == 5 and word(22) == 1"))
        self.assertTrue(embedded("RUN = {18: 7, 20: 5, 22: 1}"))
        self.assertTrue(embedded("for pc in (24,): word(pc-6) == 7 and word(pc-4) == 5 and word(pc-2) == 1"))
        self.assertFalse(embedded("checks = [(18, 7), (20, 5), (24, 1)]"))
        for node in ast.parse(inspect.getsource(frame)).body:
            self.assertFalse(embedded(ast.unparse(node)), node.lineno)

    def test_table_checks_keep_data_on_cartridge(self):
        # Pin the ranges and the form of the checks without copying their data.
        checks = ((cov.check_static, 0x2C88, 0x2C8E, "Changed battle data words"),
                  (frame.check_layout, 0x98710, 0x98718, "Changed literal pointer census"))
        for check, start, end, message in checks:
            with self.subTest(check=check.__name__):
                tree = ast.parse(inspect.getsource(check))
                expected = ast.parse(f"sha256(rom[{start}:{end}]).hexdigest()", mode="eval").body
                condition, = (node.args[0] for node in ast.walk(tree) if isinstance(node, ast.Call)
                              and isinstance(node.func, ast.Name) and node.func.id == "require"
                              and isinstance(node.args[1], ast.Constant) and node.args[1].value == message)
                self.assertIsInstance(condition, ast.BoolOp)
                self.assertIsInstance(condition.op, ast.And)
                comparison = condition.values[-1]
                self.assertIsInstance(comparison, ast.Compare)
                self.assertEqual(ast.dump(comparison.left), ast.dump(expected))
                self.assertEqual(len(comparison.ops), 1)
                self.assertIsInstance(comparison.ops[0], ast.Eq)
                self.assertRegex(ast.literal_eval(comparison.comparators[0]), r"^[0-9a-f]{64}\Z")
                for node in ast.walk(condition):
                    if isinstance(node, ast.Constant):
                        self.assertNotIsInstance(node.value, bytes)
                    if isinstance(node, ast.Call):
                        self.assertNotIn(ast.unparse(node.func).split(".")[-1],
                                         ("bytes", "fromhex", "unhexlify"))

    def test_vectors_calls_tables_and_return_points(self):
        # Synthetic program. A reset vector reaches an indexed call, its
        # two branch slots, the shared destination and the return address.
        rom = bytearray(0x300)
        for i in range(4, 0x100, 4):
            struct.pack_into(">I", rom, i, 0x200)
        struct.pack_into(">HHH", rom, 0x200, 0x4EBB, 4, 0x4E75)
        struct.pack_into(">HHHH", rom, 0x206, 0x6000, 6, 0x6000, 2)
        struct.pack_into(">HH", rom, 0x20E, 0x66F4, 0x4E75)
        steps = cov.walk(rom)
        self.assertEqual(set(steps), {0x200, 0x204, 0x206, 0x20A, 0x20E, 0x210})
        self.assertEqual(steps[0x200].targets, (0x206, 0x20A))
        self.assertEqual(steps[0x20E].targets, (0x204, 0x210))
        self.assertEqual(steps[0x206].targets, (0x20E,))
        struct.pack_into(">I", rom, 8, 0x201)
        with self.assertRaisesRegex(ValueError, "Unexpected destination"):
            cov.walk(rom)

    def test_sizes_and_displacements(self):
        for words, size in [([0x70AB], 2), ([0x41F9], 6), ([0x51CA, 0xFFFA], 4),
                            ([0x203C], 6), ([0x48E7], 4), ([0x23FC], 10), ([0x4E73], 2)]:
            self.assertEqual(cov.decode(struct.pack(f">{len(words)}H", *words), 0).size, size)
        relative = struct.pack(">HHH", 0, 0x4EBA, 0xFFFC)
        self.assertEqual(cov.decode(relative, 2).targets, (0,))
        absolute = struct.pack(">HHH", 0x4EB9, 0xAB12, 0x3456)
        self.assertEqual(cov.decode(absolute, 0).targets, (0x123456,))

    def test_registry_and_inputs(self):
        rows = list(cov.BOUNDS.items())
        cov.check_registry(reversed(rows))
        for bad in [[], rows[:-1], rows + rows[:1], rows[:-1] + [(0xF308, 0xF326)]]:
            with self.assertRaisesRegex(ValueError, "registered routine"):
                cov.check_registry(bad)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "visits"
            path.write_text("A 20\n", encoding="ascii")
            self.assertEqual(list(cov.pairs(path)), [(10, 32)])
            with self.assertRaisesRegex(ValueError, "Expected Rev A image"):
                cov.read_rom(path, "Rev A")
            for data in ["A", "A B C", "z 2", "0 1", "0 1000000", "0x2 6", "-2 8"]:
                path.write_text(data, encoding="ascii")
                with self.subTest(data=data), self.assertRaises(ValueError):
                    list(cov.pairs(path))


class SoundTests(unittest.TestCase):
    def test_stream_sources_and_pattern_stack(self):
        # Synthetic pattern calls a second fragment, posts a request,
        # returns to the caller and installs its stereo mode.
        data = bytearray(0xB9100)
        base = 0xB9000
        data[base:base+7] = bytes((0xF8, 14, 0, 0xE3, 2, 5, 0xF2))
        data[base+16:base+19] = bytes((0xE2, 0x89, 0xF9))
        modes, queued = set(), set()
        sound_selectors.track(data, base, 0, False, modes, queued)
        self.assertEqual((modes, queued), ({2}, {0x89}))
        with self.assertRaisesRegex(ValueError, "Unmatched pattern"):
            sound_selectors.track(data, base+16, 0, False, set(), set())
        data[base+1] = 0xFE
        data[base+2] = 0xFF
        with self.assertRaisesRegex(ValueError, "overlap"):
            sound_selectors.track(data, base, 0, False, set(), set())
        data[base] = 0xF7
        data[base+1] = 3
        with self.assertRaisesRegex(ValueError, "counter"):
            sound_selectors.track(data, base, 0, False, set(), set())

    def test_edge_identity(self):
        with tempfile.TemporaryDirectory() as folder:
            files = [Path(folder)/n for n in ("visits.txt", "probe", "driver")]
            for i, p in enumerate(files):
                p.write_bytes(bytes((i,)))
            cov.record_edges(*files)
            for i, p in enumerate(files):
                cov.check_edges(*files)
                p.write_bytes(b"changed")
                with self.assertRaisesRegex(ValueError, "Stale"):
                    cov.check_edges(*files)
                p.write_bytes(bytes((i,)))
            cov.check_edges(*files)

    def test_all_probes_and_prefix_required(self):
        mandatory = {"sound-"+m for m in cov.SOUND_PROBES} | {"sound-prefix", "forced-first"}
        required = test_suite.PORTABLE | test_suite.PRIVATE
        for name in mandatory:
            with self.subTest(name=name), self.assertRaisesRegex(RuntimeError, "Missing"):
                test_suite.validate(list(required-{name.replace("-", "_")}), "local")
        test_suite.validate(list(test_suite.PORTABLE), "ci")

    def test_owners_gaps_and_resume(self):
        for start, end in cov.GAPS.items():
            self.assertIsNotNone(cov.owner(start-2))
            self.assertIsNotNone(cov.owner(end))
            for p in range(start, end, 2):
                self.assertIsNone(cov.owner(p))
        self.assertEqual(cov.owner(0xBA1FA), cov.COMMAND)
        self.assertEqual(cov.owner(0xBA1FC), cov.READER)
        self.assertEqual(cov.owner(0xBA1FE), cov.COMMAND)

    def test_call_across_prior_subroutine(self):
        step = cov.Step
        steps = {0x12200: step(4, "call", (0x12220,)), 0x12220: step(4, "call", (0x12230,)),
                 0x12230: step(2, "return"), 0x12224: step(4, "jump", (cov.REQUEST,))}
        self.assertEqual(cov.external_entries(steps), {0x12224: (cov.REQUEST, 5, 0x12204)})
        steps[0x12300] = step(4, "call", (0x12220,))
        with self.assertRaisesRegex(ValueError, "Ambiguous"):
            cov.external_entries(steps)

    def test_site_start_owner_and_gateway(self):
        graph = {0x12200: cov.Step(4, "call", (cov.REQUEST,)), cov.REQUEST: cov.Step(2, "return")}
        originals = "resume 5a90 5b1a\nresume ddb0 ddce\n"
        entry = "entry 12200 5e0a 3 12204"
        site = "site 5e0a 5e0a 2 4 0 0 0"
        with tempfile.TemporaryDirectory() as folder:
            index = Path(folder)/"sites"
            index.write_text(originals+entry+"\n"+site)
            cov.check_sites(graph, index)
            for row in (entry, site):
                tokens = row.split()
                for i in range(1, len(tokens)):
                    damaged = tokens.copy()
                    damaged[i] = format(int(damaged[i], 16) ^ 2, "x")
                    index.write_text(originals+(entry+"\n"+site).replace(row, " ".join(damaged)))
                    with self.subTest(row=row, field=i), self.assertRaises(ValueError):
                        cov.check_sites(graph, index)
            for text in (originals+entry, originals+site, originals+entry+"\n"+site+"\n"+site,
                         entry+"\n"+site, originals.replace("ddce", "ddcc")+entry+"\n"+site):
                index.write_text(text)
                with self.assertRaises(ValueError):
                    cov.check_sites(graph, index)

    def test_isolated_missing_extra_and_unexpected_set(self):
        graph = {cov.REQUEST: cov.Step(2, "return")}
        good = {(cov.REQUEST, cov.PROBE_END)}
        for bad in (set(), good | {(0xBA002, 0xBA008)}, {(cov.REQUEST, 0)}):
            with self.assertRaisesRegex(ValueError, "isolated transitions"):
                cov.check_sound(graph, bad)
        with self.assertRaisesRegex(ValueError, "Changed sound inventory"):
            cov.check_sound(graph, good)


class FrameTests(unittest.TestCase):
    def test_owner_changes(self):
        s = cov.Step
        graph = {0: s(4, "call", (8,)), 4: s(2, "return"),
                 8: s(4, "conditional", (16, 12)), 12: s(2, "return"),
                 16: s(2, "jump", (18,)), 18: s(2, "return")}
        owners = {0: 1, 4: 1, 8: 2, 12: 2, 16: 3, 18: 3}
        frame.tail_bound(graph, owners.get, [0, 8])
        self.assertEqual(frame.inherited(graph)[16], {4})
        for pc, why in ((18, "Second owner"), (12, "Invalid owner")):
            with self.assertRaisesRegex(ValueError, why):
                frame.tail_bound(graph, (owners | {pc: 4}).get, [0, 8])
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            frame.tail_bound(graph, owners.get, [0])
        self.assertEqual(frame.helper_joins(graph, {0, 4, 16, 18}), {(8, 8, 4)})
        # A call below the helper supplies its own return. It cannot join.
        nested = graph | {8: s(4, "call", (16,))}
        self.assertFalse(frame.helper_joins(nested, {0, 4, 16, 18}))
        # A converted tail can supply a helper's return too.
        tail = graph | {8: s(4, "jump", (12,)), 12: s(4, "jump", (16,))}
        self.assertEqual(frame.helper_joins(tail, {0, 4, 8, 16, 18}), {(12, 12, 4)})

    def test_condition_and_return(self):
        s = cov.Step
        steps = {0x12000: s(4, "call", (0x12010,)), 0x12004: s(2, "return"),
                 0x12010: s(4, "conditional", (0x110EE, 0x12014)), 0x12014: s(2, "return"),
                 0x110EE: s(2, "return")}
        self.assertEqual(cov.external_entries(steps), {0x12010: (0x110EE, 9, 0x12014, 0x12004)})
        for targets in ((0x110EE, 0x12016), (0x12014, 0x110EE), (0x110EE, 0x110F2)):
            with self.assertRaises(ValueError):
                cov.external_entries(steps | {0x12010: s(4, "conditional", targets)})
        row = (7, 17, 3, 1, 2)
        observed = [7, 3, 1, 2, 1]
        cov.balance(0x110EE, row, *observed)
        for i, why in enumerate(("entries", "exits", "discarded", "reset", "Unbalanced")):
            changed = observed.copy()
            changed[i] += 1
            with self.assertRaisesRegex(ValueError, why):
                cov.balance(0x110EE, row, *changed)

    def test_helper_stack(self):
        # Synthetic nested call. The child must not pop its caller's
        # saved data, even if a later push restores the overall depth.
        step = cov.Step
        graph = {0: step(2, "call", (10,)), 2: step(2, "return"),
                 10: step(2, "next", (12,)), 12: step(2, "call", (20,)),
                 14: step(2, "next", (16,)), 16: step(2, "return"),
                 20: step(2, "next", (22,)), 22: step(2, "next", (24,)),
                 24: step(2, "jump", (2,))}

        def action(word):
            return frame.stack_action(bytes.fromhex(word), 0)

        push, pop = action("48e7 c080"), action("4cdf 0103")
        self.assertEqual(push, (True, (8, 1, 0)))
        self.assertEqual(pop, (False, (0, 1, 8)))
        good = {10: push, 14: pop, 20: action("2f09"), 22: action("225f")}
        owned = {0, 2}
        self.assertEqual(frame.helper_stack(graph, owned, good), (1, 2, 1, 1, 3))
        for pc in good:
            with self.assertRaises(ValueError):
                frame.helper_stack(graph, owned, {p: v for p, v in good.items() if p != pc})
        with self.assertRaisesRegex(ValueError, "Wrong register restore"):
            frame.helper_stack(graph, owned, good | {22: action("245f")})
        with self.assertRaisesRegex(ValueError, "Wrong register restore"):
            frame.helper_stack(graph, owned, good | {20: good[22], 22: good[20]})
        with self.assertRaisesRegex(ValueError, "Unexpected register list"):
            action("4cdf 8000")
        with self.assertRaisesRegex(ValueError, "Different saved registers"):
            frame.helper_stack(graph | {10: step(2, "conditional", (12, 10))}, owned, good)

    def test_inventory(self):
        self.assertEqual((len(frame.OWNERS), sum(frame.TOTALS.values())), (37, 17863))
        self.assertEqual((len(frame.DISPATCH), sum(frame.DISPATCH.values())), (116, 850))
        self.assertEqual(len(frame.BYTE_OWNER), sum(b-a for a, b in frame.BOUNDS.items()))
        for pc in (0x2B4, 0x67E, 0x59E6, 0x5D40, 0x60BE, 0x6CD8, 0x8B3A, 0xD75E, 0xC34, 0x39E4, 0x454A, 0x47C6,
                   0x58AC, 0x718A, 0x7278, 0x825A, 0x9060, 0x9342, 0x118C8, 0x8440, 0xB3A4,
                   0xC4E8, 0xC874, 0xCBBC, 0xCE06, 0xCFFE, 0xD0E8, 0xD872, 0xDA6C, 0xDEA6,
                   0xE464, 0xE6B0, 0xE8C4):
            self.assertIn(pc, cov.RESERVED)
            self.assertIsNone(cov.owner(pc))
        for test in frame.GROUPS:
            self.assertIn("frame_"+test, test_suite.PRIVATE)
        for test in ("wait", "copies", "interrupt", "display", "startup", "opening", "menu", "text", "window"):
            self.assertIn("frame_"+test+"_timing", test_suite.PRIVATE)

    def test_selector_source_and_target(self):
        def check(pc, targets, raw, slot, wrong):
            edge = pc, targets[slot]
            kind = "indexed call" if pc in (0xF5DC, 0x2A8, 0x326, 0x5AF4) else "indexed jump"
            graph = {pc: cov.Step(4, kind, targets)}
            transfers = {edge: 3} if kind == "indexed call" else {}
            good = {(pc, raw, targets[slot]): (3,)}
            frame.check_choices(graph, {edge}, transfers, good, good)
            with self.assertRaisesRegex(ValueError, "Selector counts"):
                frame.check_choices(graph, {edge}, transfers, good, {})
            if transfers:
                with self.assertRaisesRegex(ValueError, "Missing indexed call"):
                    frame.check_choices(graph, {edge}, {edge: 4}, good, good)
            for bad in ({}, {(pc, raw, targets[slot-1]): (3,)}, {(pc, wrong, targets[slot]): (3,)},
                        {(pc, raw, targets[slot]): (2,)}):
                with self.assertRaises(ValueError):
                    frame.check_choices(graph, {edge}, transfers, bad, good)
        for pc, (_, _, first, count, _) in frame.FIELD.items():
            slots = tuple(pc+4+4*i for i in range(count))
            check(pc, slots, first, 0, first-1)
            check(pc, slots, first+count-1, count-1, first+count)
        check(0xF5DC, tuple(range(0xF5EE, 0xF7C2, 4)), 116, 116, 117)
        check(0x2A8, tuple(range(0x2AE, 0x2E6, 8)), 24, 6, 28)
        check(0x326, tuple(range(0x682, 0x796, 4)), 69, 68, 0)
        check(0x6136, (0x616E, 0x6178, 0x6184, 0x618E), 32769, 1, 1)
        check(0x5AF4, tuple(range(0x5B1C, 0x5B40, 4)), 8, 1, 4)

    def test_town_stack(self):
        # Synthetic word push, address push, quick adjustment, LEA,
        # literal push, postincrement, link, unlink, move to A7 and
        # the implicit paired predecrement of extended subtraction.
        for op in (0x3F00, 0x4850, 0x588F, 0x4FEF, 0x2F3C, 0x301F,
                   0x4E50, 0x4E58, 0x2E40, 0x9F88, 0xDFFC, 0x48E7, 0x4CDF):
            with self.subTest(op=hex(op)):
                self.assertFalse(frame.town_stack_safe(op, "next"))
        self.assertFalse(frame.town_stack_safe(0x46FC, "next", last=0x0700))
        self.assertFalse(frame.town_stack_safe(0x2180, "next", last=0xF800))
        self.assertFalse(frame.town_stack_safe(0x4E60, "next", pc=0xB658))
        self.assertTrue(frame.town_stack_safe(0x588E, "next"))
        self.assertTrue(frame.town_stack_safe(0x3E00, "next"))
        self.assertTrue(frame.town_stack_safe(0x301E, "next"))
        self.assertFalse(frame.town_stack_safe(0x6104, "next"))
        self.assertTrue(frame.town_stack_safe(0x6104, "call"))

    def test_town_choices(self):
        inventory = {p: row[0] for p, row in frame.TOWN_TABLES.items()}
        with patch.dict(frame.DISPATCH, inventory):
            for pc, count in inventory.items():
                sites = tuple(range(4, 4+4*count, 4))
                graph = {pc: cov.Step(4, "indexed jump", sites)}
                first = (0 if pc in (0xAF24, 0xB0F6, 0xD86E, 0xD8A2) else
                         1 if pc in (0xBA62, 0xBBF8, 0xBD8E, 0xC144, 0xE998) else 2)
                for i, slot in enumerate(sites):
                    def verify(raw):
                        records = {(pc, raw, slot): (1,)}
                        frame.check_choices(graph, {(pc, slot)}, {}, records, records)
                    if not i and frame.TOWN_TABLES[pc][2] == 24:
                        with self.assertRaisesRegex(ValueError, "Shop opening"):
                            verify(first)
                    else:
                        verify(i+first)
                    with self.assertRaisesRegex(ValueError, "Bad live selector"):
                        verify(i+first+1)

    def test_desk_cancellation(self):
        owners = {0x206: 0x200, 0x8266: 0x8266, 0xAEE4: 0xAEE4}
        events = {(0xB660, 0x206): 2, (0x83EC, 0xAEE4): 20}
        self.assertEqual(cov.restart_cancellations(owners.get, events), dict.fromkeys(owners.values(), 2))
        self.assertEqual(cov.restart_cancellations({0x206: 0x200}.get, events), {0x200: 2})

    def test_original_counts(self):
        observed = {(0x99D2,): (31099,)}
        visits = {0x99D2: (2524, 31099, 2524, 0, 0)}
        cov.check_retirements(visits, observed)
        for change in ({}, {(0x99D2,): (31100,)}, {**observed, (0,): (1,)}):
            with self.assertRaisesRegex(ValueError, "Retirement totals"):
                cov.check_retirements(visits, change)

    def test_suspended_paths(self):
        s = cov.Step
        graph = {0x206: s(4, "next", (0x2A8,)), 0x2A8: s(4, "indexed call", (0x2C6, 0x2CE)),
                 0x2AC: s(2, "return"), 0x2C6: s(4, "jump", (0x12000,)),
                 0x2CE: s(4, "jump", (0x12000,)), 0x12000: s(4, "call", (0x99D2,)),
                 0x12004: s(2, "return"), 0x99D2: s(4, "conditional", (0x9A6C, 0x9BA4)),
                 0x9A6C: s(4, "jump", (0x110C0,)), 0x9BA4: s(4, "jump", (0x110C6,)),
                 0x110C0: s(2, "next", (0x110C6,)), 0x110C6: s(2, "return")}
        text = ("0 200 3 206 2ac 0 0 0\n1 0 1 2c6 12004 2ac 2c6 2a8\n"
                "2 f5ac 0 99d2 110c0 12004 9a6c 12000\n")
        with tempfile.TemporaryDirectory() as where:
            path = Path(where)/"active"
            path.write_text(text)
            self.assertEqual(frame.active_calls(graph, cov.owner, path, {}), {0x200: 1, 0xF5AC: 1})
            recorded = {(0x2A8, 0x2C6): 1, (0x2C6, 0x12000): 1,
                        (0x12000, 0x99D2): 1, (0x9A6C, 0x110C0): 1}
            frame.active_calls(graph, cov.owner, path, {}, transfers=recorded)
            for edge in recorded:
                with self.subTest(edge=edge), self.assertRaisesRegex(ValueError, "Missing active transfer"):
                    frame.active_calls(graph, cov.owner, path, {}, transfers=recorded | {edge: 0})
            for old, new, why in (("2c6 2a8", "2ce 2a8", "active tail"),
                                  ("9a6c", "9ba4", "suspended PC")):
                path.write_text(text.replace(old, new))
                with self.assertRaisesRegex(ValueError, "Unreachable " + why):
                    frame.active_calls(graph, cov.owner, path, {})

    def test_suspended_conditional(self):
        s = cov.Step
        graph = {0x206: s(4, "call", (0x12000,)), 0x20A: s(2, "return"),
                 0x12000: s(4, "conditional", (0x11350, 0x12004)), 0x12004: s(2, "return"),
                 0x11350: s(2, "return")}
        root = "0 200 3 206 20a 0 0 0"
        frame_row = "1 110ee 0 11350 11350 20a 0 12000"
        with tempfile.TemporaryDirectory() as where:
            path = Path(where)/"active"
            def check(row):
                path.write_text(root+"\n"+row)
                return frame.active_calls(graph, cov.owner, path, {})
            self.assertEqual(check(frame_row), {0x200: 1, 0x110EE: 1})
            # A distinct original caller can have the same registered
            # destination. Its physical return belongs to another entry.
            graph[0x12006] = s(4, "jump", (0x11350,))
            graph[0x1200A] = s(4, "call", (0x12006,))
            graph[0x1200E] = s(2, "return")
            with self.assertRaises(ValueError):
                check(frame_row.replace("12000", "12006"))
            for i, replacement in enumerate(("2", "200", "1", "12004", "10011350", "20c", "12000", "12004")):
                fields = frame_row.split()
                fields[i] = replacement
                with self.subTest(index=i), self.assertRaises(ValueError):
                    check(" ".join(fields))

    def test_original_call_within_helper(self):
        s = cov.Step
        g = {0x206: s(2, "next", (0x2A8,)), 0x2A8: s(4, "indexed call", (0x2C6,)),
             0x2AC: s(2, "return"), 0x2C6: s(4, "jump", (0x12004,)),
             0x12004: s(4, "call", (0x12010,)), 0x12010: s(2, "next", (0x12012,)),
             0x12012: s(2, "return"), 0x12008: s(4, "call", (0xF5AC,)),
             0x1200C: s(2, "return"), 0xF5AC: s(2, "return")}
        base = "0 200 3 206 2ac 0 0 0\n1 0 1 2c6 12012 2ac 2c6 2a8\n"
        with tempfile.TemporaryDirectory() as where:
            path = Path(where)/"active"
            path.write_text(base)
            self.assertEqual(frame.active_calls(g, cov.owner, path, {}), {0x200: 1})
            path.write_text(base.replace("12012", "12008")+"2 0 1 12010 12012 12008 0 12004\n")
            with self.assertRaisesRegex(ValueError, "Extra internal helper frame"):
                frame.active_calls(g, cov.owner, path, {})
            path.write_text(base.replace("12012", "1200c")+"2 f5ac 0 f5ac f5ac 1200c 0 12008\n")
            self.assertEqual(frame.active_calls(g, cov.owner, path, {}), {0x200: 1, 0xF5AC: 1})

    def test_single_active_interrupt(self):
        s = cov.Step
        g = {0x206: s(4, "call", (0x6B8C,)), 0x20A: s(2, "return"),
             0x6B8C: s(4, "next", (0x6B90,)), 0x6B90: s(2, "return"),
             0x5A90: s(4, "call", (0x6B98,)), 0x5A94: s(2, "interrupt return"),
             0x6B98: s(2, "return")}
        base = ("0 200 3 206 20a 0 0 0\n1 6b8c 0 6b8c 6b90 20a 0 206\n"
                "2 5a90 2 5a90 5a90 6b90 0 6b90\n")
        with tempfile.TemporaryDirectory() as where:
            path = Path(where)/"active"
            for valid, pc, depth in ((base, "5a90", 3),
                                     (base.replace("5a90 6b90", "5a94 6b90") +
                                      "3 6b98 0 6b98 6b98 5a94 0 5a90\n", "6b98", 4)):
                path.write_text(valid)
                self.assertEqual(frame.active_calls(g, cov.owner, path, {0x6B90: 1})[0x5A90], 1)
                path.write_text(valid+f"{depth} 5a90 2 5a90 5a90 {pc} 0 {pc}\n")
                with self.assertRaisesRegex(ValueError, "Second active interrupt"):
                    frame.active_calls(g, cov.owner, path, {0x6B90: 1, int(pc, 16): 1})

    def test_discard_path(self):
        s = cov.Step
        g = {0x206: s(4, "call", (cov.DRIVER,)), 0x20A: s(2, "return"),
             cov.READER: s(2, "next", (0xB9EEA,)), 0xB9EEA: s(4, "indexed call", (0xB9F3A,)),
             0xB9F3A: s(4, "jump", (0xBA1FA,)), 0xBA1FA: s(2, "next", (0xBA1FC,)),
             0xB9EEE: s(2, "return"), 0xBA1FC: s(2, "return")}
        with tempfile.TemporaryDirectory() as where:
            path = Path(where)/"active"
            for caller in (0xB995E, 0xB9A30, 0xB9AA6, 0xB9B5A, 0xB9BB2):
                g[cov.DRIVER] = s(2, "next", (caller,))
                g[caller] = s(4, "call", (cov.READER,))
                g[caller+4] = s(2, "return")
                outer = f"0 200 3 206 20a 0 0 0\n1 b9886 0 b9886 {caller+4:x} 20a 0 206\n"
                reader = f"2 b9ede 0 b9ede ba1fc {caller+4:x} 0 {caller:x}\n"
                inner = "3 b9ef2 0 b9f3a ba1fa b9eee 0 b9eea\n"
                for depth, text in ((4, outer+reader.replace("ba1fc", "b9eee")+inner),
                                    (3, outer+reader), (2, outer)):
                    path.write_text(text)
                    pending = int(depth == 3)
                    actual = frame.active_calls(g, cov.owner, path, {}, pending_discards=pending)
                    self.assertEqual(sum(actual.values()), depth)
                    with self.assertRaisesRegex(ValueError, "Unmatched pending sound discard"):
                        frame.active_calls(g, cov.owner, path, {}, pending_discards=1-pending)
                path.write_text(outer+reader)
                calls = {(0x206, cov.DRIVER): 1, (caller, cov.READER): 1}
                frame.active_calls(g, cov.owner, path, {}, pending_discards=1, transfers=calls)
                other = 0xB9A30 if caller == 0xB9AA6 else 0xB9AA6
                wrong = {(0x206, cov.DRIVER): 1, (other, cov.READER): 1}
                with self.assertRaisesRegex(ValueError, f"Missing active transfer .*{caller:X}"):
                    frame.active_calls(g, cov.owner, path, {}, pending_discards=1, transfers=wrong)
                path.write_text(outer+reader.replace(f" 0 {caller:x}", " 0 b9eea"))
                with self.assertRaisesRegex(ValueError, "Bad suspended entry"):
                    frame.active_calls(g, cov.owner, path, {})
            g[0xB9F3A] = s(2, "return")
            path.write_text(outer+reader)
            with self.assertRaisesRegex(ValueError, "Unverified command discard"):
                frame.active_calls(g, cov.owner, path, {})

    def test_recorded_discard(self):
        # Two legitimate paths join at the reader. Only the first was
        # taken. Run the complete counter audit on a synthetic recording.
        s = cov.Step
        g = {0x206: s(4, "call", (cov.DRIVER,)), 0x20A: s(2, "return"),
             cov.DRIVER: s(4, "conditional", (0xB9A30, 0xB9AA6)),
             cov.READER: s(2, "next", (0xB9EEA,)), 0xB9EEA: s(4, "indexed call", (0xB9F3A,)),
             0xB9F3A: s(4, "jump", (0xBA1FA,)), 0xBA1FA: s(2, "next", (0xBA1FC,)),
             0xB9EEE: s(2, "return"), 0xBA1FC: s(2, "return")}
        for caller in (0xB9A30, 0xB9AA6):
            g[caller] = s(4, "call", (cov.READER,))
            g[caller+4] = s(2, "return")
        active = ("0 200 3 206 20a 0 0 0\n1 b9886 0 b9886 b9a34 20a 0 206\n"
                  "2 b9ede 0 b9ede ba1fc b9a34 0 b9a30\n")
        # Only the full-cartridge graph validation needs a substitute.
        with tempfile.TemporaryDirectory() as where, patch.object(cov, "validate", return_value=set()):
            folder = Path(where)
            for name in ("interrupts", "selectors", "original-selectors"):
                (folder/(name+".txt")).write_text("")
            transfers = ["206 b9886", "b9a30 b9ede", "b9eea b9f3a", "ba1fa ba1fc"]
            (folder/"transfers.txt").write_text("".join(row+" 1\n" for row in transfers))
            (folder/"edges.txt").write_text("\n".join(transfers+["b9886 b9a30", "b9ede b9eea", "b9f3a ba1fa"]))
            retired = {0x200: 1, cov.DRIVER: 2, cov.READER: 2, cov.COMMAND: 2}
            (folder/"observed.txt").write_text("".join(f"{p:x} {retired.get(p, 0)}\n" for p in cov.OWNERS))
            (folder/"executions.txt").write_text("".join(
                f"{p:x} {int(p in retired)} {retired.get(p, 0)} 0 {int(p == cov.COMMAND)} 0\n"
                for p in cov.OWNERS))
            path = folder/"active.txt"
            path.write_text(active)
            cov.counts(g, folder)
            path.write_text(active.replace("b9a34", "b9aaa").replace("b9a30", "b9aa6"))
            with self.assertRaisesRegex(ValueError, "Missing active transfer .*B9AA6"):
                cov.counts(g, folder)
            path.write_text(active.replace("ba1fc", "b9eee"))
            with self.assertRaisesRegex(ValueError, "Unmatched pending sound discard"):
                cov.counts(g, folder)

    def test_remaining_frames(self):
        steps = {0x206: cov.Step(2, "next"), 0x5A90: cov.Step(4, "next")}
        lines = ["0 200 3 206 206 0 0 0", "1 5a90 2 5a90 5a90 206 0 206"]
        with tempfile.TemporaryDirectory() as where:
            path = Path(where)/"active"
            path.write_text("\n".join(lines))
            irqs = {0x206: 1}
            self.assertEqual(frame.active_calls(steps, cov.owner, path, irqs), {0x200: 1, 0x5A90: 1})
            self.assertEqual(irqs[0x206], 0)
            for text in ("", lines[1], lines[0]+"\n"+lines[0],
                         lines[0].replace(" 3 ", " 0 "),
                         "\n".join(lines).replace("206 0 206", "200 0 206")):
                path.write_text(text)
                with self.assertRaises(ValueError):
                    frame.active_calls(steps, cov.owner, path, {0x206: 1})


class VisitTests(unittest.TestCase):
    def setUp(self):
        # A minimal graph with the same region boundaries and external
        # transfers. Addresses inside the regions here are synthetic.
        step = cov.Step
        self.graph = {
            0x12200: step(4, "indexed call", tuple(cov.GAMEPLAY)),
            0x12204: step(2, "return"),
            0x6B98: step(2, "next", (0x6BBC,)),
            0x6BBC: step(2, "return"),
            0x116BA: step(2, "next", (0x117CC,)),
            0x117CC: step(6, "call", (0x6B98,)),
            0x117D2: step(2, "return"),
            0xF270: step(2, "next", (0xF284,)),
            0xF284: step(4, "call", (0xDDB0,)),
            0xDDB0: step(2, "next", (0xDDCE,)),
            0xDDCE: step(2, "return"),
            0xF288: step(2, "return"),
            0xF308: step(2, "next", (0xF324,)),
            0xF324: step(4, "jump", (0xF4BE,)),
            0xF4BE: step(2, "return"),
            cov.IRQ_RETURN: step(2, "interrupt return"),
        }
        self.observed = {(pc, t) for pc, s in self.graph.items() for t in s.targets}
        self.observed.update(cov.RESUMES | {(0x117D2, 0x12204), (0xF288, cov.PROBE_END),
                                            (0xF4BE, cov.PROBE_END),
                                            (cov.IRQ_RETURN, 0x6BBC)})

    def test_visits(self):
        rows, unknown = cov.census(self.graph, self.observed, False)
        self.assertEqual(unknown, 0)
        self.assertEqual(len(rows), 4)
        for _, n, total, _, _, e, exits in rows:
            self.assertEqual(n, total)
            self.assertEqual(e, exits)
        self.assertEqual(cov.validate(self.graph, {(0x12200, 0x12300)}), {(0x12200, 0x12300)})

    def test_cleanup_entry(self):
        # Another owner enters money only at its entry or the cleanup.
        graph = dict(self.graph)
        graph[0xF490] = cov.Step(4, "jump", (0xF4BE,))
        graph[0xF48C] = cov.Step(4, "jump", (0xF324,))
        graph[0xF484] = cov.Step(4, "jump", (0xF4BE,))
        self.assertEqual(cov.validate(graph, {(0xF490, 0xF4BE)}), set())
        for edge in ((0xF48C, 0xF324), (0xF484, 0xF4BE)):
            with self.subTest(edge=edge), self.assertRaisesRegex(ValueError, "Unexpected transition"):
                cov.validate(graph, {edge})

    def test_live_return_rejects_isolated_stop(self):
        with self.assertRaisesRegex(ValueError, "Unexpected transition"):
            cov.validate(self.graph, {(0xF288, cov.PROBE_END)})

    def test_illegal_transfers(self):
        for edge in [(0x12300, 0x6B98), (0x12300, 0x6BBC), (0x6B98, 0x6B9A),
                     (0x6B9A, 0x6BBC), (0x6BBC, 0xF288), (0x6BBC, 0x12300),
                     (0xF324, 0xF4C0), (0xDDCE, 0x117D2), (cov.IRQ_RETURN, 0x6B9A)]:
            with self.subTest(edge=edge), self.assertRaisesRegex(ValueError, "Unexpected transition"):
                cov.census(self.graph, self.observed | {edge}, True)

    def test_missing_evidence(self):
        for partial in (False, True):
            with self.assertRaisesRegex(ValueError, "No executed edges"):
                cov.census(self.graph, set(), partial)
        for edge in self.observed - {(cov.IRQ_RETURN, 0x6BBC)}:
            if edge[0] == 0x12200:
                continue  # directed probes can start at the entry
            if edge[0] == 0xDDB0:
                continue  # the party search is a separate converted owner
            with self.subTest(edge=edge), self.assertRaises(ValueError):
                cov.census(self.graph, self.observed - {edge}, False)
        rows, _ = cov.census(self.graph, {(0x6B98, 0x6BBC)}, True)
        self.assertEqual(rows[0][1:3], (1, 2))


if __name__ == "__main__":
    unittest.main()
