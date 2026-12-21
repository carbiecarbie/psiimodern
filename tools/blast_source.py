"""Extract a clean set of chip sources from the already pinned release archive."""
import hashlib
from pathlib import Path, PurePosixPath
import sys
import tarfile

DIGEST = "b59b5c2b776b2335380d1954770a1ddcdc29df08e3829b64b2fee9acb03d36dd"
ROOT = "blastem-2b2a182f4522"
FILES = {"vdp.c", "psg.c", "ym2612.c", "ym_common.c", "COPYING"}


def extract(archive, target):
    if target.resolve().is_relative_to(Path(__file__).resolve().parent.parent):
        raise ValueError("Keep upstream sources outside the checkout")
    with archive.open("rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != DIGEST:
            raise ValueError("Unexpected BlastEm archive")
        f.seek(0)
        with tarfile.open(fileobj=f, mode="r:gz") as source:
            for entry in source:
                if not entry.isfile():
                    continue
                rel = PurePosixPath(entry.name).relative_to(ROOT)
                if rel.suffix != ".h" and str(rel) not in FILES:
                    continue
                if ".." in rel.parts or not (target / rel).resolve().is_relative_to(target.resolve()):
                    raise ValueError("Invalid source path")
                path = target / rel
                path.parent.mkdir(parents=True, exist_ok=True)
                data = source.extractfile(entry).read()
                if path.exists():
                    if path.read_bytes() != data:
                        raise ValueError(f"Modified source {rel}")
                else:
                    with path.open("xb") as result:
                        result.write(data)
    for file in FILES:
        if not (target / file).is_file():
            raise ValueError(f"Missing {file}")


if __name__ == "__main__":
    extract(Path(sys.argv[1]), Path(sys.argv[2]))
