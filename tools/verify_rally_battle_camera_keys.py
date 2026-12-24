"""Compare real Rally camera input with all five original selectors and both Battle viewports."""
import argparse
import ctypes
import itertools
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

from rally_f0_page_routes import profiles,stack
from rally_f0_replays import Original,u32
from verify_rally_camera_variants import PROFILES


def compare_original(lib):
    report={}
    for name,_,dispatch,*_ in PROFILES:
        exe=Original(name)
        entry=int(exe.functions[dispatch]['calls'][0],16)
        ops=exe.functions[entry]['relocated_operands']
        _,_,mode,current_driver,driver_flags,keys=[int(op['target'],16) for op in ops[:6]]
        cam=stack+0x1000
        machine=exe.machine
        machine.mem_write(current_driver,u32(0))
        if name=='rally-3dfx':
            # Fog hardware upload has no return value consumed by the selector.
            assert set(exe.functions[entry]['calls'])=={'0x5527a'}
            machine.mem_write(0x5527a,b'\xc3')
        count=0
        for player,mask in itertools.product(range(2),range(1024)):
            machine.mem_write(keys,bytes(bool(mask&(1<<k)) for k in range(10)))
            machine.mem_write(cam+0x40,u32(player))
            # Exercise guards independently for single keys. Exhaust simultaneous ownership in Battle.
            scenarios=[(0x40,0)]
            if not mask or mask.bit_count()==1:
                scenarios += list(itertools.product((0,0x80,0x100,0x180),(0,2)))
            for flags,blocked in scenarios:
                machine.mem_write(cam+0xae4,u32(5))
                machine.mem_write(mode,u32(flags))
                machine.mem_write(driver_flags,u32(blocked))
                exe.run(entry,cam,0)
                expected=lib.choose(mask,player,flags,blocked) or 5
                assert int.from_bytes(machine.mem_read(cam+0xae4,4),'little')==expected,(name,player,mask)
                count+=1
        report[name]=dict(entry=hex(entry),cases=count,sha256=profiles[name]['image_sha256'])
    return report


def capture(binary,data,lib,dest,render,backend,res,keys):
    root=dest/f'{render}-{backend}-{res}'
    root.mkdir(parents=True,exist_ok=True)
    shot=root/f'{keys}.ppm'
    with tempfile.TemporaryDirectory() as home:
        env=dict(os.environ,DYLD_INSERT_LIBRARIES=str(lib),OS_TEST_HELD_FKEYS=str(keys),
                 SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1',
                 OS_RALLY_MENU_SCRIPT='XERRREEEEEEEEE',OS_RALLY_ATTRACT_TRACE='1',
                 OS_RALLY_BATTLE_CAPTURE=str(shot),OS_RALLY_FRAMES='12')
        args=['-renderer','3dfx'] if render=='3dfx' else ['-colors',render]
        p=subprocess.run([binary,'-game','3','-home',home,'-data',data,'-res',res,'-backend',backend,*args],
                         env=env,capture_output=True,text=True,check=True,timeout=100)
    (root/f'{keys}.log').write_text(p.stdout+p.stderr)
    views=[int(v) for v in re.findall(r'Rally Battle view: player=\d[^\n]+camera=(\d+)',p.stdout)]
    assert len(views)==2,(views,p.stdout[-800:])
    _,dims,_,pixels=shot.read_bytes().split(b'\n',3)
    w,h=map(int,dims.split())
    assert len(pixels)==w*h*3
    return views,[pixels[:len(pixels)//2],pixels[len(pixels)//2:]]


def keyboard_shim(directory,binary):
    src=directory/'keys.c';lib=directory/'keys.dylib'
    src.write_text("""
#include <SDL.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "screamerrally/sr_race_camera.h"
int choose(unsigned keys,int player,unsigned mode,unsigned flags){return rally_camera_key_view(keys,player,mode,flags);}
static const Uint8 *keyboard(int *count){
    int n;
    const Uint8 *real=SDL_GetKeyboardState(&n);
    static Uint8 keys[SDL_NUM_SCANCODES];
    memcpy(keys,real,sizeof keys);
    const char *keymask=getenv("OS_TEST_HELD_FKEYS");
    unsigned mask=keymask?atoi(keymask):0;
    if(getenv("OS_TEST_MIRROR_KEY"))keys[SDL_SCANCODE_M]=1;
    for(int i=0;i<10;i++)keys[SDL_SCANCODE_F1+i]=!!(mask&(1u<<i));
    if(count)*count=n;
    return keys;
}
__attribute__((used,section("__DATA,__interpose"))) static const struct {
    const void *replacement,*original;
} intercept={keyboard,SDL_GetKeyboardState};
""")
    sdl=shlex.split(subprocess.check_output(['sdl2-config','--cflags','--libs'],text=True))
    subprocess.run(['cc','-dynamiclib','-Iport/src',str(src),*sdl,'-Wl,-headerpad_max_install_names','-o',str(lib)],check=True)
    bundled=binary.resolve().parent.parent/'Frameworks/libSDL2-2.0.0.dylib'
    if bundled.is_file():
        linked=subprocess.check_output(['otool','-L',lib],text=True).splitlines()[1:]
        original=next(line.strip().split(' (')[0] for line in linked if 'libSDL2' in line)
        subprocess.run(['install_name_tool','-change',original,str(bundled),lib],check=True)
        subprocess.run(['codesign','--force','--sign','-',lib],check=True)
    return lib


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,required=True)
    p.add_argument('--data',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args();dest=a.output.resolve();dest.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        lib=keyboard_shim(Path(tmp),a.binary)
        report=compare_original(ctypes.CDLL(str(lib)))
        (dest/'original.json').write_text(json.dumps(report,indent=2)+'\n')
        results={}
        for r,b,res in [('256','metal','low'),('256','metal','high'),('65k','metal','low'),
                        ('65k','metal','high'),('3dfx','metal','high'),('3dfx','opengl','high')]:
            base,original=capture(a.binary.resolve(),a.data.resolve(),lib,dest,r,b,res,0)
            # Select views distinct from the original profile's stored default.
            second_mask,second_view=(32,4) if base[1]==2 else (16,2)
            first_mask,first_view=(8,3) if base[0]==4 else (2,4)
            for mask,wanted,changed in [(second_mask,[base[0],second_view],[False,True]),
                                        (first_mask|second_mask,[first_view,base[1]],[True,False])]:
                views,halves=capture(a.binary.resolve(),a.data.resolve(),lib,dest,r,b,res,mask)
                assert views==wanted,(r,b,res,views,wanted)
                assert [x!=y for x,y in zip(halves,original)]==changed,(r,b,res,changed)
                results[f'{r}-{b}-{res}-{mask}']=views
            print(r,b,res,'passed',flush=True)
        (dest/'integrated.json').write_text(json.dumps(results,indent=2)+'\n')
