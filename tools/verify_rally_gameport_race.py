"""Run a two-player race with calibrated virtual SDL devices in the macOS standalone."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

from verify_rally_input_sampler import VIRTUAL, bindings

SRC = r"""
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
""" + VIRTUAL + r"""
static int devices_count(void){
    static int started;
    if(!started){
        started=1;
        if(!attach(0) || !attach(1))abort();
        int swap=atoi(getenv("RALLY_TEST_AXIS"));
        const int angle=swap?20480:-20480;
        const int dos[4]={28672,angle,28672,-angle};
        /* the port's own layout: the left stick and A, on each controller */
        const int own[4]={angle,0,-angle,0};
        const int port=getenv("RALLY_TEST_OWN_LAYOUT")!=NULL;
        if(!move(2,port?own:dos,port?5:0))abort();
    }
    return SDL_NumJoysticks();
}
__attribute__((used,section("__DATA,__interpose"))) static const struct {
    const void *replacement,*original;
} intercept={devices_count,SDL_NumJoysticks};
"""


def prepare(directory,binary,source=SRC):
    src=directory/'gameport.c'
    lib=directory/'gameport.dylib'
    src.write_text(source)
    sdl=shlex.split(subprocess.check_output(['sdl2-config','--cflags','--libs'],text=True))
    subprocess.run(['cc','-dynamiclib',src,*sdl,'-Wl,-headerpad_max_install_names','-o',lib],check=True)
    bundled=binary.parent.parent/'Frameworks/libSDL2-2.0.0.dylib'
    if bundled.is_file():
        deps=subprocess.check_output(['otool','-L',lib],text=True).splitlines()[1:]
        original=next(d.strip().split(' (')[0] for d in deps if 'libSDL2' in d)
        subprocess.run(['install_name_tool','-change',original,str(bundled),lib],check=True)
        subprocess.run(['codesign','--force','--sign','-',lib],check=True)
    return lib


def run(binary,data,own=False):
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp)
        media=tmp/'media'
        media.mkdir()
        for f in data.iterdir():
            if f.name.upper()!='CONFIG':(media/f.name).symlink_to(f)
        config=media/'CONFIG'
        config.mkdir()
        for f in (data/'CONFIG').iterdir():
            if f.name.upper()!='CONTROLS.CFG':(config/f.name).symlink_to(f)
        # Without the file DEFCTRL.CFG's two key banks count, and each player has a controller.
        if not own:(config/'CONTROLS.CFG').write_bytes(bindings(0,10,0))
        lib=prepare(tmp,binary)
        result={}
        for edition,backend in [('rally','metal'),('STARTH','metal'),('START65L','metal'),
                                ('START65H','metal'),('rally-3dfx','metal'),('rally-3dfx','opengl')]:
            sides=[]
            for swap in (0,1):
                with tempfile.TemporaryDirectory(dir=tmp) as d:
                    home=Path(d)
                    trace=home/'cars.csv'
                    shot=home/'battle.ppm'
                    env=dict(os.environ,DYLD_INSERT_LIBRARIES=str(lib),RALLY_TEST_AXIS=str(swap),
                             SDL_JOYSTICK_HIDAPI='0',SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS='1',
                             SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1',
                             OS_RALLY_MENU_SCRIPT='XERRREEEEEEEEE',OS_RALLY_ATTRACT_TRACE='1',
                             OS_RALLY_BATTLE_CAPTURE=str(shot),OS_RALLY_SESSION_TRACE=str(trace),
                             OS_RALLY_CAPTURE_BATCH='1',OS_RALLY_FRAMES='100')
                    if own:env['RALLY_TEST_OWN_LAYOUT']='1'
                    flags=['-res','low' if edition in ('rally','START65L') else 'high']
                    flags+=['-renderer','3dfx'] if edition=='rally-3dfx' else ['-colors','256' if edition in ('rally','STARTH') else '65k']
                    p=subprocess.run([binary,'-game','3','-data',media,'-home',home,'-backend',backend,*flags],
                                     env=env,capture_output=True,text=True,timeout=140)
                    assert p.returncode==0 and shot.exists(),(p.stdout[-1400:],p.stderr[-1200:])
                    rows=[[float(v) for v in line.split(',')] for line in trace.read_text().splitlines()]
                    drive=[]
                    for player in range(2):
                        entrant=[r for r in rows if r[1]==player]
                        last=entrant[-1]
                        assert last[0]>=95 and max(r[6] for r in entrant)>0,(edition,player,last)
                        drive.append(dict(position=last[2:4],steering=last[5],speed=last[6],frames=last[0]))
                    sides.append(dict(drivers=drive,frame_sha256=hashlib.sha256(shot.read_bytes()).hexdigest()))
            for player in range(2):
                a,b=(case['drivers'][player] for case in sides)
                assert a['steering']*b['steering']<0 and a['position']!=b['position'],(edition,player,sides)
            result[f'{edition}/{backend}']=sides
            print(edition,backend,sides[0]['drivers'],flush=True)
        return result


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,required=True)
    p.add_argument('--data',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('--own-layout',action='store_true',help="the port's controller layout instead of a DOS joystick configuration")
    a=p.parse_args()
    result=run(a.binary.resolve(),a.data.resolve(),a.own_layout)
    a.output.parent.mkdir(exist_ok=True,parents=True)
    a.output.write_text(json.dumps(result,indent=2)+'\n')
