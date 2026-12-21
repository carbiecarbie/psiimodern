"""Compare two separate processes, including every transfer and boundary."""
from pathlib import Path
from hashlib import sha1, sha256
import os
import itertools
import re
import subprocess
import sys

nm, isolated, original, *images = sys.argv[1:]
symbols = subprocess.check_output([nm, "-C", isolated])
if (b"psii::execute_routine(" not in symbols or
        re.search(rb"Moira|moira::|MainCpu|m68k_decode|m68k_disasm", symbols)):
    raise ValueError("Unexpected CPU linkage in isolated proof")
if b"psii::MainCpu" not in subprocess.check_output([nm, "-C", original]):
    raise ValueError("Missing original control")
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import coverage as cov


def check_sound(image, *, upload=False):
    rom = Path(image).read_bytes()
    identity = sha1(rom).hexdigest()
    release = next(name for name, pin in cov.RELEASES.items() if identity == pin)
    steps = cov.walk(rom)
    expected = {p for p in steps if 0xB9886 <= p < 0xBAAC6 or 0x5E0A <= p < 0x5E1A}
    if upload:
        expected = {pc for pc in steps if cov.owner(pc) == cov.UPLOAD}
    cov.require(len(expected) == (20 if upload else 1181), "Unexpected sound site inventory")
    original_run, converted = [subprocess.check_output([exe, image, "--upload" if upload else "--sound"])
                               for exe in (original, isolated)]
    cov.require(original_run and converted, "Missing sound proof")
    if original_run != converted:
        previous = b""
        for event, (a, b) in enumerate(itertools.zip_longest(original_run.splitlines(),
                                                             converted.splitlines())):
            if a != b:
                ticks = a.split()[1] if a and a.startswith((b"cpu ", b"bus ")) else b"0"
                raise ValueError(f"frame 1 event {event} half tick {int(ticks, 16)} "
                                 f"field isolated strobe after {previous}: {a} versus {b}")
            if a.startswith(b"sound "):
                previous = a
        raise ValueError("Inconsistent line endings")
    rows = converted.splitlines()
    visits = {tuple(int(n, 16) for n in row.split()[1:]) for row in rows if row.startswith(b"edge ")}
    cov.require({p for p, _ in visits} == expected, "Missing isolated sound site")
    for pc in expected:
        targets = {t for p, t in visits if p == pc}
        need = set(steps[pc].targets) if steps[pc].kind != "return" else {0xFF8000}
        cov.require(targets == need, f"Isolated edges at {pc:x}: {targets} versus {need}")
    if upload:
        cov.require(len(visits) == 22, "Incomplete loader coverage")
    else:
        cov.check_sound(steps, visits)
    if out := os.getenv("PSII_TEST_OUTPUT"):
        file = Path(out) / (("loader-" if upload else "isolated-") + release.replace(" ", "-") + ".edges")
        file.write_text("".join(f"{p:x} {t:x}\n" for p, t in sorted(visits)), encoding="ascii")
        cov.record_edges(file, __file__, isolated, original)
    print("Isolated sound", len(rows), "events", len(expected), "sites", len(visits), "edges",
          sha256(converted).hexdigest())


for image in images:
    x, y = [subprocess.check_output([exe, image]).splitlines() for exe in (original, isolated)]
    if not x:
        raise ValueError("Empty isolated proof")
    last = []
    for i, (a, b) in enumerate(itertools.zip_longest(x, y)):
        if a != b:
            raise ValueError(f"event {i}, last matches {last}, expected {a}, observed {b}")
        if a.startswith(b"step "):
            last = [a]
        else:
            last = last[:1] + last[1:][-2:] + [a]
    print("Matching bounded events", len(x))
    check_sound(image)
    check_sound(image, upload=True)
