"""Replay the original equipment case with separate cartridge and save copies."""
from concurrent.futures import ThreadPoolExecutor
import os
import shutil
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/"tools"))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import coverage
import route_matrix
from evidence import require


def audit_controls(steps, case):
    """Edit one observation in disposable copies of the actual exchange."""
    with tempfile.TemporaryDirectory(dir=case.parent) as temp:
        folder = Path(temp)
        for file in case.glob("*.txt"):
            if file.name != "ledger.txt":
                shutil.copyfile(file, folder/file.name)
        coverage.counts(steps, folder)
        # The field and room can each give one return to the converted
        # party search. The roster's nested call has its own converted
        # row. An original helper row there is rejected.
        path = folder / "probe.txt"
        root = "0 200 3 206 2ac 0 0 0\n"
        field = "1 200 0 2c6 7d8e 2ac 0 2a8\n"
        room = "1 8266 0 2ce 83f0 2ac 2ce 2a8\n"
        roster = room + "2 aee4 0 aee4 af92 83f0 0 83ec\n3 eada 0 f550 f568 af92 0 af8e"
        for text in (field + "2 aee4 0 d7be d7fa 7d8e 0 7d8a",
                     field + "2 ddb0 0 d7be ddb4 7d8e dda6 7d8a",
                     room + "2 ddb0 0 aee4 ddb4 83f0 dda6 83ec",
                     room + "2 aee4 0 aee4 b406 83f0 0 83ec",
                     room + "2 f5ac 0 aee4 110c6 83f0 b402 83ec", roster,
                     roster + "\n4 eada 0 f570 f570 f568 0 f566"):
            path.write_text(root + text, encoding="ascii")
            coverage.frame.active_calls(steps, coverage.owner, path, {})
        path.write_text(root + roster + "\n4 0 1 f570 f570 f568 0 f566", encoding="ascii")
        try:
            coverage.frame.active_calls(steps, coverage.owner, path, {})
        except ValueError as error:
            require(str(error) == "Incorrect remaining frame or owner", "Wrong nested call rejection")
        else:
            raise ValueError("Accepted an original helper row in converted code")
        require({(0xB402, 0xB406), (0xB402, 0x110C6)} <= set(coverage.pairs(folder / "edges.txt")),
                "Missing service conditional paths")
        print("Nested helper row rejected and both service conditional paths matched")
        for name, old, new, reason in (
                ("active", "7d78 2ac 0 2a8", "7d78 2ac 2ce 2a8", "Unreachable active tail"),
                ("selectors", "9a2a 0 9a2e 9", "9a2a 0 9a2e 10", "Selector counts"),
                ("original-selectors", "9a2a 0 9a2e 9", "9a2a 0 9a2e 10", "Selector counts"),
                ("selectors", "f5dc 0 f5ee 1854", "f5dc 0 f5ee 1855", "Missing indexed call"),
                ("executions", "99d2 2524 31099", "99d2 2524 31100", "Retirement totals"),
                ("observed", "99d2 31099", "99d2 31100", "Retirement totals")):
            path = folder/(name+".txt")
            text = path.read_text(encoding="ascii")
            require(text.count(old) == 1, "Missing clean observation " + old)
            path.write_text(text.replace(old, new), encoding="ascii")
            try:
                coverage.counts(steps, folder)
            except ValueError as error:
                require(str(error).startswith(reason), f"Wrong rejection for {name}: {error}")
            else:
                raise ValueError("Accepted changed " + name)
            path.write_text(text, encoding="ascii")
        coverage.counts(steps, folder)
    print("Six independent suspended-tail, selector and retirement faults rejected")


def check(output):
    exe, short, *images = sys.argv[1:]
    source, save, _ = route_matrix.shared("mid", Path(short))
    base_rows = source.read_text(encoding="ascii").splitlines()
    folder = output / "field-exchange"
    folder.mkdir()

    def run_release(rom, name):
        data = coverage.read_rom(Path(rom), name)
        case = folder / name.replace(" ", "-")
        # Only Rev A accepts a recording. The local manifest accepts
        # both releases. Preserve every pad transition and save byte.
        rows = list(base_rows)
        rows[:2] = ["psiimodern-input 1", "rom "+coverage.RELEASES[name]]
        rows.insert(5, "options normal 1 1")
        replay = case.with_suffix(".input")
        replay.write_text("\n".join(rows)+"\n", encoding="ascii", newline="\n")
        start = case.with_suffix(".sav")
        start.write_bytes(save)
        print(name, "direct exchange", flush=True)
        subprocess.run([exe, rom, replay, case, "--exchange", "--initial", start, "--spread"], check=True)
        steps = coverage.walk(data)
        visits = coverage.counts(steps, case)
        audit_controls(steps, case)
        require(visits[0x99D2][1] > 0, "No field execution")
        require(len((case/"ledger.txt").read_bytes().splitlines()) == 4876, "Incomplete exchange")
        for i in range(3):
            require((case/str(i)/"psii.sav").read_bytes() == save, "Changed exchange save")

    with ThreadPoolExecutor(max_workers=2) as pool:
        tasks = [pool.submit(run_release, rom, name)
                 for rom, name in zip(images, coverage.RELEASES, strict=True)]
        for task in tasks:
            task.result()


if __name__ == "__main__":
    if "PSII_TEST_OUTPUT" in os.environ:
        check(Path(os.environ["PSII_TEST_OUTPUT"]))
    else:
        with tempfile.TemporaryDirectory() as temp:
            check(Path(temp))
