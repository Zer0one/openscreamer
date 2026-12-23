#!/usr/bin/env python3
"""Exercise name-entry scene lifetime from the main menu with isolated content.

Checks rendered re-entry, including commit and cancellation. Scripted timing is
fixed; this complements, rather than replaces, timed native-window checks.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--binary', type=Path, default=Path('build/macos-arm64/openscreamer'))
p.add_argument('--data', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=True)
results = []
for mode, flags in [('65k', ['-colors', '65k']),
                    ('metal', ['-renderer', '3dfx', '-backend', 'metal']),
                    ('opengl', ['-renderer', '3dfx', '-backend', 'opengl'])]:
    out = (a.output / mode).resolve()
    out.mkdir(exist_ok=True)
    # Esc on the main page reopens the original name keyboard.
    prefix = 'abcE'
    script = prefix
    frames = []
    for leave in ('E', 'XREE', 'Q'):
        script += 'X' + '.' * 80
        frames.append(len(script))
        script += leave
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        tmp = Path(tmp)
        shots = tmp / 'shots'
        shots.mkdir()
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   OS_ONETHREAD='1', OS_RALLY_MENU_SCRIPT=script,
                   OS_RALLY_MENU_SCREENSHOTS=str(shots))
        with (out / 'run.log').open('w') as log:
            subprocess.run([str(a.binary.resolve()), '-game', '3', '-data', str(a.data.resolve()),
                            '-home', str(tmp / 'home'), '-res', 'high', *flags],
                           env=env, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=90)
        hashes = []
        for i, frame in enumerate(frames):
            image = (shots / f'{frame:03}-page17.ppm').read_bytes()
            hashes.append(hashlib.sha256(image).hexdigest())
            (out / f'entry-{i+1}.ppm').write_bytes(image)
        assert len(set(hashes)) == 1, (mode, frames, hashes)
        results.append(dict(mode=mode, entries=3, identical=True, sha256=hashes[0]))
        print('PASS', mode, flush=True)
(a.output / 'results.json').write_text(json.dumps(results, indent=2) + '\n')
