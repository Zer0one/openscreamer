"""Measure the complete Battle image in the running macOS application window."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


def run(binary, output, game, resolution, backend):
    name = f'{game}-{resolution}-{backend}'
    with tempfile.TemporaryDirectory() as tmp:
        profile = Path(tmp)
        (profile/'openscreamer.cfg').write_text(f'game={game}\n')
        (profile/'launcher.cfg').write_text(
            f'resolution={resolution}\ncolors={int(game != 5)}\n'
            f'renderer={int(game == 7)}\nbackend={backend}\n')
        env = dict(os.environ, SDL_VIDEODRIVER='cocoa',OS_NOPADS='1', SDL_AUDIODRIVER='dummy',
                   OS_MENU_KEYS='E', OS_NOINTRO='1', OS_ONETHREAD='1',
                   OS_RALLY_MENU_SCRIPT='XERRREEEEEEEEE', OS_RALLY_ATTRACT_TRACE='1',
                   OS_RALLY_BATTLE_CAPTURE=str(output/f'{name}.ppm'), OS_RALLY_FRAMES='12')
        proc = subprocess.run([binary, '-home', profile], env=env, capture_output=True,
                              text=True, timeout=120, check=True)
    (output/f'{name}.log').write_text(proc.stdout+proc.stderr)
    assert 'Rally Battle view: player=2' in proc.stdout
    pattern = r'Rally Battle screen: frame=(\d+)x(\d+) window=(\d+)x(\d+) image=(\d+),(\d+),(\d+),(\d+)'
    fw,fh,ww,wh,x,y,w,h = map(int,re.search(pattern,proc.stdout).groups())
    assert 3*w == 4*h and x+w<=ww and y+h<=wh
    return dict(profile=name,frame=[fw,fh],window=[ww,wh],picture=[x,y,w,h])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    dest=args.output.resolve()
    dest.mkdir(exist_ok=True,parents=True)
    cases=[(g,r,1) for g in (5,6) for r in (0,1)]+[(7,1,1),(7,1,2)]
    results=[]
    for case in cases:
        results.append(run(args.binary.resolve(),dest,*case))
        print(results[-1],flush=True)
    (dest/'results.json').write_text(json.dumps(results,indent=2)+'\n')
