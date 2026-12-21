"""A bounded fourth-boot sound check. This never runs the connected campaign."""
from hashlib import file_digest, sha1
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import recording
import coverage
from coverage import require

LIMIT = 16_000
TAPE = "ad19cdbb7991b42474b8d3a906f8bf6d985337e2a8388cc15746bc3f042818c1"
START = "4848d2d424923e7f2800532946963ea608da616d0ff45ac9d1b11ecede5ccbda"
HISTORY = "928e558dc8950b4cc281dca055ce34b1302ced619816db3016c84c3402257afc"


def digest(path):
    with path.open("rb") as f:
        return file_digest(f, "sha256").hexdigest()


def check(exe, rom, tape, source, history, work):
    require(not work.resolve().is_relative_to(ROOT), "Keep evidence outside the checkout")
    require(sha1(rom.read_bytes()).hexdigest() == recording.ROM, "Expected Rev A")
    require((digest(tape), digest(source), digest(history)) == (TAPE, START, HISTORY), "Input mismatch")
    raw, image = tape.read_bytes(), source.read_bytes()
    require(recording.parse(raw, image)[0] == 3_639_104, "Changed recording")
    binary = digest(exe)
    work.mkdir()
    local = work / "start.sav"
    local.write_bytes(image)
    result = work / "sample"
    subprocess.run([exe, rom, tape, result, "--limit", str(LIMIT), "--initial", local,
                    "--expected", history, "--spread"], check=True)
    with history.open("rb") as prior, (result / "ledger.txt").open("rb") as current:
        for i in range(1, LIMIT + 1):
            line = current.readline()
            require(line.startswith(f"{i} ".encode()) and len(line.split()) == 23
                    and line == prior.readline(), f"Wrong history at row {i}")
        require(not current.read(1), "Exceeded the directed frame limit")
    coverage.counts(coverage.walk(rom.read_bytes()), result)
    transfers = {}
    for row in (result / "transfers.txt").read_text().splitlines():
        a, b, count = row.split()
        key = int(a, 16), int(b, 16)
        require(key not in transfers and int(count) > 0, "Invalid transfer count")
        transfers[key] = int(count)
    returns = transfers.get((0xBA1FC, 0xB9BB6))
    require(returns == 18, "Missing fifth-reader returns")
    require(all((result / str(i) / "psii.sav").read_bytes() == image for i in range(3)),
            "Unexpected sample save")
    require(local.read_bytes() == source.read_bytes() == image and digest(exe) == binary and
            digest(tape) == TAPE and digest(history) == HISTORY, "Inputs or verifier changed")
    receipt = dict(frames=LIMIT, matched=LIMIT, fifth_reader=returns, tape=TAPE, start=START,
                   expected=HISTORY, ledger=digest(result / "ledger.txt"), verifier=binary)
    (work / "checked.json").write_text(json.dumps(receipt, indent=2), encoding="ascii")
    print("Matched 16000 rows and 18 returns to $B9BB6 on the bounded Rev A sample")


if __name__ == "__main__":
    args = list(map(Path, sys.argv[1:]))
    if out := os.getenv("PSII_TEST_OUTPUT"):
        check(*args, Path(out) / "sound-prefix")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            check(*args, Path(tmp) / "sound-prefix")
