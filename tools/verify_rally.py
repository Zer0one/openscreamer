#!/usr/bin/env python3
"""Bounded Rally content-viewer checks, using the user's own unmodified assets.

This is an R0/R1 asset/rendering test, not validation of Rally physics/gameplay.
Saves, screenshots and logs stay isolated below --output.
"""
import argparse
import hashlib
import itertools
import json
import os
import re
from pathlib import Path
import subprocess


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'))
    ap.add_argument('--data',type=Path,required=True)
    ap.add_argument('--output',type=Path,default=Path('build/verification/rally-content'))
    ap.add_argument('--gpu',action='store_true',help='also exercise real Metal and OpenGL')
    args=ap.parse_args()
    args.binary=args.binary.resolve();args.data=args.data.resolve();args.output=args.output.resolve()
    args.output.mkdir(parents=True,exist_ok=True)
    variants=['256','65k']+(['metal','opengl'] if args.gpu else [])
    cases=[(track,detail,res,mode,0,0) for track,detail,res,mode in itertools.product(range(1,8),(0,2),('low','high'),variants)]
    cases += [(1,2,'high',mode,car,0) for mode,car in itertools.product(variants,range(1,5))]
    cases += [(1,2,'high',mode,0,angle) for mode,angle in itertools.product(variants,(-1.5707963,1.5707963,3.1415926))]
    results=[]
    for track,detail,res,mode,car,angle in cases:
        name=f't{track}-d{detail}-{res}-{mode}-car{car+1}-a{angle}'
        folder=args.output/name;folder.mkdir(exist_ok=True)
        shot=folder/'scene.ppm'
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_ANIMCLOCK='0',
                 OS_DETAIL=str(detail),OS_CAR=str(car),OS_COND='0')
        variant=['-renderer','3dfx','-backend',mode] if mode in ('metal','opengl') else ['-colors',mode]
        command=[str(args.binary),'-game','3','-data',str(args.data),'-home',str(folder),'-res',res,*variant,
                 f'build/dec/MAP{track}',str(track),'--shot',str(shot),'10','850',str(angle)]
        with (folder/'run.log').open('w') as log:
            p=subprocess.run(command,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=45)
        assert p.returncode==0 and shot.exists(),f'{name}: see {folder}/run.log'
        magic,dimensions,maximum,pixels=shot.read_bytes().split(b'\n',3)
        w,h=map(int,dimensions.split())
        assert magic==b'P6' and maximum==b'255' and len(pixels)==w*h*3,name
        assert (w,h)==((320,200) if res=='low' else (640,480) if mode in ('metal','opengl') else (640,400)),name
        log_text=(folder/'run.log').read_text()
        scene=re.search(r'UNR (\d+)/(\d+) objects parsed; (\d+) records .*?(\d+) with a mesh',log_text)
        assert scene and scene[1]==scene[2] and scene[3]==scene[4],f'{name}: incomplete scene geometry'
        colours=len(set(zip(pixels[::3],pixels[1::3],pixels[2::3])))
        assert colours>32,name
        record=dict(name=name,track=track,detail=detail,resolution=res,mode=mode,car=car+1,orbit=angle,
                    models=int(scene[1]),placements=int(scene[3]),colours=colours,sha256=hashlib.sha256(shot.read_bytes()).hexdigest())
        # Same scene and material conversion must reach both native adapters.
        if mode=='opengl':
            peer=next(r for r in results if r['name']==name.replace('-opengl-','-metal-'))
            assert record['sha256']==peer['sha256'],f'{name}: native backend images differ'
        results.append(record)
        if len(results)%10==0:print(len(results),'Rally content cases passed',flush=True)
    (args.output/'results.json').write_text(json.dumps(results,indent=2)+'\n')
    print('PASS',len(results),'Rally content captures: 7 maps, L/H geometry, both resolutions, 5 cars, four viewpoints; simulation not executed')


if __name__=='__main__':
    main()
