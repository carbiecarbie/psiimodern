"""Two cold prefixes frozen before the drum rewrite. Keep each ROM's own ledger."""
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import mmap
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import coverage
import recording
from coverage import require

LEDGER = {"Rev A": "7b5c956410e2bf58fbed3d07e10897ff455cbf3510b8d86a73d9a753c0df788f",
          "First": "5cdc0ea2d988203e32921a3b1058af7334205277fde7bc404147606297c5981a"}
DUMP = "f50f1f9d22bd631010580f3f2ad3144d3829564c4d7a97aa96f78ad9604f331e"
ROUTE = "392cec75ea2850908bcae433f89ed506a676d9fde587ebd0751167cebfaf8182"
SAVE = "97b4b7b391caa166a94937c651e30c8c550763c805addb10866074d3a3f77568"


def cold(root, label, length=1800, options='normal 1 1'):
    path = Path(__file__).resolve().parents[1]/'recordings/battle.rec'
    raw = path.read_bytes()
    recording.parse(raw, recording.BLANK)
    fields = raw.decode('ascii').splitlines()
    changes = [s for s in fields[5:] if s.startswith('pad ') and int(s.split()[1]) < length]
    local = root/'cold.input'
    rows = ["psiimodern-input 1", "rom "+coverage.RELEASES[label], *fields[2:5],
            "options "+options, *changes, f"end {length}"]
    local.write_text("\n".join(rows)+"\n", encoding="ascii", newline="\n")
    return local


def observations(path):
    row = struct.Struct('<Q6I').unpack_from
    page = struct.Struct('<H').unpack_from
    frame, offset, event = -1, 8, 0
    window = []
    with path.open('rb') as src, mmap.mmap(src.fileno(), 0, access=mmap.ACCESS_COPY) as data:
        while offset < len(data):
            t, tag, pc, addr, size, value, vector = row(data, offset)
            event += 1
            if tag in (83, 70):
                if tag == 70:
                    frame += 1
                    require(pc == frame, 'Missing frame')
                    if frame == 1762:
                        marker = f"frame {frame} event {event} half tick {t} field PC"

                        def check():
                            header = row(data, offset)[6]
                            live = struct.unpack_from('<I', data, offset+32+4*16)[0]
                            require(header == live == 0xBA844, marker)
                        check()
                        for pos in (offset+28, offset+32+4*16):
                            struct.pack_into('<I', data, pos, 0xBA842)
                            try:
                                check()
                            except ValueError as err:
                                require(str(err) == marker, 'Observer fault location')
                            else:
                                raise ValueError('Stale register went undetected')
                            struct.pack_into('<I', data, pos, 0xBA844)
                            check()
                offset += 32+192
                while page(data, offset)[0] != 65535:
                    offset += 130
                offset += 2
            else:
                offset += 32
                if tag == ord('z') and addr == 0x4000 and (
                        (not window and value & 128) or len(window) == 1):
                    window.append((frame, t, value >> 7))
                elif tag == ord('Z') and addr == 0x4001 and len(window) == 2:
                    window.append((frame, t, 2))
        require(window == [(456, 820144380, 1), (456, 820145370, 0), (456, 820146660, 2)],
                'Drum busy retry window')
        require(frame == 1799 and offset == len(data) and sha256(data).hexdigest() == DUMP,
                'Unexpected observation history')


def player_outputs(player, cart, tape, dest, label):
    records = [s.split() for s in (dest/'matrix/outputs.txt').read_bytes().splitlines()]
    require(len(records) == 1800 and all(len(r) == 3 for r in records), 'Partial output history')
    frames, audio, saves = zip(*records)
    # The audition copy must be the same stereo stream that the player
    # presents at the frame boundary, including any straddling instruction.
    raw = (dest/'matrix/stereo.pcm').read_bytes()
    emitted = 0
    rows = (dest/'matrix/ledger.txt').read_bytes().splitlines()
    for line, expected_audio in zip(rows, audio, strict=True):
        end = 4 * int(line.split()[3])
        require(emitted < end <= len(raw) and sha256(raw[emitted:end]).hexdigest().encode() == expected_audio,
                f'{label}: wrong stereo block')
        emitted = end
    require(emitted == len(raw), f'{label}: trailing audio')
    digest = lambda rows: sha256(b''.join(rows)).hexdigest()
    expected = f'Outputs {digest(frames)} {digest(audio)} {saves[-1].decode()}'
    for enhanced in (False, True):
        path = tape
        if enhanced:
            # No rewards occur within this prefix. Later battles exercise
            # actual gains, and the headless run must still preserve sound.
            path = dest/'enabled.input'
            path.write_bytes(tape.read_bytes().replace(b'options normal 1 1', b'options normal 4 2'))
        out = subprocess.check_output([player, '--headless', cart, path], text=True)
        (dest/('enabled.txt' if enhanced else 'player.txt')).write_text(out, encoding='ascii')
        require(out.splitlines().count(expected) == 1, f'{label}: player output changed')


def run(folder, dump, verify, player, rev, first):
    def observe(cart, tape, dest):
        control = dest/'original'
        control.mkdir()
        for target, mode in ((control, '--original'), (dest, '--reference')):
            subprocess.run([dump, cart, tape, target, mode], check=True)
            observations(target/'equivalent.bin')
            require(sha256((target/'route.txt').read_bytes()).hexdigest() == ROUTE, 'Route history')
            require(sha256((target/'psii.sav').read_bytes()).hexdigest() == SAVE, 'Cartridge history')

    def replay(label, cart, tape, dest):
        subprocess.run([verify, cart, tape, dest/'matrix', '--control', '--outputs', '--drum-probe'], check=True)
        require(sha256((dest/'matrix/ledger.txt').read_bytes()).hexdigest() == LEDGER[label],
                f'{label}: changed pre-conversion ledger')
        player_outputs(player, cart, tape, dest, label)

    # Only the immutable cold input is common. The observer owns the
    # top-level save and original/ copy. All three replay stores are
    # under matrix/. Only the player checks need the replay's outputs.
    with ThreadPoolExecutor(4) as pool:
        jobs = {}
        for label, cart in (("Rev A", rev), ("First", first)):
            coverage.read_rom(cart, label)
            dest = folder/label
            dest.mkdir(parents=True)
            tape = cold(dest, label)
            jobs[label] = (pool.submit(observe, cart, tape, dest),
                           pool.submit(replay, label, cart, tape, dest))
        for label, pair in jobs.items():
            for job in pair:
                job.result()
            print(f'{label}: 1800 frames, both dumps, ledger, busy retry, six stale PC faults, player PCM and save checked')


if __name__ == '__main__':
    args = list(map(Path, sys.argv[1:]))
    if out := os.getenv("PSII_TEST_OUTPUT"):
        run(Path(out)/'drum-observers', *args)
    else:
        with tempfile.TemporaryDirectory() as d:
            run(Path(d), *args)
