#!/usr/bin/env python3
"""Check the single-player quit route through the actual macOS launcher."""
import argparse
import hashlib
import json
import os
import re
import subprocess
import tempfile
import time
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--binary', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
binary = args.binary.resolve()
args.output.mkdir(parents=True, exist_ok=True)
report = []
profiles = [(g, high, 1) for g in (5, 6) for high in (0, 1)] + [(7, 1, 1), (7, 1, 2)]
for game, high, backend in profiles:
    case = args.output / f'{game}-{high}-{backend}'
    case.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=case) as tmp:
        home = Path(tmp).resolve()
        (home/'openscreamer.cfg').write_text(f'game={game}\n')
        (home/'launcher.cfg').write_text(
            f'resolution={high}\ncolors={int(game != 5)}\nrenderer={int(game == 7)}\nbackend={backend}\n')
        # Confirm a name, reopen from the main menu, try No, then confirm Yes.
        env = dict(os.environ, SDL_VIDEODRIVER='cocoa',OS_NOPADS='1', SDL_AUDIODRIVER='dummy',
                   OS_ONETHREAD='1', OS_NOINTRO='1', OS_MENU_KEYS='EX',
                   OS_RALLY_MENU_SCRIPT='XabcEXXREXLE', OS_RALLY_ATTRACT_TRACE='1',
                   OS_MENU_TRACE='1', OS_RALLY_NAME_TRACE='1', NSUnbufferedIO='YES')
        log = case/'route.log'
        with log.open('w') as stream:
            proc = subprocess.Popen([str(binary), '-home', str(home)], env=env,
                                    stdout=stream, stderr=subprocess.STDOUT)
            try:
                deadline = time.monotonic() + 75
                while time.monotonic() < deadline and log.read_text().count('launcher displayed:') < 2:
                    if proc.poll() is not None:
                        break
                    time.sleep(.1)
                trace = log.read_text()
                assert trace.count('launcher displayed:') == 2, trace[-1200:]
            finally:
                if proc.poll() is None:
                    proc.terminate()
                proc.wait(timeout=10)
        inside = trace.split('launcher displayed:')[1]
        states = [(int(page), int(quit)) for page, quit in re.findall(
            r'Rally name route: page=(\d+) player=0 [^\n]+ quit=(\d+)', inside)]
        assert states == [(17,0),(0,0),(17,0),(17,1),(17,0),(17,1)], states
        assert (home/'openscreamer.rally.profile').read_bytes()[16:20] == b'ABC\0'
        fmt = ('256' if game == 5 else '65K', '3Dfx' if game == 7 else 'software',
               'OpenGL' if backend == 2 else 'Metal')
        assert 'colours=%s renderer=%s backend=%s' % fmt in inside
        report.append(dict(game=game, high=high, backend=fmt[2], states=states))
        print(game, high, fmt[2], flush=True)
(args.output/'results.json').write_text(json.dumps(dict(
    binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(), profiles=report), indent=2)+'\n')
