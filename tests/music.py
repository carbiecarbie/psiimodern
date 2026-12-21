"""Run each paired case on both identified cartridges with private outputs."""
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import coverage as cov
from coverage import require
import sound_selectors


def check_dispatch(steps, edges):
    trial = {p for p in steps if 0xB9EDE <= p < 0xBA2FA}
    readers = {0xB995E, 0xB9A30, 0xB9AA6, 0xB9B5A, 0xB9BB2}
    incoming = {(p, t) for p, s in steps.items() if p not in trial for t in s.targets if t in trial}
    require(incoming == {(p, 0xB9EDE) for p in readers} | {(0xBA796, 0xBA1B6)},
            "Unexpected command caller")
    required = {(p, t) for p in trial for t in steps[p].targets}
    helpers = {(p, t) for p, t in required if t not in trial}
    require(len(helpers) == 17 and sum(steps[p].kind == "call" for p, _ in helpers) == 10,
            "Changed command helper boundary")
    require(len(trial) == 265 and trial <= {p for p, _ in edges}, "Missing command site")
    require(incoming | helpers <= edges, "Missing helper transfer")
    require({t for p, t in edges if p == 0xB9EEA} == set(steps[0xB9EEA].targets)
            == set(range(0xB9EF2, 0xB9F72, 4)), "Missing command slot")
    require(required <= edges, "Missing command outcomes including the directed ninth-track case")
    for p, t in edges:
        if p in trial and steps[p].kind != "return":
            require((p, t) in required, f"Unexpected command edge {p:x} -> {t:x}")
        if t in trial and p not in trial and steps[p].kind != "return":
            require((p, t) in incoming, f"Unexpected command entry {p:x} -> {t:x}")
    print("Independent walk matched 265 command sites and all crossings", flush=True)


def selector_controls(rom):
    steps = cov.walk(rom)
    require(sound_selectors.check(rom, steps) == (200, 5, 2), "Changed sound selector coverage")
    # Change one operand or source at a time in memory. No altered image
    # ever enters a machine or leaves this test.
    for p in (0xB9C47, 0xB9CF5, 0xB9EE7, 0xBA415, 0xBA8B5, 0xB9FED, 0xBA403, 0xBA40F,
              0xCC17, 0xDA0B, 0x72B3, 0x84B8, 0x27C0A+19, 0xC874, 0x2409A+56,
              0x2409A+57, 0x276C6+2, 0x27878+1):
        altered = bytearray(rom)
        altered[p] = 0xE2
        require(altered != rom, "Selector control did not change an input")
        try:
            sound_selectors.check(altered, steps)
        except ValueError:
            continue
        raise ValueError(f"Missed selector change at ${p:X}")
    for p in cov.SLOTS:
        altered = bytearray(rom)
        altered[p+2] ^= 8
        try:
            cov.indexed(altered, p)
        except ValueError:
            continue
        raise ValueError(f"Missed long index at ${p:X}")
    print("Checked all 200 track records and rejected 23 changes to selector inputs", flush=True)


def run(exe, mode, images, work):
    require(not work.resolve().is_relative_to(ROOT), "Use a private output folder")
    work.mkdir()
    tape = ROOT / "recordings/new-game.rec"
    raw = tape.read_bytes()
    require(sha256(raw).hexdigest() == "f6474cf7df5d40fa9a4143f8b68ec293c4b10539b01429fe17aaf651acfda167",
            "New-game tape changed")
    def run_release(name, path):
        rom = cov.read_rom(path, name)
        case = work / name.replace(" ", "-")
        case.mkdir()
        # The same physical inputs, explicitly bound to this release.
        local = case / "pad.input"
        text = raw.decode("ascii").replace("psiimodern-recording", "psiimodern-input")
        text = text.replace(cov.RELEASES["Rev A"], cov.RELEASES[name])
        local.write_bytes(text.replace("power 0\n", "power 0\noptions normal 1 1\n").encode("ascii"))
        print(name, mode, flush=True)
        subprocess.run([exe, path, mode, case, local], check=True)
        if mode == "dispatch":
            check_dispatch(cov.walk(rom), set(cov.pairs(case / "edges.txt")))
        if mode == "restore":
            steps = cov.walk(rom)
            for depth in (12, 11, 10):
                active_path = case / f"active-{depth}.txt"
                irqs = {0x6B90: 1}
                active = cov.frame.active_calls(steps, cov.owner, active_path, irqs)
                require(sum(active.values()) == depth and not any(irqs.values()), "Wrong sound depth")
            returns = cov.sound_returns(steps)[0xBA1FC]
            require({p+steps[p].size for p, s in steps.items() if s.resumes(p) and
                     cov.READER in s.targets} == returns, "Changed discard callers")
            print("Three live stacks across the discard and all five outer returns matched", flush=True)
        if mode == "systems":
            selector_controls(rom)
        cov.record_edges(case / "edges.txt", __file__, exe)

    pairs = list(zip(cov.RELEASES, images, strict=True))
    with ThreadPoolExecutor(len(pairs)) as pool:
        for job in [pool.submit(run_release, name, path) for name, path in pairs]:
            job.result()


if __name__ == "__main__":
    exe, mode, *images = sys.argv[1:]
    if out := os.getenv("PSII_TEST_OUTPUT"):
        run(exe, mode, list(map(Path, images)), Path(out) / ("sound-" + mode))
    else:
        with tempfile.TemporaryDirectory() as tmp:
            run(exe, mode, list(map(Path, images)), Path(tmp) / mode)
