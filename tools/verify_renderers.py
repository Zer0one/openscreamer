#!/usr/bin/env python3
"""Bounded standalone renderer checks using the user's game data, isolated saves.

No reference screenshots or game assets are distributed. A prior executable can
be supplied to check indexed-renderer regressions. These are automated checks,
not original-Voodoo or physical-controller gameplay certification.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import time


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary', type=Path, default=Path('build/macos-arm64/openscreamer'))
    parser.add_argument('--data-root', type=Path, default=Path('build/macos-arm64'))
    parser.add_argument('--output', type=Path, default=Path('build/verification/renderers'))
    parser.add_argument('--baseline', type=Path)
    parser.add_argument('--reference', type=Path, help='previous results.json for indexed-image and simulation regression checks')
    parser.add_argument('--gpu', action='store_true', help='also run 3DFX on the selected native GPU backend')
    parser.add_argument("--backend", choices=["metal","opengl"], help="override the build/default backend")
    args = parser.parse_args()
    args.output = args.output.resolve()
    args.binary = args.binary.resolve()
    args.data_root = args.data_root.resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    reference = {x['name']: x for x in json.loads(args.reference.read_text())} if args.reference else {}
    results = []
    modes = ['256', '65k'] + (['3dfx'] if args.gpu else [])
    for game in [1, 2]:
        for track in range(1, 7 + (game == 2)):
            for resolution in ['low', 'high']:
                for condition in ([0] if game == 1 else [0, 1, 2]):
                    if condition == 1 and track in [5, 7]:
                        continue
                    state_hash = None
                    for mode in (['256'] if game == 1 else modes):
                        name = f's{game}-t{track}-{resolution}-c{condition}-{mode}'
                        folder = args.output / name
                        folder.mkdir(exist_ok=True)
                        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                                   OPENSCREAMER_HOME=str(folder), OS_ONETHREAD='1', OS_COND=str(condition),
                                   OS_S2SEED='1')
                        if game == 2:
                            env.update(OS_S2RUN='400', OS_S2TRACEFILE=str(folder / 'trace.bin'))
                        common = ['-data', str(args.data_root / ('screamer2' if game == 2 else 'screamer')),
                                  '-game', str(game), '-res', resolution]
                        if args.backend:
                            common += ['-backend', args.backend]
                        route = [f'build/dec/MAP{track}', str(track), '--shot', str(folder / 'race.ppm'), '10']
                        variant = ['-renderer', '3dfx'] if mode == '3dfx' else ['-colors', mode]
                        start = time.monotonic()
                        with (folder / 'run.log').open('w') as log:
                            p = subprocess.run([str(args.binary), *common, *variant, *route], env=env,
                                               stdout=log, stderr=subprocess.STDOUT, timeout=90)
                        record = dict(name=name, exit=p.returncode, seconds=round(time.monotonic()-start, 3))
                        shot = folder / 'race.ppm'
                        assert p.returncode == 0 and shot.is_file(), f'{name}: see {folder}/run.log'
                        header, dimensions, maximum, rgb = shot.read_bytes().split(b'\n', 3)
                        width, height = map(int, dimensions.split())
                        assert header == b'P6' and maximum == b'255' and len(rgb) == width*height*3
                        colors = len(set(zip(rgb[::3], rgb[1::3], rgb[2::3])))
                        assert colors > 16, f'{name}: empty/uniform image'
                        record.update(colors=colors, sha256=digest(shot))
                        if game == 2:
                            trace = folder / 'trace.bin'
                            assert trace.is_file() and trace.stat().st_size > 0
                            record['simulation_sha256'] = digest(trace)
                            if state_hash is None:
                                state_hash = record['simulation_sha256']
                            assert state_hash == record['simulation_sha256'], f'{name}: renderer changed simulation'
                        if mode == '256' and args.baseline:
                            old_shot = folder / 'baseline.ppm'
                            old_route = [*route[:-2], str(old_shot), '10']
                            old_env = dict(env, OS_S2TRACEFILE=str(folder / 'baseline-trace.bin'))
                            with (folder / 'baseline.log').open('w') as log:
                                old = subprocess.run([str(args.baseline.resolve()), *common, *old_route],
                                                     env=old_env, stdout=log, stderr=subprocess.STDOUT, timeout=90)
                            assert old.returncode == 0 and digest(old_shot) == record['sha256'], f'{name}: indexed image regression'
                            record['baseline_identical'] = True
                        if name in reference:
                            old_record = reference[name]
                            if mode == '256': assert record['sha256'] == old_record['sha256'], f'{name}: indexed image regression'
                            if game == 2: assert record['simulation_sha256'] == old_record['simulation_sha256'], f'{name}: simulation regression'
                            record['reference_match'] = True
                        results.append(record)
                        (args.output / 'results.json').write_text(json.dumps(results, indent=2) + '\n')
                        if len(results) % 10 == 0:
                            print(f'{len(results)} cases passed', flush=True)
    print(f'PASS {len(results)} renderer cases; equal simulation across modes; ' +
          ('indexed images equal baseline' if args.baseline else
           'indexed images and simulation equal reference' if args.reference else 'no baseline supplied'), flush=True)


if __name__ == '__main__':
    main()
