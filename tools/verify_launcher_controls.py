#!/usr/bin/env python3
"""The launcher's CONTROLS page and what it does to a race (macOS; needs the three games).

THE PAGE: worked by keys, clicks and two pretended game controllers under the recorder of
tools/identity_set.py; what it leaves in launcher.controls is compared with what was asked.

THE RACES: a scenario of the identity set played as it is, and again with other keys (or inputs,
or the two controllers the other way round) chosen in launcher.controls and pressed in the script
instead: every picture and the sound must be the same.

  python3 tools/verify_launcher_controls.py --binary <openscreamer> --output <folder>
"""
import argparse
import json
import os
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import identity_set
from identity.scenarios import scenarios

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--binary', type=Path, default=Path('build/macos-arm64/openscreamer'))
parser.add_argument('--output', type=Path, default=Path('build/verification/launcher-controls'))
parser.add_argument('--jobs', type=int, default=6)
parser.add_argument('--only', default='', help='names that contain this')
args = parser.parse_args()
binary, work = args.binary.resolve(), args.output.resolve()
work.mkdir(parents=True, exist_ok=True)
data = Path(os.environ.get('OPENSCREAMER_GAMES', str(Path(__file__).resolve().parent.parent / 'build/games')))
library = identity_set.recorder(work)


def kind(n):
    """The GUID the recorder makes of a controller's kind."""
    return f'03000000{n:02x}' + '0' * 22


PADS = '1/A11/Pad One,2//Second Pad With A Long Name'
OPEN = ',.D.D.D.D.E,.D.D.D.E,.E,.'          # OPTIONS, the last line of the first page; INPUT OPTIONS; CONTROLS
# the lines' heights and the two columns, for the clicks
line = lambda n: 244 + n * 43
KEY, PAD = 470, 730

# name, script after the page is open, launcher.controls afterwards (None: there is none), words printed never
PAGE = [
    ('untouched', '.D.D.D.R.L.D.D.D.D.D.D.E.', None),
    ('key', 'D.E.{I}.', ['player1.accelerate.key=I']),
    ('key-and-back', 'D.E.{I}.E.{Up}.', ['player1.accelerate.key=UP']),
    ('same-key', 'D.E.{Up}.', None),
    ('swap', 'D.D.E.{Up}.', ['player1.accelerate.key=@player1.brake', 'player1.brake.key=UP']),
    ('swap-other-player', 'D.E.{X}.', ['player1.accelerate.key=X', 'player2.brake.key=@player1.accelerate']),
    ('swap-twice', 'D.E.{X}.D.E.{X}.', ['player1.accelerate.key=@player1.brake', 'player1.brake.key=X', 'player2.brake.key=@player1.accelerate']),
    ('gear-where-games-differ', 'D.E.{Right Shift}.', ['player1.accelerate.key=R SHIFT', 'player1.gear_up.key=@player1.accelerate']),
    ('own-of-one-game', 'D.D.D.D.D.E.{Right Shift}.', ['player1.gear_up.key=R SHIFT']),
    ('second-player', 'R.D.D.D.E.{Keypad 5}.', ['player2.left.key=NUM 5']),
    ('kept-keys', 'D.E.{C}.{F1}.{P}.{Space}.{Backspace}.{M}.{R}.{Pause}.X.', None),
    ('escape', 'D.E.X.D.E.X.', None),
    ('a-kept-key-then-another', 'D.E.{C}.{K}.', ['player1.accelerate.key=K']),
    ('button', '{pad 1}D.R.E.{button 0 2 1}.{button 0 2 0}.{button 0 9 1}.{button 0 9 0}.', ['player1.accelerate.pad=LB', 'player1.gear_down.pad=@player1.accelerate']),
    ('trigger', '{pad 1}D.R.E.{axis 0 5 9000}.{axis 0 5 30000}.{axis 0 5 0}.', ['player1.accelerate.pad=RT']),
    ('stick', '{pad 1}D.R.D.D.E.{axis 0 2 -20000}.{axis 0 2 0}.D.E.{axis 0 2 20000}.{axis 0 2 0}.', ['player1.left.pad=R-STK L', 'player1.right.pad=R-STK R']),
    ('stick-of-the-menu', '{pad 1}D.R.D.D.E.{axis 0 1 30000}.{axis 0 1 31000}.{axis 0 1 0}.E.{axis 0 1 -30000}.{axis 0 1 0}.', ['player1.left.pad=L-STK U']),
    ('by-pad-alone', '{pad 1}' + '{button 0 12 1}.{button 0 12 0}.{button 0 14 1}.{button 0 14 0}.{button 0 0 1}.{button 0 0 0}.{button 0 0 1}.{button 0 0 0}.', ['player1.accelerate.pad=A']),
    ('pad-back-is-escape', '{pad 1}D.R.E.{button 0 4 1}.{button 0 4 0}.D.E.X.', None),
    ('second-pad-answers', '{pad 2}R.D.R.E.{button 1 7 1}.{button 1 7 0}.', ['player2.accelerate.pad=L3']),
    ('no-controller', 'D.D.D.D.D.D.D.L.', ['player1.controller=none']),
    ('given', '{pad 2}D.D.D.D.D.D.D.R.', [f'player1.controller={kind(1)} A11 Pad One']),
    ('given-second', '{pad 2}R.D.D.D.D.D.D.D.R.R.', [f'player2.controller={kind(2)} - Second Pad With A Long Name']),
    ('given-to-both', '{pad 2}D.D.D.D.D.D.D.R.U.U.U.U.U.U.U.R.D.D.D.D.D.D.D.R.', [f'player2.controller={kind(1)} A11 Pad One']),
    ('round-again', '{pad 2}D.D.D.D.D.D.D.R.R.R.R.', None),
    ('originals', 'D.E.{I}.D.E.{K}.D.D.D.D.D.L.D.E.', None),
    ('click-key', f'{{click {KEY} {line(2)}}}.{{K}}.', ['player1.brake.key=K']),
    ('click-pad', f'{{pad 1}}{{click {PAD} {line(6)}}}.{{button 0 8 1}}.{{button 0 8 0}}.', ['player1.gear_down.pad=R3']),
    ('click-player', f'{{click 200 {line(0)}}}.{{click {KEY} {line(1)}}}.{{T}}.', ['player2.accelerate.key=T']),
    ('click-name', f'{{click 150 {line(3)}}}.{{T}}.E.{{J}}.', ['player1.left.key=J']),
    ('click-leaves', f'{{click {KEY} {line(1)}}}.{{click {KEY} {line(2)}}}.{{K}}.', ['player1.brake.key=K']),
    ('click-controller', f'{{click {KEY} {line(7)}}}.', ['player1.controller=none']),
    ('click-originals', f'{{click {KEY} {line(1)}}}.{{I}}.{{click {KEY} {line(8)}}}.', None),
    ('click-back', f'{{click {KEY} {line(9)}}},.D.E.{{I}}.', None),
]

KEYS = [dict(Up='I', Down='K', Left='J', Right='L', gear_up='U', gear_down='O'),
        dict(W='T', X='G', A='F', D='H', gear_up='Y', gear_down='V')]
KEY_FILE = '''player1.accelerate.key=I
player1.brake.key=K
player1.left.key=J
player1.right.key=L
player1.gear_up.key=U
player1.gear_down.key=O
player2.accelerate.key=T
player2.brake.key=G
player2.left.key=F
player2.right.key=H
player2.gear_up.key=Y
player2.gear_down.key=V
'''
PAD_FILE = '''player1.accelerate.pad=LT
player1.brake.pad=RT
player1.left.pad=R-STK L
player1.right.pad=R-STK R
'''


# The menus' arrows and button A are also the original's driving controls, and some are pressed
# when a race is on: from the first time a car is driven the new control goes with them.
def other_keys(script):
    start = re.search(r'\{\+?Up', script).start()
    both = {'U': 'Up', 'D': 'Down', 'L': 'Left', 'R': 'Right'}
    late = re.sub(r'\{[^}]*\}|[UDLR]', lambda m: m[0] if m[0] not in both else
                  '{+%s}{+%s}{wait 0.08}{-%s}{-%s}{wait 0.32}' % ((both[m[0]], KEYS[0][both[m[0]]]) * 2), script[start:])
    script = script[:start] + late
    table = {**{k: v for k, v in KEYS[0].items() if '_' not in k}, **{k: v for k, v in KEYS[1].items() if '_' not in k}}
    held = lambda m: f"{{{m[1]}{table.get(m[2], m[2])}{m[3] or ''}}}"
    return re.sub(r'\{([+-]?)(\w+)(:[\d.]+)?\}', held, script[:start]) + re.sub(r'(\{\+\w+\}\{\+\w+\}\{wait 0.08\}\{-\w+\}\{-\w+\})|\{([+-]?)(\w+)(:[\d.]+)?\}',
           lambda m: m[1] or f"{{{m[2]}{table.get(m[3], m[3])}{m[4] or ''}}}", script[start:])


def other_axes(script):
    axis = {'5': '4', '4': '5', '0': '2'}
    first = script.index('{axis')
    script = re.sub(r'\{button (\d) 0 ([01])\}', lambda m: f'{m[0]}{{axis {m[1]} 5 {32767 * int(m[2])}}}', script[:first]) + script[first:]
    return re.sub(r'\{axis (\d) (\d) ', lambda m: f'{{axis {m[1]} {axis.get(m[2], m[2])} ', script)


def pads_crossed(script):
    return re.sub(r'\{(axis|button) (\d) ', lambda m: f'{{{m[1]} {1 - int(m[2])} ', script)


CROSSED = f'player1.controller={kind(2)} - Second\nplayer2.controller={kind(1)} A11 Pad One\n'
RACES = [('s1-drive-low', 'keys', KEY_FILE, other_keys), ('s2-drive-65k-low', 'keys', KEY_FILE, other_keys),
         ('rally-drive-256-low', 'keys', KEY_FILE, other_keys), ('s2-two-keys-256-low', 'keys', KEY_FILE, other_keys),
         ('rally-battle-256-low', 'keys', KEY_FILE, other_keys),
         ('s1-pad', 'axes', PAD_FILE, other_axes), ('s2-pad', 'axes', PAD_FILE, other_axes), ('rally-pad', 'axes', PAD_FILE, other_axes),
         ('s2-two-pads', 'crossed', CROSSED, pads_crossed)]


def page(case):
    name, script, want = case
    run = dict(name=name, game=0, script=OPEN + script + ',', args=[], env=dict(IDENT_PADS=PADS), every=0)
    folder = work / f'page-{name}'
    identity_set.play(run, binary, library, data, folder, work)
    kept = folder / 'home/launcher.controls'
    got = kept.read_text().splitlines() if kept.exists() else None
    code = (folder / 'exit').read_text().strip()
    return code == '0' and got == want, dict(script=script, exit=code, wanted=want, found=got)


def race_pair(case):
    name, how, text, change = case
    base = next(c for c in known if c['name'] == name)
    folders = []
    for other in (False, True):
        folder = work / f"race-{name}-{how if other else 'as-it-is'}"
        run = dict(base, every=0, env=dict(base.get('env', {}), IDENT_PADS=PADS))
        if other:
            home = work / f'home-{name}'
            home.mkdir(exist_ok=True)
            (home / 'launcher.controls').write_text(text)
            run.update(files=home, script=change(base['script']))
            assert run['script'] != base['script']
        identity_set.play(run, binary, library, data, folder, work)
        folders.append(folder)
    found = {}
    for part in ('frames.txt', 'sound.txt'):
        a, b = ((f / 'out' / part).read_text() for f in folders)
        rows = list(zip(a.splitlines(), b.splitlines()))
        found[part] = dict(rows=len(a.splitlines()), same=a == b, first_different=next((x for x, y in rows if x != y), None))
    codes = [(f / 'exit').read_text().strip() for f in folders]
    return codes == ['0', '0'] and all(p['same'] for p in found.values()), dict(exit=codes, **found)


known = scenarios(identity_set.ROOT)
jobs = [(f'page {c[0]}', page, c) for c in PAGE] + [(f'race {c[0]} {c[1]}', race_pair, c) for c in RACES]
jobs = [j for j in jobs if args.only in j[0]]
results, bad = {}, 0
with ThreadPoolExecutor(args.jobs) as pool:
    for (name, _, _), (good, what) in zip(jobs, pool.map(lambda j: j[1](j[2]), jobs)):
        results[name] = dict(passed=good, **what)
        bad += not good
        print('PASS' if good else 'FAIL', name, '' if good else json.dumps(what), flush=True)
(work / 'results.json').write_text(json.dumps(results, indent=2) + '\n')
print(f'{len(jobs) - bad} of {len(jobs)}')
sys.exit(bad != 0)
