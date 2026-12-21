"""Regression check for independently characterized differences, never a parity claim."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import route_matrix
import reference_compare
import status_reads
from evidence import require

EXPECTED = Path(__file__).with_name("reference_cases.json")
SEEDS = {"load": 1988, "mid": 2016, "late": 2044, "transition": 4305, "battle": 4305}


def identity(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def validate(name, case):
    require(set(case["endpoints"]) == {"blastem", "hawk", "local"}
            and all(s["passed"] for s in case["endpoints"].values()), f"{name}: missed endpoint")
    require(set(case["references"]) == {"blastem", "hawk"}, "Both references required")
    for tool, result in case["references"].items():
        b = tool == "blastem"
        prefix = result["table"]
        native = result["native"]
        require(result["saveEqual"] and len(set(result["writeCounts"])) == 1, "Cartridge mismatch")
        require(set(native) == reference_compare.NATIVE | (reference_compare.PRIMARY if b else set()),
                "Incomplete native comparison")
        require(set(result["projections"]) == set("FHTRCIW"), "Incomplete event projections")
        require(native["startup"]["first"] is None and native["startup"]["totals"] == [45, 45],
                "Controlled initial state changed")
        require(prefix["equal"] == (77 if b else 0) and prefix["fields"] == ["tick"],
                f"{name}: first route observation changed")
        # The complete source window includes a CPU read before the first
        # video edge on BlastEm. Retain both raw times and the beam values.
        window = native["sourceWindow"]["first"]
        left, right = window["local"], window["reference"]
        require(left["frame"] == right["frame"] == 0 and left["kind"] == right["kind"], "Initial window")
        if b:
            require(left["kind"] == "R" and left["pc"] == right["pc"] == 0x206
                    and left["address"] == right["address"] == 0xa10001
                    and left["value"] == right["value"] == 0xa0
                    and left["tick"] == 140 and right["tick"] == 168, "I/O sampling point")
        else:
            require(left["kind"] == "F" and left["tick"] == 1786440 and right["tick"] == 1792080,
                    "Initial video interval")
        different = result["byOrdinal"]["entries"].get("seed")
        observed = None if not different else different["first"]["local"]["frame"]
        require(observed == SEEDS.get(name), f"{name}: unexpected seed change against {tool}")
        # Later projections are separate device checks, never a shifted run.
        chip = native["chip"]["first"]
        require(chip["local"]["pc"] == chip["reference"]["pc"] == 0xbaa36
                and chip["local"]["value"] == 128 and chip["reference"]["value"] == 0,
                "First FM status changed")
        if b:
            main = native["main"]["first"]
            require(main["local"]["pc"] == main["reference"]["pc"] == 0x5d30
                    and main["local"]["value"] == 0x28a and main["reference"]["value"] == 0x3c8a,
                    "First VDP status changed")


def qualified(report, expected):
    require(report["version"] == 1 and report["scope"] == "full v2" and report["diverged"],
            "Missing full comparison or changed discrepancy status")
    names = set(route_matrix.routes.NAMES) | set(route_matrix.SHARED)
    cases = report["cases"]
    require(len(names) == 21 and names == set(cases) == set(expected), "Missing or extra comparison case")
    require(sum(c["frames"] for c in cases.values()) == 88600, "Incorrect frame count")
    for name, case in cases.items():
        validate(name, case)
        # This includes both histories' first differences and last matches,
        # every stream hash, all endpoints and each local observation file.
        require(identity(case) == expected[name], f"{name}: comparison changed, investigate the first difference")
    print("All 21 cases reproduced their characterized differences. The emulators do not agree globally.")


def run(args, root):
    local = root / "observations"
    report = root / "external.json"
    command = [sys.executable, "-I", "-S", "-B", Path(reference_compare.__file__),
               "--m1", args.captures.parent, "--short", args.short, "--local", local,
               "--report", report, "--scanner", args.scanner, "--capture", args.exe, args.rom]
    diagnostic = subprocess.run(command)
    require(diagnostic.returncode == 1 and report.is_file(), "Unclassified external comparison outcome")
    qualified(json.loads(report.read_bytes()), json.loads(EXPECTED.read_bytes()))
    status_reads.run(local, args.captures, args.chip, args.render)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("exe", "rom", "short", "captures", "scanner", "chip", "render"):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    keep = os.environ.get("PSII_TEST_OUTPUT")
    if keep:
        dest = Path(keep).resolve() / "references"
        require(route_matrix.routes.private_output(dest), "Use a private test output")
        dest.mkdir()
        run(args, dest)
    else:
        with tempfile.TemporaryDirectory() as folder:
            run(args, Path(folder))
