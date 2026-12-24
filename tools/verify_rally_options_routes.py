"""Check the original fresh Options, a changed profile and the active Arcade grid from the installed game."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from verify_rally_clock_pixels import reference


def run(args,res,col,backend,defaults,images):
    tag=f'{res}-{col}-{backend}'
    render=['-renderer',col] if col=='3dfx' else ['-colors',col]
    with tempfile.TemporaryDirectory() as temp:
        home=Path(temp)
        shots=home/'shots'
        shots.mkdir()
        cmd=[args.binary.resolve(),'-game','3','-data',args.data.resolve(),'-home',home,'-res',res,'-backend',backend,*render]
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1',
                 OS_RALLY_GRID_TRACE='1',OS_RALLY_NAME_TRACE='1',OS_RALLY_FRAMES='3',
                 OS_RALLY_RACE_CAPTURE=str(home/'grid.ppm'))
        def boot(keys,capture=False):
            launch=dict(env,OS_RALLY_MENU_SCRIPT=keys)
            if capture:
                launch['OS_RALLY_MENU_SCREENSHOTS']=str(shots)
            game=subprocess.run(cmd,env=launch,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=100)
            assert game.returncode==0,game.stdout[-1000:]
            return game.stdout
        def grid(skill,factor):
            text=boot('EEEEQ')
            cars=re.findall(r'Rally grid: track=3 mode=1 entrant=(\d+) ghost=0 .* skill=(\d+) damage=(\S+)',text)
            assert [(int(i),int(s),float(f)) for i,s,f in cars]==[(i,skill,factor) for i in range(6)],(tag,cars)
        boot('abcEQ')
        grid(1,0)
        # Start at Options, select Pro, then turn on damage. Both toggles
        # go through the ordinary menu before restarting the application.
        start='UE'
        keys=start+'DDDE'+'DDDE'
        boot(keys+'Q',True)
        def compare(n,selected,values):
            file=shots/f'{n:03d}-page20.ppm'
            header,dims,depth,pixels=file.read_bytes().split(b'\n',3)
            width,height=map(int,dims.split())
            assert header==b'P6' and depth==b'255' and width in (320,640)
            glide=col=='3dfx'
            assert height==(480 if glide else 5*width//8)
            key=(width,glide,selected,tuple(values))
            if key not in images:
                exe='rally-3dfx' if glide else 'START65L' if width==320 else 'START65H'
                images[key]=reference(exe,width//320,True,glide,False,options=(values,selected))
            drawn=images[key]
            misses=[i for i,rgb in drawn if pixels[3*i:3*i+3]!=rgb]
            assert not misses,(tag,n,len(drawn),len(misses),[(i%width,i//width) for i in misses[:4]])
            return dict(dimensions=[width,height],glyph_pixels=len(drawn),frame_sha256=hashlib.sha256(pixels).hexdigest())
        bases=[121,123,126,130,133,135,137,139]
        normal=[v+b for v,b in zip(defaults,bases,strict=True)]
        before=compare(len(start),0,normal)
        changed=normal.copy()
        changed[3]=132
        changed[6]=138
        after=compare(len(keys),6,changed)
        grid(0,5)
        return dict(before=before,after=after,normal_factors=[0]*6,pro_factors=[5]*6)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for k in ('binary','data','fresh_dos','output'):
        parser.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    args=parser.parse_args()
    dos=json.loads(args.fresh_dos.read_text())
    assert (dos['difficulty'],dos['damage'],dos['track'])==(1,0,3)
    results={}
    images={}
    for col in ('256','65k','3dfx'):
        for res in (('high',) if col=='3dfx' else ('low','high')):
            for backend in (('metal','opengl') if col=='3dfx' else ('metal',)):
                tag=f'{res}-{col}-{backend}'
                results[tag]=run(args,res,col,backend,dos['menu_values'],images)
                print(tag,results[tag],flush=True)
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(dict(binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(),
                                          configurations=results),indent=2)+'\n')
