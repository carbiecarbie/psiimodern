"""Run the input and settings checks using disposable profiles only."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def controls(exe, root):
    save = root / "psii.sav"
    save.write_bytes(bytes(range(256))*32)
    before = save.read_bytes()
    for mode, expected in [("keys", b"normal 1 2"), ("restart", b"normal 1 1")]:
        subprocess.run([exe, root, mode], check=True)
        if (root / "options.txt").read_bytes() != b"psiimodern-options 1\n"+expected+b"\n":
            raise ValueError(f"Wrong selection after {mode}")
        if save.read_bytes() != before or list(root.glob("options.tmp-*")):
            raise ValueError("Preferences changed a save or left a temporary file")


def manifests(exe, rev_a, first, control, root):
    preferences = b"psiimodern-options 1\noff 4 2\n"
    zero_bytes = bytes(8192)
    zero = hashlib.sha256(zero_bytes).hexdigest()
    blank = hashlib.sha256(b"\xff"*8192).hexdigest()
    rev = "0711080e968490a6b8c5fafbb9db3e62ba597231"
    old = "fcd032ded2235171f51db316ad1b7688fbbdafe4"
    original = (Path(__file__).resolve().parents[1] / "recordings/battle.rec").read_bytes()
    battle_body = original.split(b"power 0\n", 1)[1]

    def check_release(rom, other, identity):
        app_root = root / f"app-{identity}"
        profile = app_root / "PSIIModern/shared"
        profile.mkdir(parents=True)
        prefs = profile / "options.txt"
        prefs.write_bytes(preferences)
        original_time = prefs.stat().st_mtime_ns
        env = dict(os.environ, APPDATA=str(app_root))
        source = root / f"{identity}.input"
        save = root / f"{identity}-start.sav"
        save.write_bytes(zero_bytes)

        def run(target, text, *extra, error=None):
            source.write_bytes(text.encode("ascii"))
            result = subprocess.run([exe, "--headless", target, source, *extra], env=env, text=True,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
            if error:
                if result.returncode != 1 or error not in result.stdout:
                    raise ValueError(f"Wrong rejection: {result.stdout}")
            elif result.returncode or "3 frames," not in result.stdout:
                raise ValueError(f"Replay failed: {result.stdout}")
            if (list(profile.iterdir()) != [prefs] or prefs.read_bytes() != preferences
                    or prefs.stat().st_mtime_ns != original_time):
                raise ValueError("Replay touched the player's profile")

        body = f"rom {identity}\ncart {blank}\ntiming ntsc-v1\npower 0\n"
        rows = "options normal 1 1\npad 0 S\npad 1 -\nset 1 half 2 4\nend 3\n"
        inputs = "psiimodern-input 1\n"+body+rows
        run(rom, inputs)
        session = root / identity
        session.mkdir()
        primary, backup = session / "psii.sav", session / "psii.sav.bak"
        primary.write_bytes(b"bad")
        backup.write_bytes(zero_bytes)
        tape = session / "battle.input"
        tape.write_bytes(("psiimodern-input 1\n"+body+"options normal 1 1\n").encode("ascii") + battle_body)
        subprocess.run([control, session, rom, tape], env=dict(env, PSII_OTHER_RELEASE=str(other)),
                       check=True, timeout=260)
        if (primary.read_bytes() != b"bad" or backup.read_bytes() != zero_bytes
                or list(session.glob("psii.sav.damaged-*"))):
            raise ValueError("Launcher opened or changed saves")
        run(other, inputs, error="Recording identity")
        run(rom, inputs.replace("half", "invalid"), error="Recording identity")
        run(rom, inputs, "--initial", save, error="Recording identity")
        run(rom, inputs.replace(blank, zero), "--initial", save)
        run(rom, "psiimodern-recording 1\n"+body+"end 3\n",
            error=None if rom == rev_a else "Recording identity")
        if save.read_bytes() != zero_bytes:
            raise ValueError("Replay modified the source cartridge")
        if rom == first:
            save.write_bytes(bytes(8191))
            run(first, inputs, "--initial", save, error="8192-byte")

    with ThreadPoolExecutor(max_workers=2) as pool:
        tasks = [pool.submit(check_release, rom, other, identity)
                 for rom, other, identity in [(rev_a, first, rev), (first, rev_a, old)]]
        for task in tasks:
            task.result()
    print("Both release identities, private replay and profile isolation verified")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        if len(sys.argv) == 2:
            controls(Path(sys.argv[1]), Path(folder))
        else:
            manifests(*map(Path, sys.argv[1:]), Path(folder))
