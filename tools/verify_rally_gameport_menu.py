"""Use original joystick assignments in the standalone attract and name pages."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import time

from verify_rally_gameport_race import prepare
from verify_rally_input_sampler import VIRTUAL, bindings

SRC=r"""
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
""" + VIRTUAL + r"""
__attribute__((constructor)) static void unbuffer(void){setvbuf(stdout,NULL,_IONBF,0);}
static int devices_count(void){
    static int started;
    if(!started){ started=1; if(!attach(0))abort(); }
    return SDL_NumJoysticks();
}
static int poll(SDL_Event *event){
    static int previous=-1;
    const char *path=getenv("RALLY_BUTTON_STATE");
    if(path && devices[0]){
        FILE *f=fopen(path,"rb");
        int bits=f?fgetc(f):0;
        if(f)fclose(f);
        if(bits>=0 && bits!=previous){
            previous=bits;
            int axes[4]={0};
            if(!move(1,axes,bits))abort();
            printf("Virtual buttons %d\n",bits);
        }
    }
    return SDL_PollEvent(event);
}
__attribute__((used,section("__DATA,__interpose"))) static const struct {
    const void *replacement,*original;
} intercept[]={{devices_count,SDL_NumJoysticks},{poll,SDL_PollEvent}};
"""


def run(binary,data,destination):
    report={}
    with tempfile.TemporaryDirectory() as d:
        tmp=Path(d)
        lib=prepare(tmp,binary,SRC)
        media=tmp/'media'
        media.mkdir()
        for f in data.iterdir():
            if f.name.upper()!='CONFIG':(media/f.name).symlink_to(f)
        config=media/'CONFIG'
        config.mkdir()
        for f in (data/'CONFIG').iterdir():
            if f.name.upper() not in ('CONTROLS.CFG','SETUP.CFG'):(config/f.name).symlink_to(f)
        raw=bytearray(bindings(0,10,0))
        # X cancels and Y accepts, while unassigned A and B have no action.
        for i in range(6):
            struct.pack_into('<7i',raw,28*i,int(i<2),0,2,0,0,1,8 if not i else 4)
        (config/'CONTROLS.CFG').write_bytes(raw)
        setup=bytearray(160)
        struct.pack_into('<I',setup,152,1)
        (config/'SETUP.CFG').write_bytes(setup)
        for tag,flags in [('256-low',['-colors','256','-res','low']),('256-high',['-colors','256','-res','high']),
                          ('65k-low',['-colors','65k','-res','low']),('65k-high',['-colors','65k','-res','high']),
                          ('metal',['-renderer','3dfx','-backend','metal']),('opengl',['-renderer','3dfx','-backend','opengl'])]:
            home=tmp/tag
            home.mkdir()
            bits=home/'buttons'
            bits.write_bytes(bytes(1))
            log=destination/(tag+'.log')
            env=dict(os.environ,DYLD_INSERT_LIBRARIES=str(lib),RALLY_BUTTON_STATE=str(bits),
                     SDL_VIDEODRIVER='cocoa',OS_NOPADS='1',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',OS_ONETHREAD='1',
                     SDL_JOYSTICK_HIDAPI='0',SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS='1',
                     OS_RALLY_NAME_TRACE='1',OS_RALLY_ATTRACT_TRACE='1')
            def wait_for(text,count=1):
                deadline=time.monotonic()+25
                while time.monotonic()<deadline:
                    message=log.read_text(errors='replace')
                    if message.count(text)>=count:return
                    if proc.poll() is not None:break
                    time.sleep(.025)
                raise AssertionError((tag,text,count,message[-1700:]))
            def hold(mask):
                bits.write_bytes(bytes([mask]))
            with log.open('wb') as stream:
                proc=subprocess.Popen([binary,'-game','3','-data',media,'-home',home,*flags],
                                      env=env,stdout=stream,stderr=subprocess.STDOUT)
                try:
                    wait_for('stage=0->1')
                    hold(4)
                    wait_for('skip=1')
                    hold(0)
                    wait_for('page=17 player=0')
                    time.sleep(.3)
                    for mask in (1,2,4):
                        hold(mask)
                        wait_for(f'Virtual buttons {mask}\n',2 if mask==4 else 1)
                        if mask!=4:
                            time.sleep(.12)
                            hold(0)
                            time.sleep(.12)
                    wait_for(' quit=1')
                    time.sleep(.4)
                    assert log.read_text().count(' quit=1')==1
                    hold(0)
                    time.sleep(.15)
                    hold(4)
                    wait_for(' quit=0',2)
                    text=log.read_text()
                    assert text.count(' quit=1')==1 and text.count(' quit=0')==2
                    report[tag]=dict(interrupted_attract=True,name_modal=[0,1,0])
                    print(tag,report[tag],flush=True)
                finally:
                    if proc.poll() is None:proc.terminate()
                    proc.wait(timeout=10)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('binary','data','output'):p.add_argument('--'+name,type=Path,required=True)
    a=p.parse_args()
    a.output.mkdir(parents=True,exist_ok=True)
    r=run(a.binary.resolve(),a.data.resolve(),a.output.resolve())
    (a.output/'result.json').write_text(json.dumps(r,indent=2)+'\n')
