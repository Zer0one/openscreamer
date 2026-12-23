"""Reach Free Driving from its garage and check all five sector labels in both columns."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile


def labels(pic,res,render):
    assets=Path('build/assessment/series/rally-dec')
    wide=res=='high'
    high=render!='256'
    font=(assets/f"GAME{2 if high else 1}/GAME{'H' if wide else 'L'}.FNT").read_bytes()
    nfont=font[0]
    heads=[struct.unpack_from('<3i',font,1+32*i) for i in range(nfont)]
    start=1+32*nfont
    shapes=[]
    for _,_,size in heads:
        shapes.append([struct.unpack_from('<ii',font,start+8*i) for i in range(size)])
        start+=8*size
    palette=start+4
    glyphs=palette+(512 if high else 0)
    raw_palette=(assets/'MAP31/MAP3.COL').read_bytes()
    _,dims,_,actual=pic.read_bytes().split(b'\n',3);w,h=map(int,dims.split());scale=w//320
    rows,first,_=heads[3]
    hits=0
    for i in range(5):
        xsize,offset=shapes[3][ord('A')+i-first]
        xstep=(xsize+1)//2
        y0=(56+8*i)*scale
        if render=='3dfx':y0=int(y0*1.2+.499)
        for x0 in [8*scale,261*scale]:
            for y in range(rows):
                for x in range(xsize):
                    value=font[glyphs+offset+y*xstep+x//2]
                    shade=value&15 if x&1 else value>>4
                    if not shade:continue
                    index=3*16+shade
                    if high:
                        word=struct.unpack_from('<H',font,palette+index*2)[0]
                        r,g,b=word>>11,word>>5&63,word&31
                        rgb=bytes(((r<<3)|(r>>2),(g<<2)|(g>>4),(b<<3)|(b>>2)))
                    else:rgb=bytes(c<<2 for c in raw_palette[3*index:3*index+3])
                    at=3*((y+y0)*w+x0+x)
                    assert actual[at:at+3]==rgb,(res,render,i,x0,x,y,rgb,actual[at:at+3])
                    hits+=1
    return hits


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,required=True)
    p.add_argument('--data',type=Path,required=True)
    p.add_argument('--regular',action='store_true',help='Start Time Attack with the regular lap clocks')
    p.add_argument('--output',type=Path,default=Path('build/verification/rally-f2/free-sectors/installed'))
    args=p.parse_args();report=[]
    profiles=[(r,c,'metal') for c in ('65k','256') for r in ('low','high')]
    for res,render,backend in profiles+[('high','3dfx',b) for b in ('metal','opengl')]:
        dst=args.output.resolve()/f'{res}-{render}-{backend}';dst.mkdir(parents=True,exist_ok=True)
        pic=dst/('garage-regular.ppm' if args.regular else 'garage-free.ppm')
        log=dst/('regular.log' if args.regular else 'route.log')
        flags=['-renderer','3dfx'] if render=='3dfx' else ['-colors',render]
        with tempfile.TemporaryDirectory() as home,log.open('w') as f:
            env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                     OS_RALLY_NAME_TRACE='1',OS_NOINTRO='1',OS_RALLY_AUTOPILOT='1',OS_RALLY_FRAMES='8',
                     OS_RALLY_MENU_SCRIPT='abcEDDEEEEEQ' if args.regular else 'abcEDDEEEEREQ',
                     OS_RALLY_RACE_CAPTURE=str(pic))
            subprocess.run([args.binary.resolve(),'-game','3','-data',args.data.resolve(),'-home',home,
                            '-res',res,'-backend',backend,*flags],env=env,stdout=f,stderr=subprocess.STDOUT,
                           timeout=60,check=True)
        assert 'Rally driving: track=3' in log.read_text() and pic.is_file()
        report.append(dict(res=res,render=render,backend=backend))
        if not args.regular:
            assert 'page=15' in log.read_text()
            report[-1]['matching_label_pixels']=labels(pic,res,render)
        print(report[-1],flush=True)
    (args.output/('regular-scenes.json' if args.regular else 'scenes.json')).write_text(json.dumps(report,indent=2)+'\n')
