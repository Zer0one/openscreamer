"""Open Rally High Scores via Options and compare the visible table before and after a race."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from verify_rally_time_attack_finish import scores

def table_region(path):
    _,dim,maxval,pixels=path.read_bytes().split(b'\n',3)
    w,h=map(int,dim.split());assert maxval==b'255' and len(pixels)==w*h*3
    # Include the rows only. The filters and blinking selection are outside this crop.
    scale=w//320
    data=b''.join(pixels[(y*w+45*scale)*3:(y*w+290*scale)*3] for y in range(121*scale,min(h,180*scale)))
    return hashlib.sha256(data).hexdigest()

def verify(binary,data,out,res,col,backend):
    out.mkdir(parents=True,exist_ok=True);entry='DDDDE'+'D'*8+'E'
    with tempfile.TemporaryDirectory() as temp:
        root=Path(temp);home=root/'home';home.mkdir()
        def boot(label,keys):
            shots=root/label;shots.mkdir()
            env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_RALLY_NAME_TRACE='1',
                     OS_RALLY_MENU_SCREENSHOTS=str(shots),OS_RALLY_MENU_SCRIPT=keys,
                     OS_RALLY_FAST_RACE='1',OS_ONETHREAD='1',OS_NOINTRO='1')
            cmd=[binary,'-game','3','-home',home,'-data',data,'-res',res,'-backend',backend,
                 *(['-renderer',col] if col=='3dfx' else ['-colors',col])]
            with (out/(label+'.log')).open('w') as log:subprocess.run(cmd,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=150,check=True)
            return sorted(shots.glob('*-page4.ppm'))
        empty=boot('empty','abcE'+entry+'XQ')[0];pristine=table_region(empty)
        boot('race','EEEE'+'RREQ')
        profile=home/'openscreamer.rally.profile'
        best=scores(profile,1,2,False)[0];assert best[1]=='ABC'
        screens=boot('with-record',entry+'D'*14+'U'*14+'REXQ')
        ranked=table_region(screens[0]);bottom=table_region(screens[14])
        assert ranked!=pristine and ranked!=bottom and ranked==table_region(screens[28])
        (out/'ranked.ppm').write_bytes(screens[0].read_bytes())
        # Right, Enter selects championship. ESC stores the filter and returns to Options.
        byte=profile.read_bytes();idx=0x5c//4
        word=struct.unpack_from('<I',byte,6140+0x5c)[0]
        assert ((word^idx)-idx*(0x104f1+0x1b))&0xffffffff==1
        after=boot('restart',entry+'Q');assert table_region(after[0])==pristine
        return dict(best=best,ranked=ranked,empty=pristine,bottom=bottom,restarted=True)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('binary','data','output'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();report={}
    for r,c,b in [(r,c,'metal') for c in ('256','65k') for r in ('low','high')]+[('high','3dfx',b) for b in ('metal','opengl')]:
        key=f'{r}-{c}-{b}';report[key]=verify(a.binary.resolve(),a.data.resolve(),a.output.resolve()/key,r,c,b);print(key,report[key]['best'],flush=True)
    (a.output/'routes.json').write_text(json.dumps(report,indent=2)+'\n')
