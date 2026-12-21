"""Extend the private cold reload cases with physical movement and a victory."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from route_matrix import shared, require, coverage

verify, boosted, rev, first, short = sys.argv[1:]


def route(root, name, cart):
    folder = root/name
    folder.mkdir()
    path, start, length = shared(name, Path(short))
    require(length == 3000, "Changed reload prefix")
    save = path.with_suffix(".sav")
    lines = path.read_text(encoding="ascii").splitlines()[5:-1]
    lines += ["pad 3000 L", "pad 3400 D", "pad 3550 U", "pad 3700 R"]
    if name == "mid":
        for i in range(12):
            lines.append(f"pad {3800+80*i} {'LR'[i%2]}")
        stop, reset, end = 4760, 6100, 6460
    else:
        stop, reset, end = 3900, 5540, 5920
    lines.append(f"pad {stop} -")
    for f in range(stop, end-9, 24):
        lines.extend([f"pad {f+5} C", f"pad {f+8} -"])
    header = ["psiimodern-input 1", "rom "+hashlib.sha1(Path(cart).read_bytes()).hexdigest(),
              "cart "+hashlib.sha256(start).hexdigest(), "timing ntsc-v1", "power 0"]

    def manifest(label, settings, rows):
        output = folder/(label+".input")
        output.write_text("\n".join(header+["options "+settings]+rows+[f"end {end}", ""]),
                          encoding="ascii", newline="\n")
        return output

    regular = manifest("original", "normal 1 1", lines)
    changes = lines+[f"set {reset} normal 1 1"]
    changes.sort(key=lambda line: int(line.split()[1]))
    enhanced = manifest("enabled", "normal 4 2", changes)
    baseline = folder/"baseline"
    subprocess.run([verify, cart, regular, baseline, "--control", "--initial", save], check=True)
    steps = coverage.walk(coverage.read_rom(Path(cart), "Rev A" if name == "late" else "First"))
    coverage.counts(steps, baseline, battle=True)
    subprocess.run([boosted, cart, save, enhanced, folder/"pictures", baseline/"ledger.txt"], check=True)
    require(start == save.read_bytes(), "Changed original save")


def run(root):
    require(not root.resolve().is_relative_to(Path(__file__).resolve().parents[1]), "Keep captures outside Git")
    root.mkdir()
    with ThreadPoolExecutor(max_workers=2) as pool:
        cases = [pool.submit(route, root, name, cart) for name, cart in (("mid", first), ("late", rev))]
        for task in cases:
            task.result()


if "PSII_TEST_OUTPUT" in os.environ:
    run(Path(os.environ["PSII_TEST_OUTPUT"])/"later")
else:
    with tempfile.TemporaryDirectory() as temp:
        run(Path(temp)/"later")
