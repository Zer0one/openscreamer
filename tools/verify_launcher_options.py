#!/usr/bin/env python3
"""The launcher's option pages: each section opened, a line clicked, and what it leaves in the settings.

Also that only the letters of the value turn, and that BACK and ESC lead from the section to OPTIONS and to the games
(the script ends the program by its last ESC: a page too many or too few and it would not).

  OPENSCREAMER_GAMES=<folder with screamer, screamer2, screamerrally> \\
  python3 tools/verify_launcher_options.py --binary <openscreamer> --output <folder>
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--binary', type=Path, default=Path('build/macos-arm64/openscreamer'))
parser.add_argument('--output', type=Path, default=Path('build/verification/launcher-options'))
args = parser.parse_args()
binary = args.binary.resolve()
games = Path(os.environ.get('OPENSCREAMER_GAMES', str(Path(__file__).resolve().parent.parent / 'build/games')))
START = dict(resolution=0, colors=0, renderer=0, backend=1)
SYSTEM, VIDEO, AUDIO, INPUT = range(4)
CASES = [   # section, line, file, key, value after one click, letters that turn
    (SYSTEM, 0, 'openscreamer.cfg', 'network_fixes', '0', 3),
    (SYSTEM, 4, 'launcher.cfg', 'screamer_physics', '50', 4),
    (SYSTEM, 5, 'launcher.cfg', 'screamer2_physics', '40', 4),
    (SYSTEM, 6, 'launcher.cfg', 'rally_physics', '40', 4),
    (SYSTEM, 7, 'launcher.cfg', 'damaged_car_fix', '0', 3),
    (VIDEO, 0, 'launcher.cfg', 'resolution', '1', 7),
    (VIDEO, 1, 'launcher.cfg', 'frame_rate', '60', 4),
    (VIDEO, 2, 'launcher.cfg', 'detail', '4', 6),
    (VIDEO, 3, 'launcher.cfg', 'default_view', '1', 4),
    (VIDEO, 4, 'launcher.cfg', 'mirrored', '1', 3),
    (VIDEO, 5, 'launcher.cfg', 'upside_down', '1', 3),
    (VIDEO, 6, 'launcher.cfg', 'colors', '1', 3),
    (VIDEO, 7, 'launcher.cfg', 'renderer', '1', 8),
    (AUDIO, 0, 'openscreamer.cfg', 'music_from', 'cd', 4),
    (AUDIO, 1, 'openscreamer.cfg', 'mixer_cd', '110', 3),
    (AUDIO, 2, 'openscreamer.cfg', 'mixer_fx', '110', 3),
    (AUDIO, 3, 'openscreamer.cfg', 'mixer_fm', '110', 3),
    (INPUT, 0, 'launcher.cfg', 'rumble', '0', 3),
]


def settings(path):
    return dict(line.split('=', 1) for line in path.read_text().splitlines() if '=' in line) if path.exists() else {}


def check(case):
    section, row, file, key, expected, letters = case
    folder = (args.output / key).resolve()
    folder.mkdir(parents=True, exist_ok=True)
    for old in ('openscreamer.cfg', 'launcher.cfg'):
        (folder / old).unlink(missing_ok=True)
    (folder / 'launcher.cfg').write_text(''.join(f'{k}={v}\n' for k, v in START.items()))
    for game in ('screamer', 'screamer2', 'screamerrally'):
        if not (folder / game).is_symlink():
            (folder / game).symlink_to((games / game).resolve())
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_NOPADS='1', OS_NOINTRO='1',
               OPENSCREAMER_HOME=str(folder), OS_MENU_KEYS='DDDDE' + 'D' * section + 'ECXXX',
               OS_MENU_CLICK=f'480,{239 + row * 53.6:.0f}', OS_MENU_TRACE='1')
    log = folder / 'run.log'
    with log.open('w') as stream:
        code = subprocess.run([str(binary), '-home', str(folder)], env=env, cwd=folder, stdout=stream,
                              stderr=subprocess.STDOUT, timeout=90).returncode
    found, before = settings(folder / file), {k: str(v) for k, v in START.items()}
    others = {k: v for k, v in settings(folder / 'launcher.cfg').items() if k in before and k != key and v != before[k]}
    turned = f'row={row} cubes={letters} delay=0.045' in log.read_text()
    return dict(option=key, found=found.get(key), wanted=expected, letters_turned=turned, others_changed=others, exit=code,
                passed=code == 0 and found.get(key) == expected and turned and not others, log=str(log))


with ThreadPoolExecutor(6) as pool:
    results = list(pool.map(check, CASES))
for r in results:
    print('PASS' if r['passed'] else 'FAIL', r['option'], '' if r['passed'] else json.dumps(r), flush=True)
(args.output / 'results.json').write_text(json.dumps(dict(passed=all(r['passed'] for r in results), cases=results), indent=2) + '\n')
print(f"{sum(r['passed'] for r in results)} of {len(results)}")
raise SystemExit(not all(r['passed'] for r in results))
