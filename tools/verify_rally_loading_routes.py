"""Compare loading-screen frames from normal game entry with the packed art and original font renderer."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from verify_rally_loading import ASSETS,fixture
from verify_rally_clock_pixels import reference
from verify_rally_dos_profile_routes import crypt, OFFSET, SIZE


def background(track,scale):
    data=(ASSETS/'GRAF2'/f'LOAD_{track}{"H" if scale==2 else "L"}.BKK').read_bytes()
    w,h,n=struct.unpack_from('<3I',data,8)
    assert (w,h,n)==(320*scale,200*scale,64000*scale*scale)
    pal=[]
    for v, in struct.iter_unpack('<H',data[24:536]):
        r,g,b=v>>11,v>>5&63,v&31
        pal.append(bytes([r<<3|r>>2,g<<2|g>>4,b<<3|b>>2]))
    return bytearray(b''.join(pal[k] for k in data[536:]))


def stretched(picture):
    """Rows chosen by the STRT3FX sprite writer for 400 lines on 480."""
    step=(399<<16)//480
    return bytearray(b''.join(picture[1920*((y+1)*step>>16):][:1920] for y in range(480)))


def verify(binary,data,out):
    oracle=json.loads(Path('build/verification/rally-f2/loading-original.json').read_text())
    result={}
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        home=root/'prime';home.mkdir()
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1')
        def run(cmd,e):
            proc=subprocess.run(cmd,env=dict(env,**e),capture_output=True,text=True,timeout=100,check=True)
            return proc.stdout+proc.stderr
        run([binary,'-game','3','-data',data,'-home',home,'-colors','256'],{'OS_RALLY_MENU_SCRIPT':'abcEQ'})
        defaults=crypt((home/'openscreamer.rally.profile').read_bytes()[OFFSET:OFFSET+SIZE],False)
        media=root/'game';media.mkdir()
        for src in data.iterdir():
            if src.name.upper()!='CONFIG':(media/src.name).symlink_to(src)
        cfg=media/'CONFIG';cfg.mkdir()
        for src in (data/'CONFIG').iterdir():
            if src.name.upper()!='CHOICE.DAT':(cfg/src.name).symlink_to(src)
        indexed=fixture()
        profiles=[('rally','low','256'),('STARTH','high','256'),('START65L','low','65k'),('START65H','high','65k'),('rally-3dfx','high','3dfx')]
        order=(3,4,5,6,2,1,7)
        for name,res,colour in profiles:
            scale=1 if res=='low' else 2
            for backend in (('metal','opengl') if colour=='3dfx' else ('metal',)):
                tag=name+'-'+backend
                cases=[(t,1,'EEEE') for t in order]+[(3,0,'DEEEEE'),(4,2,'DDEEEEE'),(5,3,'DDEEEERE'),(3,4,'RRREEEEEEEEE')]
                for track,category,keys in cases:
                    unique=f'{tag}-{track}-{category}'
                    home=root/unique;home.mkdir()
                    original=bytearray(defaults)
                    for group in range(105):
                        pos=0x9f4+300*group
                        original[pos:pos+4]=indexed[pos:pos+4]
                        original[pos+60:pos+64]=indexed[pos+60:pos+64]
                    struct.pack_into('<I',original,0x1c,order.index(track))
                    struct.pack_into('<I',original,0x24,4)
                    struct.pack_into('<I',original,0x40,1)
                    (cfg/'CHOICE.DAT').write_bytes(crypt(original,True))
                    path=home/'loading.ppm'
                    e=dict(OS_RALLY_MENU_SCRIPT=keys,OS_RALLY_LOADING_CAPTURE=str(path),
                           OS_RALLY_RACE_CAPTURE=str(home/'race.ppm'),OS_RALLY_FRAMES='1',
                           OS_RALLY_NAME_TRACE='1')
                    if category==4:e['OS_RALLY_BATTLE_CAPTURE']=e['OS_RALLY_RACE_CAPTURE']
                    cmd=[binary,'-game','3','-data',media,'-home',home,'-res',res,'-backend',backend]
                    cmd+=['-renderer','3dfx'] if colour=='3dfx' else ['-colors',colour]
                    log=run(cmd,e)
                    assert path.exists() and (home/'race.ppm').exists(),(unique,log[-1200:])
                    lines=oracle[name][f'{track}/{category}/1']
                    frame=path.read_bytes().split(b'\n',3)
                    glide=colour=='3dfx'
                    rows=480 if glide else 200*scale
                    assert frame[1]==f'{320*scale} {rows}'.encode()
                    expected=background(track,scale)
                    if glide:expected=stretched(expected)
                    # GRAF2 supplies an RGB565 backdrop and font palette on the
                    # macOS menu surface. Run the matching DOS 565 blitter at the
                    # coordinates submitted by this particular DOS edition.
                    writer='rally-3dfx' if glide else 'START65L' if scale==1 else 'START65H'
                    pixels=reference(writer,scale,True,glide,False,loading=lines)
                    for pos,col in pixels:
                        expected[3*pos:3*pos+3]=bytes(col)
                    if frame[3]!=expected:
                        indices=[i for i,(x,y) in enumerate(zip(frame[3],expected)) if x!=y]
                        bounds=(indices[0]//3%(320*scale),indices[0]//3//(320*scale))
                        raise AssertionError((unique,'different RGB channels',len(indices),'first pixel',bounds,lines,log[-400:]))
                    result[unique]=dict(text_pixels=len(pixels),rgb_sha256=hashlib.sha256(expected).hexdigest())
                print(tag,len(cases),flush=True)
    out.parent.mkdir(parents=True,exist_ok=True)
    out.write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'))
    p.add_argument('--data',type=Path,default=Path('build/assessment/series/rally-cd'))
    p.add_argument('--output',type=Path,default=Path('build/verification/rally-f2/loading-routes.json'))
    a=p.parse_args()
    verify(a.binary.resolve(),a.data.resolve(),a.output)
