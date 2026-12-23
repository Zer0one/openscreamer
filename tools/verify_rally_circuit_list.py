"""Compare the release circuit list against original DOS frames for all seven shared slots."""
import argparse
from array import array
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from verify_rally_dos_profile_routes import crypt


def unlocked_media(tmp, data, choice, count=7, slot=0):
    media=tmp/'media'
    media.mkdir()
    for source in data.resolve().iterdir():
        if source.name.upper()!='CONFIG':(media/source.name).symlink_to(source)
    config=media/'CONFIG'
    config.mkdir()
    for source in (data.resolve()/'CONFIG').iterdir():
        if source.name.upper()!='CHOICE.DAT':(config/source.name).symlink_to(source)
    decoded=bytearray(crypt(choice.read_bytes(),False))
    struct.pack_into('<I',decoded,0x1c,slot)
    struct.pack_into('<I',decoded,0x24,count-3)
    (config/'CHOICE.DAT').write_bytes(crypt(decoded,True))
    return media


def compare(ppm, dos, width, height):
    _,size,_,rgb=ppm.read_bytes().split(b'\n',3)
    assert tuple(map(int,size.split()))==(width,height)
    expected=array('H',dos.read_bytes())
    assert len(expected)*3==len(rgb)==width*height*3
    x0=width*3//8
    areas=[[0,0,0],[0,0,0],[0,0,0]]
    for i,word in enumerate(expected):
        r,g,b=word>>11,word>>5&63,word&31
        err=abs(rgb[3*i]-(r<<3|r>>2))+abs(rgb[3*i+1]-(g<<2|g>>4))+abs(rgb[3*i+2]-(b<<3|b>>2))
        area=areas[0 if i//width<height*29//200 else 1 if i%width<x0 else 2]
        area[0]+=err
        area[1]+=err==0
        area[2]+=1
    return {key:dict(mean_rgb=round(total/(3*count),3),exact=exact,pixels=count)
            for key,(total,exact,count) in zip(('heading','list','thumbnail'),areas)}


def selected_thumbnail(ppm, dos, row, scale, glide, sprite):
    """Measure the selected list icon allowing one pixel of animation rounding."""
    _,_,_,rgb=ppm.read_bytes().split(b'\n',3)
    expected=array('H',dos.read_bytes())
    w,h=row['width'],row['height']
    slot=row['slot']
    if 'sprites' in row:
        x,y,icon=row['sprites'][slot]
        assert icon in (64+slot,71+slot)
    else:
        x,y=(int(v*scale) for v in row['positions'][slot])
        icon=(64 if row['ticks']&32 else 71)+slot
    ox,oy,sw,sh=struct.unpack_from('<iiII',sprite,12+24*icon)
    x+=ox
    if glide:
        physical=lambda n:int(n*1.2+.499)
        y=physical(y)+physical(oy)
        sh=physical(sh)
    else:y+=oy
    # Stay inside the viewport for every offset as the left column scrolls.
    best=None
    for dy in (-1,0,1):
        for dx in (-1,0,1):
            total=count=0
            for py in range(max(y+2,h*29//200+2),min(h-2,y+sh-2),2):
                for px in range(max(2,x+2),min(w-2,x+sw-2),2):
                    c=expected[py*w+px];r,g,b=c>>11,c>>5&63,c&31
                    k=3*((py+dy)*w+px+dx)
                    total+=abs(rgb[k]-(r<<3|r>>2))+abs(rgb[k+1]-(g<<2|g>>4))+abs(rgb[k+2]-(b<<3|b>>2))
                    count+=1
            assert count>20
            score=(total/(count*3),dx,dy)
            if best is None or score<best:best=score
    return dict(mean_rgb=round(best[0],3),shift=list(best[1:]),sprite=icon)


def run(args, media, root, edition, backend):
    res='low' if edition in ('STARTL','START65L') else 'high'
    colour='65k' if '65' in edition else '256'
    mode=['-renderer','3dfx'] if edition=='STRT3FX' else ['-colors',colour]
    ref=args.reference/edition
    rows=json.loads((ref/'list.json').read_text())
    assert [r['slot'] for r in rows]==list(range(7))
    keys='EU'
    compare_at=[]
    for row in rows:
        if row['slot']:
            keys+='D'
        # Motion may converge to neighbouring subpixels at different DOS frame rates.
        # Compare the same blink phase once the list and thumbnail have come to rest.
        ticks=2 if row['slot']==0 else 32
        wait=112
        selected = (row['sprites'][row['slot']][2] == 64+row['slot']
                    if 'sprites' in row else bool(row['ticks']&32))
        while bool((ticks+wait*2)&32)!=selected:
            wait+=1
        keys+='.'*wait
        compare_at.append(len(keys))
        keys+='.'*16
    keys+='DEX'+'X'+'DDE'+'XRE'+'EEEEEEE'+'XQ'
    with tempfile.TemporaryDirectory(dir=root) as d:
        case=Path(d)
        shots=case/'shots'
        shots.mkdir()
        cmd=[args.binary.resolve(),'-game','3','-data',media,'-home',case,'-res',res,'-backend',backend,*mode]
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                 OS_RALLY_NAME_TRACE='1',OS_NOINTRO='1',OS_RALLY_MENU_SCRIPT=keys,
                 OS_RALLY_MENU_SCREENSHOTS=str(shots))
        start=subprocess.run(cmd,env=env,check=True,capture_output=True,text=True,timeout=140)
        visits=[tuple(map(int,m)) for m in re.findall(r'Rally circuit: page=(\d+) slot=(\d+) track=(\d+)',start.stdout)]
        assert visits==[(8,0,3),(8,6,7),(9,6,7),(8,6,7)],(visits,start.stdout[-2000:])
        out={}
        sprite=(args.assets/('MENU'+('L' if res=='low' else 'H')+'.SPR')).read_bytes()
        for at,row in zip(compare_at,rows):
            shot=shots/f'{at:03}-page8.ppm'
            dest=args.output.parent/'frames'/(edition+'-'+backend)
            dest.mkdir(exist_ok=True,parents=True)
            (dest/f'{row["slot"]}.ppm').write_bytes(shot.read_bytes())
            original=ref/str(row['slot'])/'dos.rgb565'
            result=compare(shot,original,row['width'],row['height'])
            scale=row['width']//320
            def icon(frame):
                return selected_thumbnail(frame,original,row,scale,edition=='STRT3FX',sprite)
            selected=icon(shot)
            opposite=icon(shots/f'{at+16:03}-page8.ppm')
            result['selected']=selected
            result['other_phase']=opposite['mean_rgb']
            # Allow half a 5-bit channel step over the icon, including backdrop
            # texels which stay fixed as the sprite shifts by one pixel.
            assert selected['mean_rgb'] < 4 and opposite['mean_rgb'] > selected['mean_rgb']+8,(edition,row['slot'],result)
            assert result['thumbnail']['mean_rgb']<1 and result['heading']['mean_rgb']<1,result
            out[str(row['slot'])]=result
        return dict(callback=rows[0]['callback'],visits=visits,frames=out)


def verify_limits(binary, data, choice, edition, backend):
    res='low' if edition in ('STARTL','START65L') else 'high'
    mode=['-renderer','3dfx'] if edition=='STRT3FX' else ['-colors','65k' if '65' in edition else '256']
    result={}
    for count in range(3,8):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            media=unlocked_media(root,data,choice,count,count-1)
            cmd=[binary,'-game','3','-data',media,'-home',root,'-res',res,'-backend',backend,*mode]
            env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                     OS_NOINTRO='1',OS_RALLY_NAME_TRACE='1',OS_RALLY_MENU_SCRIPT='EDRLEXUEXXDDEQ')
            log=subprocess.run(cmd,env=env,capture_output=True,text=True,check=True,timeout=60).stdout
            visits=[tuple(map(int,m)) for m in re.findall(r'Rally circuit: page=(\d+) slot=(\d+) track=(\d+)',log)]
            assert [v[:2] for v in visits]==[(8,count-1),(8,count-1),(8,count-2),(9,count-2)],(count,visits,log[-1500:])
            result[count]=visits
    return result


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','data','reference','choice','output'):p.add_argument('--'+key,type=Path,required=True)
    p.add_argument('--limits-only',action='store_true')
    p.add_argument('--assets',type=Path,default=Path('build/assessment/series/rally-dec/GRAF2'))
    p.add_argument('--edition',choices=['STARTL','STARTH','START65L','START65H','STRT3FX'],action='append')
    args=p.parse_args()
    args.output.parent.mkdir(exist_ok=True,parents=True)
    report={'binary_sha256':hashlib.sha256(args.binary.read_bytes()).hexdigest(),'profiles':{}}
    with tempfile.TemporaryDirectory() as d:
        root=Path(d)
        media=unlocked_media(root,args.data,args.choice)
        for edi in args.edition or ('STARTL','STARTH','START65L','START65H','STRT3FX'):
            for backend in ('metal','opengl') if edi=='STRT3FX' else ('metal',):
                row={} if args.limits_only else run(args,media,root,edi,backend)
                row['unlock_limits']=verify_limits(args.binary.resolve(),args.data,args.choice,edi,backend)
                report['profiles'][edi+'-'+backend]=row
                print(edi,backend,list(row),flush=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
