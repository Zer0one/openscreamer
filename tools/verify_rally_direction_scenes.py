"""Compare direction sprites with installed race frames on either side of the authored radius."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile


def sprite_matcher(assets,scale,render,sprite,anchor,track=3):
    rgb565=render!='256'
    raw=(assets/f"GAME{2 if rgb565 else 1}/GAME{'H' if scale==2 else 'L'}.SPR").read_bytes()
    header,stride=(12,24) if rgb565 else (8,20)
    ox,oy,width,height,offset=struct.unpack_from('<iiIII',raw,header+stride*sprite)
    count=struct.unpack_from('<I',raw)[0]
    bank=struct.unpack_from('<I',raw,4)[0] if rgb565 else 0
    palette=header+stride*count
    bitmap=palette+512*bank+offset
    if rgb565:
        palid=struct.unpack_from('<I',raw,header+stride*sprite+20)[0]
        def color(idx):
            word=struct.unpack_from('<H',raw,palette+512*palid+idx*2)[0]
            r,g,b=word>>11,word>>5&63,word&31
            return bytes(((r<<3)|(r>>2),(g<<2)|(g>>4),(b<<3)|(b>>2)))
    else:
        pal=(assets/f'MAP{track}1/MAP{track}.COL').read_bytes()
        def color(idx):return bytes(v<<2|v>>4 for v in pal[idx*3:idx*3+3])
    x0=((320-(width//scale+ox//scale))//2-(ox//scale)//2)*scale+ox
    y0=anchor*scale+oy
    drawn=height
    if render=='3dfx':
        drawn=int(height*1.2+.499)
        y0=int(anchor*scale*1.2+.499)+int(oy*1.2+.499)
    def match(pixels,w):
        hit=total=0
        for y in range(drawn):
            sy=(((y+1)*(((height-1)<<16)//drawn))>>16) if drawn!=height else y
            for x in range(width):
                index=raw[bitmap+sy*width+x]
                if not index:continue
                offset=3*((y0+y)*w+x0+x)
                hit+=pixels[offset:offset+3]==color(index)
                total+=1
        return hit,total
    return match


def check(args,profile):
    resolution,render,backend=profile
    root=args.output/'-'.join(profile)
    root.mkdir(parents=True,exist_ok=True)
    cli=['-renderer','3dfx'] if render=='3dfx' else ['-colors',render]
    scale=1 if resolution=='low' else 2
    assets=Path('build/assessment/series/rally-dec')
    kind=struct.unpack_from('<i',(assets/'MAP3/MAP3DIR.SPL').read_bytes(),20)[0]
    sprite=23+kind
    check_pixels=sprite_matcher(assets,scale,render,sprite,50)
    scores=[]
    with tempfile.TemporaryDirectory() as home:
        for frames in (150,210):
            pic=root/f'{frames}.ppm'
            with (root/f'{frames}.log').open('w') as log:
                subprocess.run([args.binary.resolve(),'-game','3','-data',args.data.resolve(),'-home',home,
                                '-res',resolution,'-backend',backend,*cli,'build/dec/MAP3','3','--shot',
                                pic.resolve(),'10','850','0'],check=True,env=dict(os.environ,SDL_VIDEODRIVER='dummy',
                                SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_RALLY_RUN=str(frames),OS_RALLY_RACE='1'),
                                stdout=log,stderr=subprocess.STDOUT,timeout=60)
            _,dims,_,pixels=pic.read_bytes().split(b'\n',3)
            w,h=map(int,dims.split())
            hit,total=check_pixels(pixels,w)
            scores.append(hit)
    assert scores[1]==total and scores[0]<total//2,(profile,scores,total)
    return dict(profile=profile,sprite=sprite,prior=scores[0],visible=scores[1],opaque_pixels=total)


def all_circuits(args,profiles):
    import csv
    assets=Path('build/assessment/series/rally-dec')
    result={}
    for track,first in enumerate((235,346,191,222,191,313,None),1):
        marks=(assets/f'MAP{track}/MAP{track}DIR.SPL').read_bytes()
        cx,cz,kind=struct.unpack_from('<iii',marks,12)
        for res,render,backend in profiles:
            flags=['-renderer','3dfx'] if render=='3dfx' else ['-colors',render]
            matcher=sprite_matcher(assets,2 if res=='high' else 1,render,23+kind,50,track)
            case=f'{track}/{res}-{render}-{backend}'
            checks=[]
            # On the bonus track the supplied first marker lies outside the
            # normal AI trajectory. Check the actual recorded distance there.
            for steps in ((first-1,first) if first else (350,8900)):
                with tempfile.TemporaryDirectory() as t:
                    tmp=Path(t);pic=tmp/'race.ppm';trace=tmp/'positions.csv'
                    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                             OS_RALLY_RUN=str(steps),OS_RALLY_RACE='1',OS_RALLY_TRACE=str(trace))
                    subprocess.run([args.binary.resolve(),'-game','3','-home',tmp,'-data',args.data.resolve(),
                            '-res',res,'-backend',backend,*flags,f'build/dec/MAP{track}',str(track),'--shot',
                            pic,'10','850','0'],env=env,capture_output=True,timeout=90,check=True)
                    with trace.open() as stream:
                        distances=[(int(r['x'])-cx)**2+(int(r['z'])-cz)**2 for r in csv.DictReader(stream)]
                    assert len(distances)==steps
                    want=distances[-1]<8000**2
                    assert want==(first==steps) and min(distances[:-1])>=8000**2,(case,steps)
                    _,dims,_,pixels=pic.read_bytes().split(b'\n',3)
                    hits,total=matcher(pixels,int(dims.split()[0]))
                    assert (hits==total if want else hits<total//2),(case,steps,want,hits,total)
                    checks.append(dict(frame=steps,visible=want,matching_pixels=hits,sprite_pixels=total,
                                       squared_distance=distances[-1],minimum_squared_distance=min(distances)))
            result[case]=checks
        print('course',track,'verified',flush=True)
    args.output.mkdir(parents=True,exist_ok=True)
    (args.output/'all-scenes.json').write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,required=True)
    p.add_argument('--data',type=Path,required=True)
    p.add_argument('--output',type=Path,default=Path('build/verification/rally-f2/direction-signs/installed'))
    p.add_argument('--all-tracks',action='store_true')
    args=p.parse_args()
    profiles=[(r,c,'metal') for c in ('65k','256') for r in ('low','high')]
    profiles.extend(('high','3dfx',b) for b in ('metal','opengl'))
    if args.all_tracks:
        all_circuits(args,profiles)
        raise SystemExit(0)
    results=[]
    for profile in profiles:
        results.append(check(args,profile));print(results[-1],flush=True)
    (args.output/'scenes.json').write_text(json.dumps(results,indent=2)+'\n')
