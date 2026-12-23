"""Observe real Rally pair impacts during the opening demonstration and a complete Arcade race."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


def route(binary, data, folder, resolution, colors, backend):
    folder.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        cmd = [binary, '-game', '3', '-home', tmp, '-data', data, '-res', resolution,
               '-backend', backend, *(['-renderer', '3dfx'] if colors=='3dfx' else ['-colors', colors])]
        # Let the real demo advance before interrupting it. Complete Arcade
        # through the normal results page with scripted local driving.
        keys = '.'*650 + 'X' + '.'*15 + 'abcEEEEE' + 'RREQ'
        env = dict(os.environ, SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='dummy', OS_ONETHREAD='1',
                   OS_NOINTRO='1', OS_RALLY_ATTRACT_TRACE='1', OS_RALLY_CONTACT_TRACE='1',
                   OS_RALLY_FAST_RACE='1', OS_RALLY_MENU_SCRIPT=keys)
        log = folder/'run.log'
        with log.open('w') as f:
            subprocess.run(cmd, env=env, stdout=f, stderr=subprocess.STDOUT, check=True, timeout=240)
    msg = log.read_text()
    assert 'physics: rejected' not in msg and 'end=1 entrants=6 mode=80' in msg, log
    assert 'Rally frontend: results track=' in msg, log
    cases = Counter()
    for mode, a, b, sample, voice, life, damage in re.findall(
            r'Rally contact: frame=\d+ mode=(\w+) pair=(\d+),(\d+) sample=(-?\d+) voice=(-?\d+) spark_life=([^ ]+) damage=([^\n]+)', msg):
        sample = int(sample)
        assert (int(voice)>=0) == (sample>=0), (log, sample, voice)
        stage = 'demo' if int(mode,16) & 0x80 else 'race'
        if abs(float(life)-1.96)<.00001:
            cases[stage+'_fresh_sparks'] += 1
        if int(mode, 16) & 0x80:
            assert sample == -1 and list(map(float, damage.split(','))) == [0, 0, 0]
            cases['demo_impacts'] += 1
        else:
            expected = (15, 16, 17) if '0' in (a,b) else (-1,)
            assert sample in expected
            cases['race_impacts'] += 1
            cases['mixer_race_voices'] += sample >= 0
            cases['race_impacts_with_damage'] += max(map(float, damage.split(','))) > 0
    for key in ('demo_impacts','race_impacts','mixer_race_voices','race_impacts_with_damage','demo_fresh_sparks','race_fresh_sparks'):
        assert cases[key] > 0, (log, key, cases)
    return dict(cases)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('binary', 'data', 'output'):
        parser.add_argument('--'+arg, required=True, type=Path)
    args = parser.parse_args()
    binary, data = args.binary.resolve(), args.data.resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    out = args.output/'results.json'
    out.unlink(missing_ok=True)
    profiles = {}
    for res, colors, backend in ([(r,c,'metal') for c in ('256','65k') for r in ('low','high')]
                                 + [('high','3dfx',b) for b in ('metal','opengl')]):
        label = f'{res}-{colors}-{backend}'
        profiles[label] = route(binary, data, args.output/label, res, colors, backend)
        print(label, profiles[label], flush=True)
    out.write_text(json.dumps(dict(binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
                                   profiles=profiles), indent=2)+'\n')
