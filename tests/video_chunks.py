"""Drive isolated local transfers from the controls behind GPGX's first DMA chunks."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from evidence import records, require  # noqa: E402


def first_transactions(path, name):
    pins = Path(__file__).resolve().parents[1] / "tools" / "reference-hashes.json"
    expected = json.loads(pins.read_text())[name]["h"]["events"]
    with path.open("rb") as f:
        require(hashlib.file_digest(f, "sha256").hexdigest() == expected, "Wrong GPGX events")
    state = [0]*24
    pending = False
    target = None
    done = set()
    transfers = []
    for tick, kind, pc, a, b, c, d in records(path):
        if kind == 87 and a in (0xc00004, 0xc00006):
            for word in ([c >> 16, c & 65535] if b == 4 else [c]):
                if pending:
                    pending = False
                    if word & 128 and state[1] & 16:
                        target = (cmd, word, state.copy())
                elif word >> 14 == 2:
                    if (word >> 8 & 31) < 24:
                        state[word >> 8 & 31] = word & 255
                else:
                    cmd = word
                    pending = True
        if kind == 68:
            if target:
                low, high, regs = target
                mode = a & 255
                count = (regs[19] | regs[20] << 8) or 65536
                require(mode in (0, 1, 2) and mode not in done, "Unexpected transfer")
                require(regs[15] == (1 if mode == 2 else 2), "Unexpected increment")
                out = [mode, low, high, *regs[19:24], b, c]
                source, dest = c, b
                target = None
            require((a & 255) == mode and (mode == 2 or source == c), "Chunk source")
            require(dest == b and 0 < a >> 8 <= count, "Chunk destination or length")
            count -= a >> 8
            dest = (dest + (a >> 8)*regs[15]) & 65535
            if count == 0:
                done.add(mode)
                transfers.append([*out, dest])
                if len(done) == 3:
                    return transfers
    raise ValueError("Missing transfers")


if __name__ == "__main__":
    transfers = first_transactions(Path(sys.argv[1]), sys.argv[2])
    stream = "".join(" ".join(map(str, row)) + "\n" for row in transfers)
    subprocess.run([sys.argv[3], "--chunks"], input=stream, text=True, check=True)
