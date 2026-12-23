"""Compare all four countdown sprites and their removal in live Rally race framebuffers."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from verify_rally_direction_scenes import sprite_matcher


def check(args,res,render,backend):
    scale=2 if res=='high' else 1
    masks=[sprite_matcher(args.assets,scale,render,i,60) for i in range(47,51)]
    options=['-res',res,'-backend',backend,'-renderer' if render=='3dfx' else '-colors',render]
    result=[]
    with tempfile.TemporaryDirectory() as tmp:
        home=Path(tmp);shot=home/'frame.ppm'
        # Select at both sides of the four transitions, accumulating the game clock in float32.
        clock=0.
        for frame in range(1,103):
            clock=struct.unpack('<f',struct.pack('<f',clock+.04))[0]
            if frame not in (1,24,25,26,49,50,51,74,75,76,99,100,101):continue
            env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                     OS_RALLY_RACE='1',OS_RALLY_RUN=str(frame))
            run=subprocess.run([args.binary.resolve(),'-game','3','-data',args.data.resolve(),'-home',home,
                                *options,'build/dec/MAP3','3','--shot',shot,'10','850','0'],
                               env=env,capture_output=True,text=True,timeout=60)
            assert run.returncode==0 and f'frames={frame} ' in run.stdout,run.stderr[-500:]
            _,dims,_,pixels=shot.read_bytes().split(b'\n',3)
            matches=[mask(pixels,int(dims.split()[0])) for mask in masks]
            expected=int(clock) if clock<4 else None
            for sprite,(hit,count) in enumerate(matches):
                assert count>0 and (hit==count)==(expected==sprite),(res,render,backend,frame,clock,matches)
            result.append(dict(frame=frame,seconds=clock,sprite=47+expected if expected is not None else None,
                               matching_pixels=[hit for hit,_ in matches],opaque_pixels=[total for _,total in matches]))
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','data','assets','output'):p.add_argument('--'+key,required=True,type=Path)
    args=p.parse_args();data={}
    for colour in ('256','65k','3dfx'):
        for res in (('high',) if colour=='3dfx' else ('low','high')):
            for back in (('metal','opengl') if colour=='3dfx' else ('metal',)):
                key='-'.join((res,colour,back))
                data[key]=check(args,res,colour,back)
                print(key,len(data[key]),flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(dict(binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(),
                                          profiles=data),indent=2)+'\n')
