#!/usr/bin/env python3
"""Exercise the standalone launcher, attract HUD and return to the name page.
The test driver sends input and supplies a fixed frame delta. Hardware GPU
backends render the native 3Dfx scene offscreen; no physical input is implied.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'))
p.add_argument('--output',type=Path,default=Path('build/verification/rally-f1/routes'))
p.add_argument('--cycle',action='store_true',help='also run natural expiry and three successive idle callbacks')
p.add_argument('--cycle-all',action='store_true',help='run the natural three-track cycle on all six configurations')
p.add_argument('--data',type=Path,help='launch Rally directly with this content directory')
p.add_argument('--glide-only',action='store_true',help='capture the two STRT3FX backends only')
args=p.parse_args()
args.output.mkdir(parents=True,exist_ok=True)
profiles=[(g,r,'metal') for g in (5,6) for r in ('low','high')]+[(7,'high',b) for b in ('metal','opengl')]
if args.glide_only:profiles=[v for v in profiles if v[0]==7]
results=[]
for g,res,backend in profiles:
    dest=(args.output/f'{g}-{res}-{backend}').resolve()
    dest.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest) as tmp:
        home=Path(tmp)
        (home/'openscreamer.cfg').write_text(f'game={g}\nresolution={res}\nbackend={backend}\n')
        (home/'launcher.cfg').write_text(f'resolution={int(res=="high")}\ncolors={int(g!=5)}\nrenderer={int(g==7)}\nbackend={2 if backend=="opengl" else 1}\n')
        # Each P captures the actual submitted pixels. Stages last 3.8 s each.
        keys=list('.'*256)
        for tick in (2,105,210,245):keys[tick]='P'
        keys=''.join(keys)+('X' if g==6 else 'E')+'.'*15+'Q'
        cycle=args.cycle_all or (args.cycle and g==5 and res=='low')
        if cycle:
            # No input to the end of the Italian credits. Subsequent timeout
            # and natural demo cycles traverse all tracks and wrap to China.
            keys=''.join('P' if i in (2,105,210,245) else '.' for i in range(15800))
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                 OS_NOINTRO='1',OS_MENU_KEYS='E',OS_RALLY_ATTRACT_TRACE='1',
                 OS_RALLY_MENU_SCRIPT=keys,OS_RALLY_ATTRACT_CAPTURES=str(dest))
        log=dest/'run.log'
        with log.open('w') as out:
            cmd=[str(args.binary.resolve()),'-home',tmp]
            if args.data:
                cmd+=['-game','3','-data',str(args.data.resolve()),'-res',res,'-backend',backend]
                cmd+=['-renderer','3dfx'] if g==7 else ['-colors','65k' if g==6 else '256']
            subprocess.run(cmd,env=env,stdout=out,stderr=subprocess.STDOUT,timeout=720,check=True)
        msg=log.read_text()
        assert 'physics: rejected' not in msg and 'end=1 entrants=6 mode=80' in msg,msg[-1400:]
        assert 'page=17 next_demo=1' in msg
        assert not list(home.glob('openscreamer.rally.*')),list(home.iterdir())
        ends=re.findall(r'Rally attract: track=(\d+) .*end=1',msg)
        if cycle: assert ends[:4]==['3','4','5','3'],ends
        fmt=('256' if g==5 else '65K','3Dfx' if g==7 else 'software','Metal' if backend=='metal' else 'OpenGL')
        assert 'colours=%s renderer=%s backend=%s'%fmt in msg,msg[:2000]
        caps=sorted(dest.glob('map*-sprite*.ppm'))
        if g == 5:
            for transition in ('before-emblem', 'after-emblem'):
                snapshot = (dest / f'{transition}.ppm').read_bytes().split(b'\n', 3)
                assert snapshot[0] == b'P6' and not any(snapshot[3]), transition
        sizes=set()
        for cap in caps:
            with cap.open('rb') as f:
                assert f.readline()==b'P6\n'
                sizes.add(tuple(map(int,f.readline().split())))
        expected=(320,200) if res=='low' else (640,480 if g==7 else 400)
        assert sizes=={expected},(sizes,expected)
        assert {p.stem.split('sprite')[1] for p in caps}>={'0','1','2','3'}
        results.append(dict(game=g,resolution=res,backend=backend,ends=ends,framebuffer=expected,
                            captures={f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in caps}))
        print(g,res,backend,ends,flush=True)


# A saved profile still enters the demo on the next cold start. Stay on the
# original quit prompt longer than the idle threshold, choose No, and proceed.
if not args.glide_only and not args.cycle_all:
    with tempfile.TemporaryDirectory(dir=args.output) as tmp:
        home=Path(tmp).resolve()
        base=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                  OS_RALLY_ATTRACT_TRACE='1',OS_NOINTRO='1')
        command=[str(args.binary.resolve()),'-game','3','-data',str(Path('build/assessment/series/rally-cd').resolve()),
                 '-home',str(home),'-res','low','-colors','256']
        profile=home/'openscreamer.rally.profile'
        for label,keys in [('modal','EX'+'.'*1600+'REabcEQ'),('saved','EXQ')]:
            before=profile.read_bytes() if profile.exists() else None
            log=args.output/(label+'.log')
            with log.open('w') as out:
                subprocess.run(command,env=dict(base,OS_RALLY_MENU_SCRIPT=keys),stdout=out,stderr=subprocess.STDOUT,
                               timeout=180,check=True)
            msg=log.read_text()
            assert msg.count('end=1 entrants=6 mode=80')==1 and msg.count('page=17 next_demo=1')==1
            assert profile.exists(),label
            if before is not None:assert profile.read_bytes()==before

(args.output/'results.json').write_text(json.dumps(results,indent=2)+'\n')
