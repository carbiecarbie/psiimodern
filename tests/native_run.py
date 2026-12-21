"""Compare the two separately linked boards at every frame, including the step across the latch."""
from pathlib import Path
import subprocess
import sys
import hashlib
import tempfile

nm, native, reference, rev, first, history, verifier = map(Path, sys.argv[1:])
for binary in (native, history, reference):
    symbols = subprocess.check_output([nm, '-C', binary])
    if (b'psii::NativeMain::' in symbols) != (binary != reference):
        raise ValueError('Missing or unexpected player path')
    for name in (b'psii::MainCpu::', b'moira::Moira::', b'psii::SoundCpu::'):
        if (name in symbols) != (binary == reference):
            raise ValueError(f'Wrong core ownership for {name}')
for image, label in ((rev, 'Rev A'), (first, 'First')):
    for mode in ('reset', 'worker', 'worker-reset'):
        def run(binary):
            return subprocess.check_output([binary, image, mode]).splitlines()
        a, b = run(reference), run(native)
        if len(a) != 180 or len(b) != 180:
            raise ValueError('Incomplete native board comparison')
        for index, (expected, actual) in enumerate(zip(a, b), 1):
            if expected != actual or int(actual.split()[0]) != index:
                raise ValueError(f'{label} {mode} frame {index}: {expected!r} vs {actual!r}')
        print(label, mode, b[-1].decode(), flush=True)

    # A bounded control for the companion used after each connected boot.
    # No campaign input or campaign output path is involved.
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        source = Path(__file__).resolve().parents[1]/'recordings/battle.rec'
        header = source.read_text().splitlines()[:5]
        header[0] = 'psiimodern-input 1'
        header.append('options normal 1 1')
        header[1] = 'rom '+hashlib.sha1(image.read_bytes()).hexdigest()
        tape = root/'short.rec'
        tape.write_bytes(('\n'.join(header+['pad 10 S','pad 13 -','end 24'])+'\n').encode('ascii'))
        run_dir = root/'reference'
        subprocess.run([verifier, image, tape, run_dir], check=True)
        ledger = run_dir/'ledger.txt'
        command = [history, image, tape, ledger]
        subprocess.run([*command, root/'player'], check=True)
        lines = ledger.read_bytes().splitlines(keepends=True)
        digest = lines[11].split()[19]
        lines[11] = lines[11].replace(digest, b'0'*64)
        ledger.write_bytes(b''.join(lines))
        failure = subprocess.run([*command, root/'changed'], stderr=subprocess.PIPE)
        if failure.returncode == 0 or b'Native frame mismatch at 12' not in failure.stderr:
            raise ValueError('Missed changed native history digest')
