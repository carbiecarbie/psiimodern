"""Exercise real calls and retries on four independent machines in both schedulers."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from drum_observer import cold, coverage


def run(root, program, rev, first):
    root.mkdir()
    with ThreadPoolExecutor(4) as pool:
        jobs = []
        for name, cart in (("Rev A", rev), ("First", first)):
            coverage.read_rom(cart, name)
            path = root/name
            path.mkdir()
            tape = cold(path, name, 512)
            for mode in ('single', 'worker', 'failure'):
                jobs.append(pool.submit(subprocess.run, [program, cart, tape, path/mode, mode], check=True))
        for job in jobs:
            job.result()


if __name__ == '__main__':
    args = list(map(Path, sys.argv[1:]))
    if out := os.getenv('PSII_TEST_OUTPUT'):
        run(Path(out)/'drum-paths', *args)
    else:
        with tempfile.TemporaryDirectory() as d:
            run(Path(d)/'drum-paths', *args)
