"""Audit actual Ninja inputs, compiler dependency records, map and linked symbols."""
from pathlib import Path
from hashlib import sha256
import json
import os
import re
import subprocess
import sys


# Parts of the player that took the place of both processors.
NATIVE = ('psii::Drums::advance(', 'psii::Machine::dispatch(', 'psii::NativeMain::service_interrupt(',
          'psii::NativeMain::reload_vectors(', 'psii::execute_routine(', 'psii::SoundWorker::advance(',
          'psii::Machine::reset_pulse(')


def require(ok, error):
    if not ok:
        raise ValueError(error)


def capture(*command):
    return subprocess.check_output(command).decode(errors='replace').replace('\\', '/')


def check_loads(link, build, objs):
    # A prebuilt archive can have innocuous symbol names and no Ninja inputs.
    config = (build/'CMakeCache.txt').read_text()
    compiler = Path(re.search(r'^CMAKE_CXX_COMPILER:\w+=(.+)$', config, re.M)[1])
    runtime = compiler.resolve().parents[1]
    libraries = {'lib'+n+'.a' for n in ('player_storage', 'player_console', 'routines',
                                        'drums', 'sound', 'opn2', 'video')}
    system = set('''crt2u.o crtbegin.o crtend.o default-manifest.o libSDL2.dll.a
        libgcc.a libgcc_s.a libstdc++.dll.a libpthread.dll.a libmingw32.a libmingwex.a
        libmsvcrt.a libkernel32.a libuser32.a libgdi32.a libwinspool.a
        libshell32.a libole32.a liboleaut32.a libuuid.a libcomdlg32.a libadvapi32.a'''.split())
    loads = re.findall(r'^LOAD (.+)$', link, re.M)
    require(libraries <= set(loads), 'Missing player archive')
    for name in loads:
        if name in libraries or name in objs or name == 'dll stuff':
            continue
        if re.fullmatch(r'psiimodern_exe_e?rtr\d+\.o', name):
            continue
        path = Path(name)
        require(path.is_absolute() and path.resolve().is_relative_to(runtime)
                and path.name in system, 'Unexpected link input '+name)
    for lib in libraries:
        objects = [x for x in objs if x.startswith('CMakeFiles/'+lib[3:-2]+'.dir/')]
        require(objects, 'Missing compilation units for '+lib)
        archiver = Path(re.search(r'^CMAKE_AR:\w+=(.+)$', config, re.M)[1])
        members = capture(archiver, 't', build/lib).splitlines()
        require(sorted(members) == sorted(Path(x).name for x in objects),
                'Unaccounted archive members in '+lib)


def references(deps, inputs, symbols):
    """Traces of either reference processor in headers, compiled inputs and linked symbols."""
    bad = set()
    if re.search(r'/(?:moira/|Moira\w*\.h\b|processors\.h\b)', deps, re.I):
        bad.add('main_headers')
    if re.search(r'lib(?:main_cpu|moira)\.a\b|/(?:processors|Moira\w*)\.cpp\b|/moira/|\bMOIRA_\w+', inputs, re.I):
        bad.add('main_inputs')
    if re.search(r'\b(?:moira::|MainCpu\b|m68k_(?:decode|disasm)|Moira\b)|Machine::original_step\(', symbols, re.I):
        bad.add('main_symbols')
    if re.search(r'/(?:z80-from-schematics|phase-tables)/|/(?:z80\w*|phases)\.h\b', deps, re.I):
        bad.add('headers')
    if re.search(r'librz80\.a|libprocessors\.a|PSII_REFERENCE_BOARD|phases\.c|sound_cpu\.cpp|z80_fast_', inputs):
        bad.add('inputs')
    if re.search(r'\b(?:z80f?_\w+|run_phases|SoundCpu|SoundState)\b', symbols.replace('::z80_event(', '::sound(')):
        bad.add('symbols')
    return bad


def audit(nm, ninja, path):
    build = path.parent
    name = path.stem
    commands = capture(ninja, '-C', build, '-t', 'commands', name)
    objs = re.findall(r' -o (CMakeFiles/[^ \n]+\.obj) -c ', commands)
    require(objs and len(set(objs)) == len(objs), f'{name}: missing compilation evidence')
    deps = capture(ninja, '-C', build, '-t', 'deps', *objs)
    require(deps.count('(VALID)') == len(objs) and
            all(f'{obj}: #deps ' in deps for obj in objs), f'{name}: missing or stale headers')
    symbols = capture(nm, '-C', path)
    link = (build/(name+'.map')).read_text(errors='replace').replace('\\', '/')
    require(symbols and link and name+'.exe' in link, 'Missing binary identity')
    bad = references(deps, commands+link, symbols)
    if not bad:
        check_loads(link, build, objs)
        for marker in NATIVE:
            require(marker in symbols, 'Missing path '+marker)
        require('libdrums.a' in link and 'libplayer_console.a' in link, 'Missing native board')
    record = {label: sha256(data).hexdigest() for label, data in (
        ('binary', path.read_bytes()), ('commands', commands.encode()), ('deps', deps.encode()),
        ('map', link.encode()), ('symbols', symbols.encode()))}
    print(name, len(objs), 'compilation units', 'rejected '+','.join(sorted(bad)) if bad else 'clean')
    return bad, record


def run(nm, ninja, player, *controls):
    require(len(controls) in (0, 4), "Provide both negative controls for each core")
    errors, proof = audit(nm, ninja, player)
    require(not errors, f'Forbidden production dependency: {errors}')
    if controls:
        header, proof['header'] = audit(nm, ninja, controls[0])
        library, proof['library'] = audit(nm, ninja, controls[1])
        require(header == {'headers'}, 'Header-only fixture must fail independently')
        require({'inputs', 'symbols'} <= library, 'Linked reference went undetected')
        main_header, proof['main_header'] = audit(nm, ninja, controls[2])
        main_library, proof['main_library'] = audit(nm, ninja, controls[3])
        require('main_headers' in main_header and 'main_symbols' not in main_header,
                'Main header alone went undetected')
        require({'main_inputs', 'main_symbols'} <= main_library, 'Linked main core went undetected')
    else:
        require('BUILD_TESTING:BOOL=OFF' in (player.parent/'CMakeCache.txt').read_text(),
                'Standalone check needs tests disabled')
    if out := os.getenv('PSII_TEST_OUTPUT'):
        with (Path(out)/'player-link.json').open('x', encoding='ascii') as f:
            json.dump(proof, f, indent=2)


if __name__ == '__main__':
    run(*map(Path, sys.argv[1:]))
