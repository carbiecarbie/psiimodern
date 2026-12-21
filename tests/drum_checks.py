"""Combine independent structural, live and no-sound-CPU evidence per release."""
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'tools'))
import drum_walk
from coverage import require


def prove(nm, control, isolated, trial, rev, first):
    graph, edges, setups, refs, loader = drum_walk.both(rev, first)
    old = subprocess.check_output([nm, '-C', control])
    new = subprocess.check_output([nm, '-C', isolated])
    require(b'SoundCpu::' in old and b'z80_tick' in old, 'No reference processor')
    require(b'Drums::advance(' in new and not any(x in new for x in
            (b'SoundCpu::', b'z80_tick', b'z80f_', b'run_phases')), 'Invalid isolated player')
    original, current = (subprocess.check_output([exe, rev, first]) for exe in (control, isolated))
    require(original == current and len(current.splitlines()) == 50,
            'Isolated drum transfers differ from original')
    results = subprocess.check_output([trial, rev, first], text=True)
    cases = {}
    for line in results.splitlines():
        fields = line.split()
        if 'first sample' in line:
            label = fields[0]
            require(label not in cases, 'Duplicate cartridge')
            sites, visits = {}, {}
            cases[label] = {'sizes': sites, 'edges': visits}
        elif line.startswith('site '):
            p, n, group = map(int, fields[1:])
            require(p not in sites and group in range(5), 'Duplicate or invalid drum site')
            sites[p] = n
        elif line.startswith('visit '):
            p, q, count = map(int, fields[1:])
            key = f'{p} {q}'
            require(key not in visits and count > 0, 'Duplicate or empty drum path')
            visits[key] = count
        else:
            print(line)
    require(set(cases) == {drum_walk.main.RELEASES[k] for k in ('Rev A', 'First')},
            'Both cartridge proofs required')
    for label, data in cases.items():
        require(data['sizes'] == graph, 'Compiled drum registry differs from independent walk')
        require(set(data['edges']) == {f'{a} {b}' for a, b in edges}, 'Live drum transitions differ')
        print(label, len(graph), 'sites,', len(edges), 'edges,', len(setups), 'setups,',
              len(loader), 'loader sites,', len(refs), 'sound references, isolated histories matched')
    if folder := os.getenv('PSII_TEST_OUTPUT'):
        sources = [Path(__file__), Path(drum_walk.__file__), Path(drum_walk.main.__file__),
                   root/'src/game/drum_registry.h', root/'src/game/drums.h', root/'src/game/drums.cpp',
                   root/'src/game/drum_clock.cpp', root/'src/console/board.cpp',
                   root/'src/console/sound_bus.h', root/'src/console/machine.cpp',
                   root/'src/game/registry.h', root/'src/game/registry.cpp', root/'src/game/music.cpp',
                   root/'tests/drum_view.h', root/'tests/drum_cuts.h', root/'tests/drum_trial.cpp',
                   root/'tests/drum_original.cpp']
        pins = {p.name: sha256(p.read_bytes()).hexdigest() for p in
                (rev, first, control, isolated, trial, *sources)}
        proof = {'inputs': pins, 'coverage': cases, 'isolated': sha256(original).hexdigest()}
        with (Path(folder)/'drum-coverage.json').open('x', encoding='ascii') as out:
            json.dump(proof, out, indent=2)


if __name__ == '__main__':
    prove(*map(Path, sys.argv[1:]))
