"""Isolated D checks. Keep the input stream and live audio outside the worktree."""
import argparse
import hashlib
import os
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time

from audio import compare

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from evidence import SourceClock, EVENT, require  # noqa: E402


def epochs(path, name):
    expected = json.loads((ROOT / "tools/reference-hashes.json").read_text())[name]["b"]["events"]
    sha = hashlib.sha256()
    clock = SourceClock()
    marker = struct.pack("<I", ord("J"))
    result = []
    with path.open("rb") as stream:
        while block := stream.read(1 << 20):
            require(len(block) % EVENT.size == 0, "Truncated event stream")
            sha.update(block)
            i = block.find(marker)
            while i != -1:
                if i % EVENT.size == 8:
                    event = EVENT.unpack_from(block, i - 8)
                    clock.adjust(event)
                    result.append(event[0])
                i = block.find(marker, i + 1)
    require(sha.hexdigest() == expected, "Unexpected event stream")
    return result


def run_streamed(live_exe, offline_exe, render_exe, rom, case, captures, out, marker):
    points = epochs(captures / (case + "-b") / "events.raw", case)
    print(case, "reference counter adjustments", points, flush=True)
    rec = ROOT / "recordings" / (case + ".rec")
    inputs_path = out / "chip.inputs"
    pcm_path = out / "mix.pcm"
    require(not marker.exists(), "Stale audio completion marker")
    live = subprocess.Popen([live_exe, rom, rec, out], stdin=subprocess.PIPE)
    offline = render = None
    try:
        assert live.stdin is not None
        live.stdin.write((" ".join(map(str, points))).encode("ascii"))
        live.stdin.close()
        while not (inputs_path.exists() and pcm_path.exists()):
            if live.poll() is not None:
                break
            time.sleep(0.005)
        if live.poll() is not None:
            if live.returncode != 0:
                raise subprocess.CalledProcessError(live.returncode, live.args)
            compare(offline_exe, render_exe, inputs_path, pcm_path)
            return
        offline = subprocess.Popen([offline_exe, inputs_path, "--follow", marker], stdout=subprocess.PIPE)
        render = subprocess.Popen(
            [render_exe, inputs_path, pcm_path, "--follow", marker],
            stdin=offline.stdout,
            stdout=subprocess.PIPE,
            text=True,
        )
        assert offline.stdout is not None
        offline.stdout.close()
        while live.poll() is None:
            if offline.poll() is not None and offline.returncode != 0:
                raise RuntimeError(f"Offline renderer failed with exit code {offline.returncode}")
            if render.poll() is not None and render.returncode != 0:
                raise RuntimeError(f"Render sound failed with exit code {render.returncode}")
            time.sleep(0.025)
        if live.returncode != 0:
            raise subprocess.CalledProcessError(live.returncode, live.args)
        marker.touch(exist_ok=False)
        render_out, _ = render.communicate(timeout=2400)
        offline_rc = offline.wait(timeout=2400)
        if render.returncode != 0:
            raise subprocess.CalledProcessError(render.returncode, render.args)
        if offline_rc != 0:
            raise RuntimeError(f"Offline renderer failed with exit code {offline_rc}")
        sys.stdout.write(render_out)
        sys.stdout.flush()
    except BaseException:
        for proc in (live, offline, render):
            if proc is not None and proc.poll() is None:
                proc.terminate()
        for proc in (live, offline, render):
            if proc is not None:
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
        raise


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("case", choices=["opening", "battle"])
    parser.add_argument("rom")
    parser.add_argument("captures", type=Path)
    parser.add_argument("live")
    parser.add_argument("offline")
    parser.add_argument("render")
    a = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        keep = os.environ.get("PSII_TEST_OUTPUT")
        out = Path(keep) / a.case if keep else Path(directory) / "signals"
        require(not out.resolve().is_relative_to(ROOT), "Keep captured sound outside Git")
        run_streamed(a.live, a.offline, a.render, a.rom, a.case, a.captures, out, Path(directory) / "producer.done")
