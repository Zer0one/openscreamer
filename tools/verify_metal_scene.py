#!/usr/bin/env python3
"""Real-data integration checks for the 3Dfx shadow/viewport regressions.

Uses the player's own containers; all captures and saves are isolated. This is
not an original-Voodoo image-identity test. The fixed England/F4 fixture checks
that ground shadows cannot darken the opaque body/window region, while still
changing the road underneath. No SDL host or Libretro API is used by the check.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess


def read_ppm(path):
    magic, dimensions, maximum, pixels = path.read_bytes().split(b'\n', 3)
    width, height = map(int, dimensions.split())
    assert magic == b'P6' and maximum == b'255' and len(pixels) == width*height*3
    return width, height, pixels


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--binary', type=Path, default=Path('build/macos-arm64/openscreamer'))
    ap.add_argument('--data', type=Path, default=Path('build/macos-arm64/screamer2'))
    ap.add_argument('--output', type=Path, default=Path('build/verification/metal-scene'))
    ap.add_argument("--backend", choices=["metal","opengl"], default="metal")
    args = ap.parse_args()
    args.output = args.output.resolve()
    args.output.mkdir(parents=True, exist_ok=True)

    def capture(name, view=3, condition=0, no_shadows=False, mirror=False, resolution='high', track=1, tick=120, accelerate=False, no_smoke=False):
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   OS_ONETHREAD='1', OS_S2RUN=str(tick), OS_S2KEYS='A' if accelerate else '', OS_S2SEED='1',
                   OS_VIEW=str(view), OS_COND=str(condition), OS_S2MIRROR=str(int(mirror)))
        env.pop('OS_NOSHADOWS', None)
        env.pop('OS_NOSMOKE', None)
        if no_smoke:env['OS_NOSMOKE']='1'
        if no_shadows:
            env['OS_NOSHADOWS'] = '1'
        shot = args.output / (name + '.ppm')
        with (args.output / (name + '.log')).open('w') as log:
            subprocess.run([str(args.binary.resolve()), '-home', str(args.output/'home'),
                            '-data', str(args.data.resolve()), '-game', '2', '-res', resolution,
                            '-backend', args.backend, '-renderer', '3dfx', f'build/dec/MAP{track}', str(track), '--shot', str(shot), '1'],
                           env=env, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=60)
        w, h, pixels = read_ppm(shot)
        assert (w, h) == ((640, 480) if resolution == 'high' else (320, 200)), name
        assert len(set(zip(pixels[::3], pixels[1::3], pixels[2::3]))) > 16, name
        return pixels

    results = []
    for track, condition in [(1, 0), (1, 1), (1, 2)] + [(t, 0) for t in range(2, 8)]:
        name = f'f4-t{track}-c{condition}'
        normal = capture(name, condition=condition, track=track)
        disabled = capture(name+'-no-shadows', condition=condition, no_shadows=True, track=track)
        changed = [(i % 640, i // 640) for i in range(640*480)
                   if normal[3*i:3*i+3] != disabled[3*i:3*i+3]]
        # Interior of the opaque body/rear-window silhouette in this fixture;
        # exclude the bumper/road boundary and filtered transparent edge texels.
        body = sum(240 <= x < 400 and 279 <= y < 384 for x, y in changed)
        assert body == 0, f'track {track}, condition {condition}: shadow modified {body} body/window pixels'
        assert len(changed) > 100, f'track {track}, condition {condition}: ground shadow disappeared'
        results.append(dict(track=track, condition=condition, body_changed=body, shadow_changed=len(changed)))
    smoke=[]
    for tick,condition in [(45,0),(220,0),(280,0),(220,2)]:
        label=f'wheelspin-{tick}-c{condition}'
        normal=capture(label,condition=condition,tick=tick,accelerate=True)
        clear=capture(label+'-no-smoke',condition=condition,tick=tick,accelerate=True,no_smoke=True)
        changed=sum(normal[i:i+3]!=clear[i:i+3] for i in range(0,len(clear),3))
        assert (changed==0 if tick==45 else changed>100),(label,changed)
        smoke.append(dict(tick=tick,condition=condition,changed=changed))
    (args.output/'smoke.json').write_text(json.dumps(smoke,indent=2)+'\n')
    for view in [0, 1, 2, 4]:
        pixels = capture(f'view-{view}', view=view)
        if view == 1:
            # Road visible above the fixed-size dashboard. A 400->480
            # viewport-cutoff scale left this whole strip black.
            assert all(pixels[(y*640+320)*3:(y*640+320)*3+3] != b'\0\0\0'
                       for y in range(300, 316)), 'black gap above the dashboard'
    capture('mirror', view=1, mirror=True)
    capture('low', resolution='low')
    (args.output/'results.json').write_text(json.dumps(results, indent=2)+'\n')
    print('PASS: 9 shadow pairs across all 7 tracks and 3 weather conditions, other 4 cameras, mirror and low mode; '
          '640x480 high raster; no body/window darkening; ground shadows retained')


if __name__ == '__main__':
    main()
