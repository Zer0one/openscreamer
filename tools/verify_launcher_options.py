#!/usr/bin/env python3
"""Verify global option persistence, mouse dispatch and value-only cube turns."""
import argparse
import json
import os
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--binary', type=Path, default=Path('build/macos-arm64/openscreamer'))
parser.add_argument('--output', type=Path, default=Path('build/verification/launcher-options'))
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
cases = []
for row, key, y, expected, cubes in [
    (0, 'resolution', 186, 1, 7),
    (1, 'colors', 265, 1, 3),
    (2, 'renderer', 344, 1, 8),
    (3, 'mirrored', 422, 1, 3),
    (4, 'upside_down', 501, 1, 3),
    (5, 'backend', 580, 2, 6),
]:
    folder = (args.output / key).resolve()
    folder.mkdir(exist_ok=True)
    (folder / 'openscreamer.cfg').write_text('game=5\nresolution=low\nbackend=metal\n')
    (folder / 'launcher.cfg').write_text('resolution=0\ncolors=0\nrenderer=0\nbackend=1\n')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               OS_ONETHREAD='1', OS_NOINTRO='1', OS_MENU_KEYS='DECXX',
               OS_MENU_CLICK=f'480,{y}', OS_MENU_TRACE='1')
    log = folder / 'run.log'
    with log.open('w') as stream:
        subprocess.run([str(args.binary.resolve()), '-home', str(folder)],
                       env=env, stdout=stream, stderr=subprocess.STDOUT,
                       timeout=60, check=True)
    settings = dict(line.split('=') for line in (folder / 'launcher.cfg').read_text().splitlines())
    assert int(settings[key]) == expected, (key, settings)
    # the picture's two turns are off unless their own line is clicked
    for turn in ('mirrored', 'upside_down'):
        assert int(settings[turn]) == (1 if key == turn else 0), (key, settings)
    text = log.read_text()
    assert f'row={row} cubes={cubes} delay=0.045' in text, (key, text[-1000:])
    cases.append(dict(option=key, value=expected, rotating_value_cubes=cubes, log=str(log)))
    print('PASS', key, flush=True)
(args.output / 'results.json').write_text(json.dumps(dict(passed=True, cases=cases), indent=2)+'\n')
