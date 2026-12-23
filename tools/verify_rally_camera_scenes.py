#!/usr/bin/env python3
"""Render the four player views and compare real F1/F2 tick inputs to original Rally.

Runs isolated profiles with dummy audio. Does not certify physical controller,
subjective audio, trackside/replay cameras or original whole-frame equality.
"""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import subprocess
from verify_rally_car import Original


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,required=True)
    p.add_argument('--data',type=Path,required=True)
    p.add_argument('--image',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
    image=a.image.read_bytes()
    digest=hashlib.sha256(image).hexdigest()
    assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
    results=[]
    for mode in ('256','65k','metal','opengl'):
        for view in (2,4,6,3):
            folder=(a.output/f'{mode}-view{view}').resolve();folder.mkdir(exist_ok=True)
            env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                     OS_RALLY_RUN='160',OS_RALLY_VIEW=str(view),OS_RALLY_CAMERA_LOG='1',OS_CAR='0',OS_COND='0')
            flags=['-renderer','3dfx','-backend',mode] if mode in ('metal','opengl') else ['-colors',mode]
            command=[str(a.binary.resolve()),'-game','3','-data',str(a.data.resolve()),'-home',str(folder/'home'),
                     '-res','high',*flags,'build/dec/MAP1','1','--shot',str(folder/'scene.ppm'),'10','850','0']
            with (folder/'run.log').open('w') as log:
                subprocess.run(command,env=env,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=90)
            lines=[line for line in (folder/'run.log').read_text().splitlines() if line.startswith('Rally camera:')]
            assert len(lines)==161,(mode,view,len(lines))
            exact=0;maximum=[0]*6
            if view in (2,4):
                original=Original(image);cam=original.CAR;car=0x260000;body=0x270000
                original.i(cam+0xadc,car);original.i(car+0x990,body);original.i(0x12584c,0x280000)
                # The host uses the original zero-based 25 FPS table row.
                increment=struct.unpack('<f',struct.pack('<f',.005))[0]
                original.u.mem_write(0x280000,struct.pack('<100f',*[math.pow(.5+i*increment,50/26) for i in range(100)]))
                for line in lines:
                    row=dict(part.split('=') for part in line.split()[2:])
                    ints=lambda key:[int(x) for x in row[key].split(',')]
                    floats=lambda key:[float(x) for x in row[key].split(',')]
                    original.u.mem_write(body,struct.pack('<3i3f',*ints('body'),*floats('bodyangle')))
                    original.i(body+0x1c,ints('height')[0])
                    lean=floats('lean');original.f(car+0xc18,lean[0]);original.f(car+0xc20,lean[1])
                    for off,value in zip((0xac,0xb0),ints('offset')):original.i(car+off,value)
                    original.i(cam+0x2c,-1 if ints('snap')[0] else view);original.i(cam+0xae4,view)
                    original.run(0x13690 if view==2 else 0x13bcc)
                    expected=list(struct.unpack('<3i3f',original.u.mem_read(cam+0x48,24)))
                    actual=ints('eye')+[struct.unpack('<f',struct.pack('<f',x))[0] for x in floats('angle')]
                    error=[abs(x-y) for x,y in zip(actual,expected)];maximum=list(map(max,maximum,error))
                    assert not any(error[:3]) and max(error[3:])<=1e-6,(mode,view,error)
                    exact+=not any(error)
            shot=(folder/'scene.ppm').read_bytes();magic,dim,level,pixels=shot.split(b'\n',3)
            w,h=map(int,dim.split());assert magic==b'P6' and level==b'255' and len(pixels)==w*h*3
            assert len(set(zip(pixels[::3],pixels[1::3],pixels[2::3])))>32
            result=dict(mode=mode,view=view,updates=len(lines),original_compared=len(lines) if view in (2,4) else 0,
                        exact=exact,max_difference=maximum,image_sha256=hashlib.sha256(shot).hexdigest())
            if mode=='opengl':assert result['image_sha256']==next(r['image_sha256'] for r in results if r['mode']=='metal' and r['view']==view)
            results.append(result);print(mode,view,'PASS',exact,maximum,flush=True)
    for mode in ('256','65k','metal','opengl'):
        assert len({r['image_sha256'] for r in results if r['mode']==mode})==4
    (a.output/'results.json').write_text(json.dumps(dict(scope=__doc__,binary_sha256=hashlib.sha256(a.binary.read_bytes()).hexdigest(),
        original_sha256=digest,results=results),indent=2)+'\n')

if __name__=='__main__':main()
