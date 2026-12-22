"""Prepare the pinned external inputs for the component trials. Offline by default."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import time
from urllib.parse import quote
from urllib.request import urlopen


def fetch(url, size):
    for attempt in range(3):
        try:
            with urlopen(url, timeout=45) as response:
                return response.read(size + 1)
        except OSError:
            if attempt == 2:
                raise
            time.sleep(2 ** attempt)


def prepare(root, name, pin, download):
    folder = root / name
    source, rev = pin['source'], pin['revision']

    # Before any worker starts. While another one creates the same folder,
    # Windows can resolve a good path to its \\?\ form, outside the root.
    for rel in pin['files']:
        if not (folder / rel).resolve().is_relative_to(root):
            raise ValueError(f"Unexpected input path: {rel}")

    def check(item):
        rel, (digest, size) = item
        dst = folder / rel
        existing = dst.is_file()
        if existing:
            data = dst.read_bytes()
        elif download:
            data = fetch(f'https://raw.githubusercontent.com/{source}/{rev}/{quote(rel)}', size)
        else:
            raise FileNotFoundError(dst)
        if len(data) != size or hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f'Input mismatch: {dst}')
        if not existing:
            dst.parent.mkdir(exist_ok=True, parents=True)
            with dst.open('xb') as stream:
                stream.write(data)
        git = hashlib.sha1(b'blob ' + str(size).encode() + b'\0' + data).hexdigest()
        return dict(path=rel, sha256=digest, bytes=size, git=git)

    with ThreadPoolExecutor(6) as pool:
        files = list(pool.map(check, pin['files'].items()))
    manifest = root / (name + '.json')
    body = (json.dumps(dict(source=source, revision=rev, files=files), indent=2)+'\n').encode()
    if hashlib.sha256(body).hexdigest() != pin['manifest']:
        raise ValueError(f'Inconsistent catalog for {name}')
    if not manifest.exists() and download:
        with manifest.open('xb') as stream:
            stream.write(body)
    if manifest.read_bytes() != body:
        raise ValueError(f'Modified manifest: {name}')
    print(f"{name} {rev} {len(files)} files, {sum(i['bytes'] for i in files)} bytes")


def main():
    pins = json.loads(Path(__file__).with_suffix('.json').read_text(encoding='ascii'))
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('directory', type=Path)
    ap.add_argument('--download', action='store_true', help='Fetch missing files only')
    ap.add_argument('--only', choices=pins.keys(), nargs='+')
    args = ap.parse_args()
    root = args.directory.resolve()
    if any((ancestor/'.git').exists() for ancestor in (root,*root.parents)):
        raise ValueError('Keep third-party inputs outside Git')
    for name in args.only or pins:
        prepare(root, name, pins[name], args.download)


if __name__ == '__main__':
    main()
