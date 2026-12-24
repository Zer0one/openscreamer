"""Compare the Rally positional routine directly with live DOS SB16 channel registers."""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile


class Voice(ctypes.Structure):
    _fields_ = [(name, ctypes.c_int) for name in ('frequency', 'volume', 'pan')]


def sound_bank(directory):
    bank = {}
    for line in (directory / 'GAME.DTR').read_text().splitlines():
        if line.startswith('s'):
            filename, _, _, _, gain = line.split()[:5]
            path = directory / filename[1:]
        elif line.startswith('d'):
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            row = (int(line.split()[0][1:]), int(gain[1:], 16))
            assert digest not in bank or bank[digest] == row
            bank[digest] = row
    return bank


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--live', type=Path, required=True)
    parser.add_argument('--sound', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    bank = sound_bank(args.sound)
    report = {}
    with tempfile.TemporaryDirectory() as work:
        wrapper = Path(work) / 'voice.c'
        wrapper.write_text('#include "screamerrally/sr_sound_position.h"\n'
                           'rally_voice_levels voice(float *prev,int x,int z,float yaw,int range,'
                           'float oct,int rate,int gain){return rally_positional_sound('
                           'prev,x,z,yaw,range,oct,rate,gain);}\n')
        lib = wrapper.with_suffix('.dylib')
        subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src',wrapper,'-o',lib], check=True)
        measure = ctypes.CDLL(str(lib)).voice
        i, f = ctypes.c_int, ctypes.c_float
        measure.argtypes = [ctypes.POINTER(f),i,i,f,i,f,i,i]
        measure.restype = Voice
        for path in sorted(args.live.glob('*/driver.json')):
            data = json.loads(path.read_text())
            assert data['enabled'] and data['master'] == 24575
            rows = data['channels']
            assert {r['slot'] for r in rows} == set(range(6)) and len(rows) == 6
            for r in rows:
                _, x, z, yaw, sx, sz, reach, octaves = r['packet']
                rate, gain = bank[r['source_sha256']]
                prev = f(r['previous'])
                v = measure(ctypes.byref(prev), sx-x, sz-z, yaw, reach, octaves, rate, gain)
                result = (v.frequency, v.volume*65537, v.pan)
                assert result == (r['frequency'],r['volume'],r['pan']), (path,r['slot'],result,r)
            report[path.parent.name] = len(rows)
    required = {f'{exe}-{mode}' for exe in ('STARTL','STARTH','START65L','START65H','STRT3FX')
                for mode in ('arcade','battle')}
    assert set(report) == required, required-set(report)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(sum(report.values()), 'live SB16 voices matched in', len(report), 'races')


if __name__ == '__main__':
    main()
