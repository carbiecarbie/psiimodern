import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import compare_phone as phones

DIGESTS = ("a" * 64, "b" * 64, "c" * 64)
TEXT = f"Outputs {' '.join(DIGESTS)}\ncheck 90 frames 1.000 s 90.0 frames/s, processor 1.500 s\n"
HEARD = TEXT.replace("check", "heard")


class PhoneTests(unittest.TestCase):
    def test_only_complete_results_count(self):
        self.assertEqual(phones.outputs(TEXT, "check"), (*DIGESTS, 90))
        self.assertEqual(phones.outputs(HEARD, "heard"), (*DIGESTS, 90))
        for text in ("", TEXT.split("\n")[0], TEXT.split("\n")[1], TEXT * 2, TEXT.replace("a", ""), HEARD,
                     TEXT.replace("a", "z"), TEXT[:TEXT.index("frames ") + 7], TEXT + "Warning\n",
                     TEXT.replace("1.000", ".."), TEXT.replace("90.0", "1..2")):
            with self.assertRaises(RuntimeError):
                phones.outputs(text, "check")

    def test_every_recording_is_required(self):
        limits = {p.stem: 1 for p in (phones.ROOT / "recordings").glob("*.rec")}
        limits |= {f"first-{name}": 1 for name in phones.FIRST}
        self.assertEqual(len(phones.inventory(limits)), 42)
        for name in ("opening", "first-town"):
            with self.assertRaises(RuntimeError):
                phones.inventory({k: 1 for k in limits if k != name})
        with self.assertRaises(RuntimeError):
            phones.inventory(limits | {"other": 1})

    def test_each_field_is_compared(self):
        good = (*DIGESTS, 90)
        self.assertEqual(phones.compare("x", good, good, 90), [])
        for i in range(3):
            bad = tuple("d" * 64 if i == k else v for k, v in enumerate(good))
            self.assertEqual(phones.compare("x", good, bad, 90), [f"x: {phones.FIELDS[i]} DIFFERENT"])
        self.assertEqual(len(phones.compare("x", good, good, 91)), 1)

    def session(self, fault=None, absent=None):
        """A pretend phone. A fault is part of a command and what it answers."""
        there = {"/data/local/tmp/other"} | ({fault} if isinstance(fault, str) else set())
        kept = set(there)
        fault = None if isinstance(fault, str) else fault

        def command(args, limit):
            line = " ".join(map(str, args[3:]))
            if fault and fault[0] in line:
                if isinstance(fault[1], Exception):
                    raise fault[1]
                return fault[1]
            if "getprop ro.product.model" in line:
                return "Phone\n"
            if "getprop" in line:
                return "arm64-v8a\n"
            if "mkdir" in line:
                there.add(line.split()[-1])
            if "rm -rf" in line:
                there.discard(line.split()[-1])
            if "ls -d" in line:
                name = line.split()[3]
                return "\n".join(p for p in there if p == name or name[-1] == "*" and p.startswith(name[:-1]))
            return TEXT if "console_run check" in line else HEARD if "console_run heard" in line else ""

        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(phones, "command", command):
            limits = {"one": 90, "first-two": 90}
            expected = {(m, n): (*DIGESTS, 90) for m in phones.MODES for n in limits if (m, n) != absent}
            result = phones.phone("adb", "serial", "tool", {"rom": "r", "first": "f"}, Path(tmp), limits, expected, 0)
            self.assertLessEqual(kept, there)
            return result

    def test_a_good_phone_passes_and_any_fault_fails(self):
        text, bad = self.session()
        self.assertFalse(bad, text)
        self.assertIn("4 runs of 2 recordings", text)
        for fault in (("heard first", HEARD.replace("b" * 64, "e" * 64)), ("heard first", TEXT), ("check rom", ""),
                      ("heard rom", RuntimeError("lost")), ("push r", RuntimeError("full")), ("mkdir", RuntimeError("exists")),
                      ("rm -rf", RuntimeError("lost")), ("abi", "armeabi-v7a"), ("model", RuntimeError("lost")),
                      phones.AWAY + "old"):
            text, bad = self.session(fault)
            self.assertTrue(bad, f"{fault}\n{text}")
        self.assertTrue(self.session(absent=("heard", "one"))[1])

    def test_a_folder_of_someone_else_stays(self):
        taken = phones.AWAY + "ab"
        seen = []

        def command(args, limit):
            line = " ".join(map(str, args[3:]))
            seen.append(line)
            if "mkdir" in line:
                raise RuntimeError("File exists")
            return "arm64-v8a" if "getprop" in line else taken if f"ls -d {taken} " in line else ""

        with mock.patch.object(phones, "command", command), mock.patch.object(phones.secrets, "token_hex", lambda n: "ab"):
            self.assertTrue(phones.phone("adb", "serial", "tool", {}, Path(), {}, {}, 0)[1])
        self.assertFalse([line for line in seen if "rm " in line])


if __name__ == "__main__":
    unittest.main()
