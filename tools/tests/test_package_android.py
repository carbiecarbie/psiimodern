from pathlib import Path
import random
import sys
import unittest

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
