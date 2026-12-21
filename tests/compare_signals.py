"""Keep the independent signal source in a separate process."""
import subprocess
import sys

reference = subprocess.run([sys.argv[1], *sys.argv[3:]], stdout=subprocess.PIPE, check=True)
if not reference.stdout:
    raise RuntimeError("Independent probe returned no data")
subprocess.run([sys.argv[2], *sys.argv[3:]], input=reference.stdout, check=True)
