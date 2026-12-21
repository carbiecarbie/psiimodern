"""Build and verify both Windows configurations in new directories outside Git."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import datetime
import json
import os
from pathlib import Path
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_suite as suite

ROOT = suite.ROOT
COMMON = ("PSII_INPUTS", "PSII_BLAST", "Python3_EXECUTABLE")
LOCAL = ("PSII_ROM", "PSII_FIRST", "PSII_SHORT", "PSII_CAPTURES",
         "PSII_M4_TAPE", "PSII_M4_SAVE", "PSII_M4_HISTORY")
JOBS = (("ci", "ci-final", "ci-tests"), ("local", "final", "suite"))


def sources():
    """Build sources and checked inputs, including the gameplay census."""
    names = ["CMakeLists.txt", "docs/coverage.md", "src", "tests", "tools", "cmake", "recordings"]
    return {path.relative_to(ROOT).as_posix(): suite.sha(path)
            for folder in (ROOT / name for name in names)
            for path in ([folder] if folder.is_file() else folder.rglob("*"))
            if path.is_file() and "__pycache__" not in path.parts}


def read(path):
    return json.loads(path.read_bytes())


def save(path, data):
    with path.open("x", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, indent=2, sort_keys=True)
        f.write("\n")


def paths(config):
    suite.require(suite.outside_git(config), "Keep the input configuration outside Git")
    settings = read(config)
    suite.require(isinstance(settings, dict), "Expected an object of input paths")
    settings.setdefault("Python3_EXECUTABLE", sys.executable)
    suite.require(settings.keys() == set(COMMON + LOCAL), "Supply only the documented input paths")
    result = {}
    for name, value in settings.items():
        suite.require(isinstance(value, str) and Path(value).is_absolute(), f"Use an absolute path for {name}")
        path = Path(value).resolve(strict=True)
        directory = name in ("PSII_INPUTS", "PSII_BLAST", "PSII_CAPTURES", "PSII_SHORT")
        suite.require(path.is_dir() if directory else path.is_file(), f"Invalid {name}")
        suite.require(suite.outside_git(path), f"Keep {name} outside Git")
        result[name] = path.as_posix()
    return result


def options(mode, inputs, native):
    flags = "-O2 -g" if mode == "ci" else "-O2 -g0" + (" -march=native" if native else "")
    names = COMMON if mode == "ci" else COMMON + LOCAL
    return ["-DCMAKE_BUILD_TYPE=RelWithDebInfo",
            *(f"-D{key}={inputs[key]}" for key in names),
            *(f"-DCMAKE_{lang}_FLAGS_RELWITHDEBINFO={flags}" for lang in ("CXX", "C"))]


def verify(folder):
    """Read-only recheck for a later packaging step. Never issues a new pass."""
    both = read(folder / "both.json")
    check_pair(folder, both)
    return both


def check_pair(folder, both):
    before = folder / "before.json"
    suite.require(suite.sha(before) == both["before"] and read(before)["source"] == sources(),
                  "The verified source set has changed")
    for mode, build, out in JOBS:
        suite.require(suite.sha(folder / out / "passed.json") == both[mode], f"Changed {mode} receipt")
        suite.recheck(folder / build, folder / out, mode)
        for tag in (build + "-config", build + "-build", build + "-ninja", out):
            log = folder / "logs"
            info = read(log / (tag + ".json"))
            suite.require(info["rc"] == 0 and info["seconds"] == both["stages"][tag]
                          and info["output"] == suite.sha(log / (tag + ".log"))
                          and suite.sha(log / (tag + ".json")) == both["records"][tag],
                          f"Changed stage record for {tag}")


def execute(args):
    start = time.monotonic()
    folder = args.output.resolve()
    suite.require(not folder.exists() and suite.outside_git(folder), "Use a new run folder outside Git")
    inputs = paths(args.config)
    folder.mkdir()
    logs = folder / "logs"
    logs.mkdir()
    baseline = sources()
    save(folder / "before.json", dict(source=baseline, paths=inputs, native=args.native))
    both = {"before": suite.sha(folder / "before.json"), "stages": {}, "records": {}}

    def measure(tag, command=None, run=None, cwd=folder):
        path = logs / (tag + ".log")
        begin = time.monotonic()
        info = dict(started=datetime.datetime.now().astimezone().isoformat(),
                    offset=round(begin-start, 3))
        if command:
            info["cmd"] = list(map(str, command))
            info["cwd"] = str(cwd)
        else:
            info["jobs"] = run.jobs
        print(f"Starting {tag} ({path})", flush=True)
        try:
            with path.open("xb") as log:
                if command:
                    subprocess.run(command, cwd=cwd, stdout=log, stderr=subprocess.STDOUT, check=True)
                else:
                    suite.run(run, log=log)
            info["rc"] = 0
        except Exception as error:
            info["rc"] = error.returncode if isinstance(error, subprocess.CalledProcessError) else -1
            info["error"] = f"{type(error).__name__}: {error}"
            raise
        finally:
            info["seconds"] = round(time.monotonic()-begin, 3)
            if path.is_file():
                info["output"] = suite.sha(path)
            save(logs / (tag + ".json"), info)
        print(f"{tag} {info['seconds']:.3f} s", flush=True)
        return path

    def compile_tree(job, workers):
        mode, name, out = job
        build, work = folder / name, folder / out
        suite.require(not build.exists() and not work.exists(), f"Reused {mode} destination")
        measure(name + "-config", ["cmake", "-S", ROOT, "-B", build, "-G", "Ninja",
                                    *options(mode, inputs, args.native)])
        measure(name + "-build", ["cmake", "--build", build, "-j", str(workers)])
        dry = measure(name + "-ninja", ["ninja", "-n"], cwd=build)
        suite.require(dry.read_text(errors="replace").strip() == "ninja: no work to do.",
                      "Unexpected Ninja dry run. Inspect " + str(dry))
        suite.require(sources() == baseline, "Source changed during the build")

    def test_tree(job):
        mode, name, out = job
        build, work = folder / name, folder / out
        measure(out, run=argparse.Namespace(mode=mode, build=build, output=work,
                                            jobs=2 if mode == "ci" else args.jobs))
        info = suite.recheck(build, work, mode)
        suite.require(sources() == baseline, "Source changed during the tests")
        both[mode] = suite.sha(work / "passed.json")
        for tag in (name + "-config", name + "-build", name + "-ninja", out):
            stage = logs / (tag + ".json")
            both["stages"][tag] = read(stage)["seconds"]
            both["records"][tag] = suite.sha(stage)
        print(f"{mode} verified {info['passed']} tests and {len(info['binaries'])} binaries", flush=True)

    # Compile independently inside one session lock. The cartridge-free
    # run can start while the local build finishes. Never overlap suites.
    ci, local = JOBS
    if args.build_jobs == 1:
        compile_tree(ci, 1)
        test_tree(ci)
        compile_tree(local, 1)
    else:
        # Give the cartridge-free build a head start for its tests.
        # The measured split on the 16-thread host was 10 and 7.
        local_jobs = max(1, round(args.build_jobs * 7 / 17))
        with ThreadPoolExecutor(1) as pool:
            pending = pool.submit(compile_tree, local, local_jobs)
            compile_tree(ci, args.build_jobs - local_jobs)
            test_tree(ci)
            pending.result()
    test_tree(local)

    # The first result may be minutes old by now. Verify that both
    # trees and their receipts still match before recording the pair.
    check_pair(folder, both)
    both["seconds"] = round(time.monotonic()-start, 3)
    save(folder / "both.json", both)
    return both


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="New private run directory")
    parser.add_argument("--config", type=Path, help="JSON file of absolute input paths")
    parser.add_argument("--native", action="store_true", help="Local build for this CPU only")
    parser.add_argument("--build-jobs", default=min(16, os.cpu_count() or 1), type=int,
                        choices=range(1, 33), help="Total compiler jobs shared by the two configurations")
    parser.add_argument("--jobs", default=min(16, os.cpu_count() or 1), type=int, choices=range(1, 17))
    parser.add_argument("--recheck", action="store_true", help="Verify existing receipts without building")
    args = parser.parse_args()
    if args.recheck:
        if args.config or args.native:
            parser.error("Rechecking uses the identities in the original run")
        both = verify(args.output)
        print("Rechecked existing build identities and results")
    else:
        if not args.config:
            parser.error("Supply --config for fresh builds")
        with suite.exclusive():
            both = execute(args)
    print(f"Both builds and suites took {both['seconds']:.3f} s")


if __name__ == "__main__":
    main()
