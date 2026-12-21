"""Feed only authored test input to the adapter. Compare with pinned Z80 v1 vectors."""
import json
from pathlib import Path
import subprocess
import sys


def regs(s):
    return [*(s[p[0]] << 8 | s[p[1]] for p in ('bc','de','hl','af')),
            *(s[k] for k in ('bc_', 'de_', 'hl_', 'af_', 'ix', 'iy', 'sp', 'pc', 'wz',
                            'i', 'r', 'iff1', 'iff2', 'im', 'ei', 'q'))]


def encode(test):
    initial, final = test['initial'], test['final']
    fields = [*regs(initial), *regs(final), len(test['cycles'])]
    for state in (initial, final):
        fields.append(len(state['ram']))
        for addr, value in state['ram']:
            fields.extend((addr, value))
    # The v1 convention reports one read/write per bus cycle, not the
    # electrical level of the strobe across every falling and rising edge.
    accesses = [(t, addr, int('w' in ctrl)) for t,(addr,_,ctrl) in enumerate(test['cycles'])
                if 'm' in ctrl and ('r' in ctrl or 'w' in ctrl)]
    fields.append(len(accesses))
    for access in accesses:
        fields.extend(access)
    return ' '.join(map(str,fields))


def main(exe, folder):
    files=sorted(Path(folder).glob('*.json'))
    if len(files)!=19:
        raise ValueError("Expected the 19 pinned instruction groups")
    failed=0
    for p in files:
        vectors=json.loads(p.read_bytes())
        if len(vectors)!=1000:
            raise ValueError(p.name)
        cases='\n'.join(encode(v) for v in vectors)+'\n'
        proc=subprocess.run([exe],input=cases,text=True,capture_output=True)
        print(p.stem,proc.stdout.strip(),proc.stderr.strip(),flush=True)
        if proc.returncode or not proc.stdout.startswith('1000 '):
            failed+=1
    return bool(failed)


if __name__=='__main__':
    sys.exit(main(*sys.argv[1:]))
