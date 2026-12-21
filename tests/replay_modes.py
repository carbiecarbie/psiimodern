"""Exercise clock controls, broken history and interrupted verification on private copies."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from campaign import outputs, recording, require


def run(exe, rom, root):
    source = Path(__file__).resolve().parents[1] / "recordings/opening.rec"

    def check(name, *args, failure=None):
        folder = root / name
        result = subprocess.run([exe, rom, source, folder, *args],
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=75)
        if failure is None:
            require(result.returncode == 0 and "verified " in result.stdout, result.stdout)
        else:
            require(result.returncode == 1 and failure in result.stdout
                    and "verified " not in result.stdout, f"Missed {name}: {result.stdout}")
        return folder

    # The ordinary worker, the recording worker and continuous one-edge
    # stepping must agree. The variations are explicitly synthetic.
    common = ("--control", "--limit", "145")
    clean = check("clean", *common)
    check("offset", *common, "--shift")
    check("reset", *common, "--reset")
    rows = (clean / "ledger.txt").read_bytes().splitlines(keepends=True)
    require(len(rows) == 145 and rows[-1].startswith(b"145 "), "Missing frames")
    again = check("repeat", "--limit", "145", "--expected", clean / "ledger.txt")
    require((again / "ledger.txt").read_bytes() == b"".join(rows), "Control did not repeat")
    for placement in ("dedicated", "spread"):
        placed = check(placement, "--limit", "145", "--expected", clean / "ledger.txt", "--" + placement)
        require((placed / "ledger.txt").read_bytes() == b"".join(rows), f"{placement}: changed history")
    paired = check("paired", *common, "--spread", "--expected", clean / "ledger.txt")
    require((paired / "ledger.txt").read_bytes() == b"".join(rows), "Paired control changed history")
    check("conflict", "--limit", "1", "--spread", "--dedicated", failure="!placement")
    require(not (root / "conflict").exists(), "Conflicting placement opened a save store")
    for name, column, want in [("seed", 11, "boundary seed"), ("history", 22, "event digest"),
                               ("buttons", 14, "next pad")]:
        line = rows[3].split()
        line[column] = b"0" if line[column] != b"0" else b"1"
        file = root / f"{name}.txt"
        file.write_bytes(b"".join(rows[:3]) + b" ".join(line) + b"\n" + b"".join(rows[4:9]))
        damaged = check(name, "--limit", "9", "--expected", file, failure="history " + want)
        require((damaged / "ledger.txt").read_bytes() == b"".join(rows[:3]), "Unverified result published")
    wrong = root / "unexpected.sav"
    wrong.write_bytes(bytes(8192))
    check("wrong", "--initial", wrong, "--limit", "1", failure="Recording identity")
    require(not (root / "wrong").exists(), "Invalid input opened a save store")

    # A change to any copy, including a trailing byte, must block the link.
    image = recording.BLANK
    sha = hashlib.sha256(image).hexdigest()
    for i in range(3):
        (clean / str(i) / "psii.sav").write_bytes(image)
    require(outputs(clean, sha) == image, "Clean cartridge mismatch")
    for i in range(3):
        target = clean / str(i) / "psii.sav"
        for data in (image[:-1], image+b"\0", image[:4095]+b"\x01"+image[4096:]):
            target.write_bytes(data)
            try:
                outputs(clean, sha)
            except ValueError:
                pass
            else:
                raise ValueError("Accepted damaged cartridge")
            target.write_bytes(image)
    print("Normal, shifted and reset clocks plus replay and transfer refusals verified")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        run(Path(sys.argv[1]), Path(sys.argv[2]), Path(work))
