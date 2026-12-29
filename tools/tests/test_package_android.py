from pathlib import Path
import random
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import package_android as pack

ICON = ["res/2r.xml", "res/MR.png", "res/UR.png", "res/hW.png"]
PLACE = "http://schemas.android.com/apk/res/android:"
MANIFEST = f'''N: android=http://schemas.android.com/apk/res/android (line=2)
  E: manifest (line=2)
    A: {PLACE}versionCode(0x0101021b)=1020001
    A: {PLACE}versionName(0x0101021c)="1.2.0-beta.1" (Raw: "1.2.0-beta.1")
    A: package="org.psiimodern.game" (Raw: "org.psiimodern.game")
      E: uses-sdk (line=7)
        A: {PLACE}minSdkVersion(0x0101020c)=24
        A: {PLACE}targetSdkVersion(0x01010270)=35
      E: uses-feature (line=11)
      E: uses-feature (line=14)
      E: application (line=18)
        A: {PLACE}allowBackup(0x01010280)=false
        A: {PLACE}extractNativeLibs(0x010104ea)=false
          E: meta-data (line=25)
          E: activity (line=33)
            A: {PLACE}name(0x01010003)="org.psiimodern.game.PlayerActivity" (Raw: "org.psiimodern.game.PlayerActivity")
            A: {PLACE}exported(0x01010010)=true
              E: intent-filter (line=39)
                  E: action (line=40)
                  E: category (line=42)
'''


class PackageTests(unittest.TestCase):
    def refuses(self, call, *values):
        with self.assertRaises(ValueError):
            call(*values)

    def test_each_version_is_an_update(self):
        rising = ["1.1.1", "1.2.0-beta.1", "1.2.0-beta.2", "1.2.0-beta.98", "1.2.0", "1.2.1-beta.1", "1.10.0", "2.0.0-beta.1"]
        codes = [pack.number(v) for v in rising]
        self.assertEqual(codes, sorted(set(codes)))
        self.assertEqual(pack.number("1.2.0-beta.1"), 1020001)
        for wrong in ("", "1.2", "1.2.0-beta", "1.2.0-beta.0", "1.2.0-beta.100", "1.100.0", "v1.2.0", "1.2.0\n", "development"):
            self.refuses(pack.number, wrong)

    def test_only_the_expected_files_are_packed(self):
        good = [*pack.ENTRIES, *ICON]
        pack.names(good)
        for extra in ("assets/game.md", "assets/psii.sav", "lib/arm64-v8a/libsave_tests.so", "lib/armeabi-v7a/libmain.so",
                      "psiimodern.p12", "META-INF/CERT.RSA", "res/xx.png", good[0]):
            self.refuses(pack.names, [*good, extra])
        for name in good:
            self.refuses(pack.names, [n for n in good if n != name])

    def test_the_manifest_asks_for_nothing(self):
        pack.manifest(MANIFEST, "1.2.0-beta.1")
        self.refuses(pack.manifest, MANIFEST, "1.2.0")
        for old, new in (("  E: uses-sdk", "  E: uses-permission (line=5)\n      E: uses-sdk"),
                         ("  E: activity", "  E: service (line=32)\n          E: activity"),
                         ("  E: activity", "  E: activity (line=32)\n          E: activity"),
                         ("allowBackup(0x01010280)=false", "allowBackup(0x01010280)=true"),
                         ("extractNativeLibs(0x010104ea)=false", f"extractNativeLibs(0x010104ea)=false\n        A: {PLACE}debuggable(0x0101000f)=true"),
                         ('package="org.psiimodern.game"', 'package="org.psiimodern.game.trial"'),
                         ("=1020001", "=1"), ("Version(0x0101020c)=24", "Version(0x0101020c)=21"),
                         ("game.PlayerActivity", "game.TrialActivity")):
            self.assertIn(old, MANIFEST)
            self.refuses(pack.manifest, MANIFEST.replace(old, new), "1.2.0-beta.1")

    def test_the_player_has_its_parts_and_no_reference_processor(self):
        # The names stay as they are, so no mangled form is needed here.
        def entry(name, place, tag="inlined_subroutine"):
            return f'0x01:   DW_TAG_{tag}\n    DW_AT_abstract_origin\t(0x02 "{name}")\n    {place}\n    DW_AT_call_line\t(9)\n\n'
        pair = "DW_AT_low_pc\t(0x{:x})\n    DW_AT_high_pc\t(0x{:x})"
        ranges = "DW_AT_ranges\t(0x5\n      [0x{:x}, 0x{:x})\n      [0x{:x}, 0x{:x}))"
        inside, listed = pair.format(0x1100, 0x1110), ranges.format(1, 5, 0x1ff0, 0x2000)
        hidden = {f"part{i}": marker for i, marker in enumerate(pack.NATIVE)}
        def check(debug, table="SDL_main PlayerActivity_setAway\n", others=()):
            plain = {**hidden, **dict(others)}
            def run(tool, *_, given=""):
                return {"nm": table, "dwarf": debug, "demangle": "".join(plain[n] + ")\n" for n in given.split()),
                        "readelf": "  [14] .text   PROGBITS   0000000000001000 000000 001000 00  AX  0   0 16\n"}[tool]
            with patch.object(pack, "run", run):
                pack.player(SimpleNamespace(nm="nm", dwarf="dwarf", demangle="demangle", readelf="readelf"), "library", "", "")
        good = [entry(name, listed if i % 2 else inside) for i, name in enumerate(hidden)]
        check("".join(good))
        check("", "SDL_main PlayerActivity_setAway " + ") ".join(pack.NATIVE) + ")\n")
        self.refuses(check, "")
        nowhere = [ranges.split("\n")[0] + ")", pair.format(1, 5), pair.format(0x1100, 0x1100), pair.format(0x1ff0, 0x2001),
                   ranges.format(1, 5, 0x1100, 0x1100), "DW_AT_call_file\t(\"a.cpp\")"]
        for i, name in enumerate(hidden):
            rest = "".join(good[:i] + good[i + 1:])
            self.refuses(check, rest)
            for place in nowhere:
                self.refuses(check, rest + entry(name, place))
            self.refuses(check, rest + entry(name, inside, "GNU_call_site"))
        self.refuses(check, "".join(good[1:]) + entry("other", inside), "SDL_main PlayerActivity_setAway\n",
                     {"other": "psii::Playback::advance("})
        for name in ("psii::MainCpu::service_interrupt(", "psii::Machine::original_step(", "psii::SoundCpu::step("):
            self.refuses(check, "".join(good) + entry("other", inside), "SDL_main PlayerActivity_setAway\n", {"other": name})

    def test_a_piece_of_a_cartridge_is_found_anywhere(self):
        cartridge = random.Random(1).randbytes(4096) + bytes(4096) + bytes(range(256)) * 4
        wanted = pack.pieces(cartridge)
        self.assertEqual(len(wanted), 4096 // pack.PIECE)
        for start in (0, 7, 100):
            self.assertTrue(pack.holds(b"\1" * start + cartridge[320:400] + b"\2" * 9, wanted))
        # Tables that count exist in every program, as bytes and as words.
        self.assertFalse(pack.holds(bytes(range(256)) * 2 + bytes(99), wanted))
        self.assertTrue(pack.counts(b"".join(i.to_bytes(2, "big") for i in range(12, 28))))
        self.assertTrue(pack.counts(b"".join(i.to_bytes(2, "little") for i in range(12, 28))))
        self.assertFalse(pack.counts(cartridge[320:352]))


if __name__ == "__main__":
    unittest.main()
