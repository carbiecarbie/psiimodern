"""Run the Rev A cartridge controls against isolated Windows save profiles."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import recording  # noqa: E402
from checks import corrupt  # noqa: E402

COLD = "97b4b7b391caa166a94937c651e30c8c550763c805addb10866074d3a3f77568"
OCCUPIED = "06b4588893b6db1ed91d5dbcce1affed12af781e2a5e192784fa8f1f470eb50f"


def buttons(case, initial):
    raw = (ROOT / "recordings" / (case + ".rec")).read_bytes()
    return b"".join(recording.expand(*recording.parse(raw, initial)))


def run(exe, rom, root, name, save=None, *, blank_buttons=None):
    if name in ("save-revised", "cancel"):
        if save is not None or not blank_buttons:
            raise ValueError("The save and cancel controls need an empty cartridge")
        presses = blank_buttons
    else:
        presses = buttons(name, save if save is not None else recording.BLANK)
    profile = root / name
    profile.mkdir()
    path = profile / "psii.sav"
    if save is not None:
        path.write_bytes(save)
    pad = root / (name + ".buttons")
    pad.write_bytes(presses)
    subprocess.run([exe, name, rom, profile, pad], check=True)
    actual = path.read_bytes()
    expected = COLD if name in ("cold1", "cold2", "cancel") else OCCUPIED
    if len(actual) != 8192 or recording.sha(actual) != expected:
        raise ValueError(f"{name} disk image differs from the qualified references")
    if name == "save-revised" and recording.sha((profile / "psii.sav.bak").read_bytes()) != COLD:
        raise ValueError("Wrong pre-save backup")
    return actual


def controls(exe, rom, root):
    def cold():
        empty = run(exe, rom, root, "cold1")
        run(exe, rom, root, "cold2", empty)

    # Save and cancel use the same immutable recording from a blank
    # cartridge. Keep separate files, processes and disk profiles.
    presses = buttons("save-revised", recording.BLANK)
    with ThreadPoolExecutor(3) as pool:
        first = pool.submit(cold)
        cancel = pool.submit(run, exe, rom, root, "cancel", blank_buttons=presses)
        saved = run(exe, rom, root, "save-revised", blank_buttons=presses)
        futures = [pool.submit(run, exe, rom, root, name, initial)
                   for name, initial in (("load", saved), ("primary", corrupt(saved, False)),
                                         ("mirror", corrupt(saved, True)))]
        for future in (first, cancel, *futures):
            future.result()


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("exe")
    p.add_argument("rom")
    args = p.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        controls(args.exe, args.rom, Path(folder))
