"""Finish each league through the installed race and check award screens and persisted unlocks."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import zlib


def run(args,edition,backend):
    render=['-renderer','3dfx'] if edition=='STRT3FX' else ['-colors','65k' if '65' in edition else '256']
    res='low' if edition in ('STARTL','START65L') else 'high'
    flags=['-game','3','-data',args.data.resolve(),'-res',res,'-backend',backend,*render]
    results=[]
    root=args.output.parent/(edition+'-'+backend)
    root.mkdir(exist_ok=True,parents=True)
    with tempfile.TemporaryDirectory() as d:
        home=Path(d);profile=home/'openscreamer.rally.profile'
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',OS_ONETHREAD='1',OS_RALLY_NAME_TRACE='1')
        def boot(keys,**extra):
            opts=dict(env,OS_RALLY_MENU_SCRIPT=keys,**extra)
            process=subprocess.run([args.binary.resolve(),*flags,'-home',home],env=opts,capture_output=True,check=True,text=True,timeout=100)
            return [int(x) for x in re.findall(r'Rally name route: page=(\d+)',process.stdout)],process.stdout
        boot('abcEQ')
        template=profile.read_bytes()
        for level in range(4):
            for loss in (False,True):
                rounds=4+level
                team=(level+2)%4
                raw=bytearray(template)
                struct.pack_into('<2I',raw,92,level,3+level)
                struct.pack_into('<8I',raw,116,1,level,rounds-1,team,0,0,0,1)
                struct.pack_into('<4I',raw,148,0 if loss else 25,25 if loss else 0,0,0)
                struct.pack_into('<I',raw,164+12,team)
                struct.pack_into('<I',raw,len(raw)-4,zlib.crc32(raw[:-4]))
                profile.write_bytes(raw)
                opts=dict(OS_RALLY_UTILITY_FIXTURE='1',OS_RALLY_RACE_KEYS='.'*120+'XUE',OS_RALLY_FRAMES='300',
                          OS_RALLY_RACE_CAPTURE=str(home/'race.ppm'))
                # Stop on the report before the prize in winning cases; reopen
                # the installed application to collect that same award once.
                path='loss' if loss else 'win'
                folder=root/str(level)/path
                folder.mkdir(parents=True,exist_ok=True)
                shots=home/'shots';shots.mkdir(exist_ok=True)
                keys='DDEEEEXE.X.EQ' if loss else 'DDEEEEQ'
                pages,log=boot(keys,**opts,OS_RALLY_MENU_SCREENSHOTS=str(shots))
                assert 'Rally Championship abandoned:' in log and 6 in pages,(edition,level,pages,log[-1500:])
                if not loss:
                    interim=profile.read_bytes()
                    assert struct.unpack_from('<2I',interim,92)==(level,level+3)
                    assert struct.unpack_from('<I',interim,2276)[0]==1
                    pages,log=boot('XE.X'+'.'*75+'EQ',OS_RALLY_MENU_SCREENSHOTS=str(shots))
                assert pages[-3:]==[6,19 if loss else 18,10],(level,path,pages,log[-1300:])
                page=19 if loss else 18
                shots_page=sorted(shots.glob(f'*-page{page}.ppm'))
                assert len(shots_page)>=3,(pages,shots_page)
                for idx,shot in enumerate(shots_page):
                    if idx in (0,15,49,len(shots_page)-1):
                        raw=shot.read_bytes()
                        (folder/f'{idx}.ppm').write_bytes(raw)
                        w,h=map(int,raw.split(b'\n',3)[1].split())
                        assert h==(480 if edition=='STRT3FX' else (200 if res=='low' else 400))
                awarded=profile.read_bytes()
                assert struct.unpack_from('<I',awarded,2276)[0]==0
                expected=(level,3+level) if loss else (min(level+1,3),level+4)
                assert struct.unpack_from('<2I',awarded,92)==expected,(level,loss,expected)
                cars=struct.unpack_from('<4I',awarded,100)
                assert list(cars)==[int(not loss and level==3 and i==team) for i in range(4)]
                restart,_=boot('EQ')
                assert restart[:2]==[0,8] and profile.read_bytes()==awarded,(restart,level)
                results.append(dict(league=level,outcome=path,pages=pages,unlocks=expected,cars=cars,size=[w,h]))
                for shot in shots.glob('*.ppm'):shot.unlink()
    return results


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,default=Path('/Users/andrea/Retro/Apps/OpenScreamer/OpenScreamer.app/Contents/MacOS/openscreamer'))
    p.add_argument('--data',type=Path,default=Path('/Users/andrea/Retro/Apps/OpenScreamer/screamerrally'))
    p.add_argument('--output',type=Path,default=Path('build/verification/rally-f2/league-prize/installed/results.json'))
    p.add_argument('--edition',action='append')
    a=p.parse_args()
    rows={}
    for edition in a.edition or ('STARTL','STARTH','START65L','START65H','STRT3FX'):
        for backend in ('metal','opengl') if edition=='STRT3FX' else ('metal',):
            rows[edition+'-'+backend]=run(a,edition,backend)
            print(edition,backend,len(rows[edition+'-'+backend]),flush=True)
    a.output.write_text(json.dumps(dict(binary_sha256=hashlib.sha256(a.binary.read_bytes()).hexdigest(),profiles=rows),indent=2)+'\n')
