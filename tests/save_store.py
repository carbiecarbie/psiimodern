"""All disk faults, including forced process exits, occur under a unique temp root."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

TOOL = sys.argv[1]


def run(*args, codes=(0,)):
    child = subprocess.run([TOOL, *map(str, args)], stdout=subprocess.PIPE, text=True, timeout=120)
    if child.returncode not in codes:
        raise RuntimeError(f"Unexpected exit {child.returncode} from {args[1:]}\n{child.stdout}")
    return child


def expected(scene):
    """Every change to the disk, in order. A missing flush would otherwise only shorten the list."""
    posix = sys.platform != "win32"
    confirm = ["confirm"] if posix else []

    def new(name, parts=1):
        return [f"create {name}", *[f"write {name}"] * parts, f"flush {name}", f"close {name}"]

    def placed(name):
        return [f"replace {name}", f"replaced {name}", *confirm]

    def record(name, temporary=None):
        return new(temporary or f"{name}.tmp") + placed(name)

    def save(name, maps):
        # The map record names both possible owners before the save changes and one after.
        return new(f"{name}.tmp", 2) + record(maps) + placed(name) + record(maps)

    main = save("psii.sav", "maps.dat")
    damaged = "psii.sav.damaged-1"
    copied = ["copy " + damaged] + (new(f"{damaged}.part", 2) + placed(damaged) if posix else [])
    return {"save": save("psii.sav.bak", "maps.bak") + main, "first": main, "recovery": copied + main,
            "settings": record("launcher.txt", "launcher.tmp"), "maps": record("maps.dat")}[scene]


def cuts(folder, scene):
    """End the process at each step that changes the disk, then open what is left."""
    base = folder / f"cut-{scene}-base"
    run(base, "prepare", scene)

    def attempt(step):
        root = folder / f"cut-{scene}-{step}"
        shutil.copytree(base, root)
        child = run(root, "cut", scene, step, codes=(0,) if not step else (20, 21, 22, 23))
        if not step:
            return child.stdout.splitlines()
        run(root, "verify", scene, child.returncode)
        return child.returncode

    trace = attempt(0)
    if trace != expected(scene):
        raise RuntimeError(f"Unexpected steps in {scene}:\n" + "\n".join(trace))
    total = len(trace)
    with ThreadPoolExecutor(4) as pool:
        states = list(pool.map(attempt, range(1, total + 1)))
    if states != sorted(states, key=lambda s: ((s - 20) & 1, s)) or not {20, states[-1]} <= set(states) or states[-1] == 20:
        raise RuntimeError(f"Unexpected order of replacements in {scene}: {states}")
    print(f"{scene}: ended at each of {total} disk steps, {states.count(20)} before any replacement")


with tempfile.TemporaryDirectory() as folder:
    folder = Path(folder)
    print(run(folder / "faults").stdout, end="")
    for stage in range(4):
        root = folder / str(stage)
        run(root, 4)
        run(root, stage, codes=(20,))
        run(root, 6 if stage == 3 else 5)
        paired = folder / f"maps-{stage}"
        run(paired, 7)
        run(paired, 10 + stage, codes=(20,))
        run(paired, 9 if stage == 3 else 8)
    for scene in ("save", "first", "recovery", "settings", "maps"):
        cuts(folder, scene)
    # The lock holds against another process and ends with its owner.
    root = folder / "lock"
    owner = subprocess.Popen([TOOL, root, "hold"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    try:
        if owner.stdout.readline().strip() != "held":
            raise RuntimeError("The first process did not take the profile")
        run(root, "busy", "yes")
    finally:
        owner.kill()
        owner.communicate()
    run(root, "busy", "no")
    print("The profile lock ended with its process")
