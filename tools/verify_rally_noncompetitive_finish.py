"""Check that Free Driving and Attract never publish competitive results."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile


def observe(binary, data, output, profile):
    resolution, colors, backend = profile
    label = '-'.join(profile)
    evidence = {}
    for mode in ('free', 'attract'):
        with tempfile.TemporaryDirectory() as directory:
            home = Path(directory)
            trace = home/'path.csv'
            env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                       OS_NOINTRO='1', OS_ONETHREAD='1', OS_RALLY_NAME_TRACE='1',
                       OS_RALLY_TRACK_TRACE=str(trace))
            env.pop('OS_RALLY_FAST_RACE', None)
            if mode == 'free':
                env.update(OS_RALLY_MENU_SCRIPT='abcEDDEEEEREQ', OS_RALLY_AUTOPILOT='1',
                           OS_RALLY_RACE_CAPTURE=str(home/'render.ppm'),
                           OS_RALLY_CAPTURE_BATCH='1', OS_RALLY_FRAMES='1700')
            else:
                env.update(OS_RALLY_MENU_SCRIPT='.'*1150+'X'+'.'*10+'Q', OS_RALLY_ATTRACT_TRACE='1')
            render = ['-renderer', colors] if colors == '3dfx' else ['-colors', colors]
            command = [binary, '-home', home, '-game', '3', '-data', data,
                       '-res', resolution, '-backend', backend, *render]
            log = output/f'{label}-{mode}.log'
            with log.open('w') as stream:
                subprocess.run(command, env=env, stdout=stream, stderr=subprocess.STDOUT,
                               check=True, timeout=210)
            lines = log.read_text()
            for marker in ('Rally physics: rejected', 'Rally finish camera:',
                           'Rally frontend: results', 'Rally result table:'):
                assert marker not in lines, (label, mode, marker)
            assert not list(home.glob('*.osr')), (label, mode)
            with trace.open() as stream:
                rows = [row for row in csv.reader(stream) if row[1] == '0']
            full_laps = sum(int(row[18]) > 0 and int(row[9]) >= 0 for row in rows)
            if mode == 'free':
                assert len(rows) >= 3000 and full_laps >= 1, (label, len(rows), rows[-1])
            else:
                assert 'mode=80' in lines and len(rows) > 600, (label, len(rows))
            evidence[mode] = dict(updates=len(rows), completed_laps=full_laps,
                                  forward_crossings=sum(int(row[18]) > 0 for row in rows))
    print(label, evidence, flush=True)
    return label, evidence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary', 'data', 'output'):
        parser.add_argument('--'+name, type=Path, required=True)
    args = parser.parse_args()
    binary, data, output = args.binary.resolve(), args.data.resolve(), args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    profiles = ([(r,c,'metal') for c in ('256','65k') for r in ('low','high')] +
                [('high','3dfx',b) for b in ('metal','opengl')])
    with ThreadPoolExecutor(max_workers=3) as pool:
        results = dict(pool.map(lambda profile: observe(binary, data, output, profile), profiles))
    (output/'results.json').write_text(json.dumps(dict(
        binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
        profiles=results), indent=2)+'\n')


if __name__ == '__main__':
    main()
