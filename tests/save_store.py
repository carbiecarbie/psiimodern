"""All disk faults, including forced process exits, occur under a unique temp root."""
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as folder:
    subprocess.run([sys.argv[1], Path(folder) / "faults"], check=True)
    for stage in range(4):
        root = Path(folder) / str(stage)
        subprocess.run([sys.argv[1], root, "4"], check=True)
        child = subprocess.run([sys.argv[1], root, str(stage)])
        if child.returncode != 20:
            raise RuntimeError("Expected a forced exit at the selected save stage")
        subprocess.run([sys.argv[1], root, "6" if stage == 3 else "5"], check=True)
        paired = Path(folder) / f"maps-{stage}"
        subprocess.run([sys.argv[1], paired, "7"], check=True)
        child = subprocess.run([sys.argv[1], paired, str(10 + stage)])
        if child.returncode != 20:
            raise RuntimeError("Missing forced exit during paired publication")
        subprocess.run([sys.argv[1], paired, "9" if stage == 3 else "8"], check=True)
