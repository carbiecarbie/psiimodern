"""Exercise clock controls, broken history and interrupted verification on private copies."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from campaign import outputs, recording, require
import route_matrix


START, SPLIT, FIRST, SECOND = 10, 40, 46, 44


def branches(exe, rom, root):
    """Branch one short synthetic route from another. Damage each part of the handoff."""
    zeros = bytes(8192)
    common = [(START, "S"), (START + 2, "-")]

    def tape(name, count, changes, save=recording.BLANK):
        path = root / (name + ".rec")
        path.write_bytes(recording.encode(count, common + changes, save))
        return path

    first = tape("first", FIRST, [(FIRST - 1, "A")])
    second = tape("second", SECOND, [(SPLIT + 1, "B")])
    cold = {}
    for name, path in ("first", first), ("second", second):
        cold[name] = root / ("cold-" + name)
        subprocess.run([exe, rom, path, cold[name], "--control", "--spread"], check=True,
                       stdout=subprocess.DEVNULL, timeout=75)
    pin = recording.sha((cold["second"] / "ledger.txt").read_bytes())

    def family(name, *args, frame=SPLIT, child=second, donor=first, more="", failure=None):
        folder = root / ("family-" + name)
        folder.mkdir()
        listing = folder / "list"
        listing.write_text(f"first - 0 {donor}\nsecond first {frame} {child}\n{more}",
                           encoding="utf-8", newline="\n")
        result = subprocess.run([exe, rom, listing, folder, "--family", "--control", "--spread", *args],
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=75)
        text = result.stdout
        if failure is None:
            require(result.returncode == 0 and all(f"{n}: verified " in text for n in cold), text)
        else:
            require(result.returncode == 1 and "second: verified " not in text
                    and any(line.startswith("Verification stopped: ") and failure in line
                            for line in text.splitlines()), f"Missed {name}: {text}")
        return folder, text

    def refused(expected, task, *args):
        try:
            task(*args)
        except ValueError as error:
            require(expected in str(error), f"Refused for another reason: {error}")
        else:
            raise ValueError(f"Accepted: {expected}")

    def accepted(folder):
        route_matrix.history(folder / "second", "second", SECOND, pin, 0)
        require(route_matrix.lineage(folder, "second", SECOND) == SECOND - SPLIT, "Rows executed")

    # Every refusal is tried on the same proved frame, then the clean handoff.
    probes = {"pending": "cartridge save pending", "edges": "edges", "retirements": "retirements",
              "transfers": "transfers", "interrupts": "interrupts", "destinations": "destinations",
              "selectors": "selector values", "choices": "choices", "requests": "requests",
              "publications": "publications"}
    clean, text = family("clean", *(x for name in (*probes, "mode") for x in ("--probe", name)))
    seen = [line for line in text.splitlines() if ": probe " in line]
    require(seen == [*(f"second: probe {name}: Branch second refused: {why}" for name, why in probes.items()),
                     "second: probe mode: Wrong execution mode in lane 2"], f"Missed a handoff fault: {seen}")
    accepted(clean)
    for name, boot in cold.items():
        files = sorted(p.relative_to(boot) for p in boot.rglob("*") if p.is_file())
        copy = clean / name
        require(files == sorted(p.relative_to(copy) for p in copy.rglob("*") if p.is_file())
                and all((boot / f).read_bytes() == (copy / f).read_bytes()
                        for f in files if f.name != "lineage.txt"), f"{name}: branched route changed")

    # The store image needs a starting cartridge that is not blank.
    erased = root / "zeros.sav"
    erased.write_bytes(zeros)
    zero = dict(donor=tape("first-zeros", FIRST, [(FIRST - 1, "A")], zeros),
                child=tape("second-zeros", SECOND, [(SPLIT + 1, "B")], zeros))
    _, text = family("image", "--initial", erased, "--probe", "image", **zero)
    require("second: probe image: Branch second refused: store image" in text, f"Missed image: {text}")
    require("second: from first after frame" in text, "Clean handoff missing after the image probe")

    # Both recordings are valid here. Only the listed frame or cartridge is wrong.
    other = tape("other", SECOND, [(30, "B")])
    same = tape("same", SECOND, [])
    for name, frame, child, why in (
            ("early", SPLIT - 1, second, f"frame {SPLIT-1} listed, {SPLIT} shared"),
            ("late", SPLIT + 1, second, f"frame {SPLIT+1} listed, {SPLIT} shared"),
            ("other", SPLIT, other, f"frame {SPLIT} listed, 29 shared"),
            ("end", SECOND, same, f"frame {SECOND} listed, {SECOND-1} shared"),
            ("cartridge", SPLIT, zero["child"], "Recording identity, timing, line ending or input mismatch")):
        folder, _ = family(name, frame=frame, child=child, failure=why)
        require(not (folder / "first").exists(), "A refused list opened a save store")

    # A failed donor must stop a branch that has not started.
    broken = "field after instruction ram"
    folder, text = family("donor", "--fault", "donor", failure=broken)
    require(f": first: frame {SPLIT} " in text and not (folder / "second").exists(),
            "Branched from a failed frame")
    folder, text = family("donor-late", "--fault", "donor-late", "--jobs", "1", failure=broken)
    require(f": first: frame {SPLIT+1} " in text and "second: from first" in text
            and "second: started" not in text, "Started a branch of a failed donor")
    # Two workers: `second` runs and `third` waits while the donor fails slowly.
    _, text = family("slow-stop", "--fault", "slow-stop", "--jobs", "2",
                     more=f"third first {SPLIT} {second}\n", failure=broken)
    halted = "A route failed. No other route starts."
    require("third: from first" in text and "third: started" not in text and halted in text,
            "Started a route after a failure")
    # A copy that cannot open its history must stop the others just as early.
    _, text = family("reopen", "--fault", "reopen", failure="Verification stopped: second: ")
    require(halted in text and "second: started" in text, "Late stop of a copy that never ran")
    for name, why in (("proof", "Branch second refused: outdated frame proof"),
                      ("boundary", "Branch second refused: frame proof differs from its row"),
                      ("total", "second: Event total differs from the ledger"),
                      ("prior", "second: Event total differs from the ledger"),
                      ("drift", "second: Event total differs from the ledger")):
        _, text = family(name, "--fault", name, failure=why)
        require(("second: checked" in text) == (name == "drift"), f"{name}: found at another point")
    for name, why in (("samples", "field sample index"), ("ram-one", "field before pad ram"),
                      ("processor", "Truncated continuation or changed checkpoint call"),
                      ("drums", "Changed drum checkpoint"),
                      # A blank cartridge cannot have been published.
                      ("publications-late", "!entry->pf->writes")):
        _, text = family(name, "--fault", name, failure=why)
        require("second: started" in text, f"Missed {name}: {text}")

    # These agree in all three lanes. Only outside evidence can find them.
    for name in ("ram-all", "row"):
        folder, _ = family(name, "--fault", name)
        refused("differs from the pinned complete boot", route_matrix.history,
                folder / "second", "second", SECOND, pin, 0)
    refused("inherited rows differ", route_matrix.lineage, folder, "second", SECOND)
    refused("save publications", route_matrix.history, clean / "second", "second", SECOND, pin, 1)
    print("Branched routes match complete boots and every handoff fault was refused")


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
        handoffs = Path(work) / "handoffs"
        handoffs.mkdir()
        branches(Path(sys.argv[1]), Path(sys.argv[2]), handoffs)
