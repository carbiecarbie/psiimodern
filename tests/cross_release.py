"""Cold-boot both US games with isolated save directories and directed physical inputs."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import recording  # noqa: E402


def check(condition, error):
    if not condition:
        raise RuntimeError(error)


def pattern(name, initial=recording.BLANK):
    # Validate v1 in its original Rev A context. Only the button pattern
    # becomes an input to these new, separately identified experiments.
    raw = (ROOT / "recordings" / (name + ".rec")).read_bytes()
    return b"".join(recording.expand(*recording.parse(raw, initial)))


def compare_names(out, cart):
    # Each cartridge uses the same two records in opposite slots. Compare
    # whole visible pictures, then require precisely the differing letters.
    def picture(edition, index):
        pixels = (out / edition / f"{index}.raw").read_bytes()
        check(len(pixels) == 2 * 320 * 224, "Bad picture size")
        return memoryview(pixels).cast("H")

    a, b = (picture("rev-a", n) for n in (63, 64))
    check(a == picture("first", 64) and b == picture("first", 63),
          "Crossed battle pictures differ")
    changed = set()
    for pos, (left, right) in enumerate(zip(a, b)):
        if left != right:
            y, x = divmod(pos, 320)
            check(16 <= x < 96 and 16 <= y < 32, "Unexpected change outside the name")
            changed.add((x - 16) // 8)
    records = cart.read_bytes()[0x17A14:0x17A28]
    columns = {i for i in range(10) if records[i] != records[i + 10]}
    check(changed and changed == columns, "Visible letters do not track the cartridge")
    print("Verified both swapped battle names on each release,", len(changed), "changed letters")


def run(exe, referee, rev_a, first, out):
    for cart, expected in ((rev_a, recording.ROM), (first, "fcd032ded2235171f51db316ad1b7688fbbdafe4")):
        check(hashlib.sha1(cart.read_bytes()).hexdigest() == expected, f"Wrong cartridge: {cart}")
    with ThreadPoolExecutor(max_workers=4) as pool:
        def start(cart, folder, mode, binary=exe):
            return pool.submit(subprocess.run, [binary, cart, folder, str(mode)], check=True)

        saves = []
        save_pad, battle_pad = pattern("save-revised"), pattern("battle")
        for edition, cart in (("rev-a", rev_a), ("first", first)):
            folder = out / edition
            folder.mkdir()
            (folder / "save.pad").write_bytes(save_pad)
            (folder / "battle.pad").write_bytes(battle_pad)
            saves.append(start(cart, folder, "save"))
            control = out / (edition + "-original")
            control.mkdir()
            shutil.copyfile(folder/"save.pad", control/"save.pad")
            saves.append(start(cart, control, "save", referee))

        # Both name probes are independent. Give all four producers of
        # the disk handoffs first use of the four process slots.
        names = [start(rev_a, out / "rev-a", "names"), start(first, out / "first", "names")]
        for test in saves:
            test.result()
        for case in ("interrupted/images.txt", "interrupted/psii.sav", "decline/psii.sav",
                     "overwrite/psii.sav", "overwrite/psii.sav.bak"):
            copies = [(out / (edition + suffix) / case).read_bytes()
                      for edition in ("rev-a", "first") for suffix in ("", "-original")]
            check(copies[0] and len(set(copies)) == 1, f"Original or cross-release mismatch in {case}")
        check((out/"rev-a/decline/psii.sav").read_bytes() == (out/"rev-a/overwrite/psii.sav.bak").read_bytes(),
              "Overwrite failed to preserve the old slot")
        load = pattern("load", (out / "rev-a/0/psii.sav").read_bytes())
        for slot in range(4):
            check((out / "rev-a" / str(slot) / "psii.sav").read_bytes() ==
                  (out / "first" / str(slot) / "psii.sav").read_bytes(),
                  f"Slot {slot} differs between releases after identical inputs")
        cases = []
        # Keep all native cross-release transfers. Additionally use a real
        # disk handoff in each direction between the two implementations.
        for edition, cart in (("rev-a", rev_a), ("first", first)):
            for suffix, binary in (("", referee), ("-original", exe)):
                origin = out/(edition + suffix)
                for slot in range(4):
                    check((origin/str(slot)/"psii.sav").read_bytes() ==
                          (out/edition/str(slot)/"psii.sav").read_bytes(), "Original save differs")
                original = origin/"0/psii.sav"
                folder = out/(edition + suffix + "-exchange")
                (folder/"0").mkdir(parents=True)
                (folder/"load.pad").write_bytes(load)
                copy = folder/"0/psii.sav"
                shutil.copyfile(original, copy)
                cases.append((start(cart, folder, 0, binary), original, copy))
        for source, other in (("rev-a", first), ("first", rev_a)):
            folder = out / (source + "-to-other")
            folder.mkdir()
            (folder / "load.pad").write_bytes(load)
            for n in range(4):
                original = out / source / str(n) / "psii.sav"
                profile = folder / str(n)
                profile.mkdir()
                copy = profile / "psii.sav"
                shutil.copyfile(original, copy)
                shutil.copyfile(original.with_name("maps.dat"), profile / "maps.dat")
                check(copy.read_bytes() == original.read_bytes(), "Damaged transfer")
                cases.append((start(other, folder, n), original, copy))
        for test, original, copy in cases:
            test.result()
            check(copy.read_bytes() == original.read_bytes(), "Cold load changed cartridge")

        for test in names:
            test.result()
        compare_names(out, rev_a)


if __name__ == "__main__":
    binary, referee, revised, early = map(Path, sys.argv[1:])
    if "PSII_TEST_OUTPUT" in os.environ:
        evidence = Path(os.environ["PSII_TEST_OUTPUT"]) / "cross-release"
        check(not evidence.resolve().is_relative_to(ROOT), "Keep captures outside the repository")
        evidence.mkdir()
        run(binary, referee, revised, early, evidence)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            run(binary, referee, revised, early, Path(tmp))
