"""Drive a real Battle result through SDL keyboard snapshots and observe its exit action."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

from verify_rally_gameport_race import prepare

# The replacement stands for the keyboard under SDL: each change makes both the
# key events and the snapshot, as a pump of the real device does. Bit 0x20
# repeats the last make, which is what a held key does.
SOURCE = r"""
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const struct {int bit;SDL_Scancode code;} wired[]={
    {4,SDL_SCANCODE_LEFT},{8,SDL_SCANCODE_RIGHT},{16,SDL_SCANCODE_RETURN}};
static Uint8 snapshot[SDL_NUM_SCANCODES];
static int last,frames;
__attribute__((constructor)) static void stream(void){setvbuf(stdout,NULL,_IONBF,0);}
static void send(SDL_Scancode code,int down,int repeat){
    SDL_Event e={.type=down?SDL_KEYDOWN:SDL_KEYUP};
    e.key.state=down;
    e.key.repeat=repeat;
    e.key.keysym.scancode=code;
    e.key.keysym.sym=SDL_GetKeyFromScancode(code);
    if(SDL_PushEvent(&e)!=1)abort();
}
static void pump(void){
    FILE *f=fopen(getenv("RALLY_RESULT_KEYS"),"rb");
    int keys=f?fgetc(f):0;
    if(f)fclose(f);
    if(keys<0)keys=last;
    if(keys==last)return;
    for(unsigned i=0;i<sizeof wired/sizeof *wired;i++){
        int down=(keys&wired[i].bit)!=0;
        if(down!=snapshot[wired[i].code])send(wired[i].code,down,0);
        else if(down && (keys&32))send(wired[i].code,1,1);
        snapshot[wired[i].code]=down;
    }
    last=keys;
    frames=0;
}
static int poll_event(SDL_Event *event){
    if(!SDL_HasEvents(SDL_FIRSTEVENT,SDL_LASTEVENT))pump();
    return SDL_PollEvent(event);
}
static const Uint8 *keyboard(int *count){
    if(count)*count=SDL_NUM_SCANCODES;
    if(++frames==8)printf("Keyboard state %d sampled\n",last);
    return snapshot;
}
__attribute__((used,section("__DATA,__interpose"))) static const struct {
    const void *replacement,*original;
} hooks[]={{keyboard,SDL_GetKeyboardState},{poll_event,SDL_PollEvent}};
"""

def wait_for(process, log, needle, count=1):
    limit = time.monotonic() + 90
    while time.monotonic() < limit and process.poll() is None:
        if log.read_text(errors='replace').count(needle) >= count:
            return
        time.sleep(.025)
    raise RuntimeError(f'{needle}: {log.read_text(errors="replace")[-600:]}')


# States held in turn on the result page and the choice Enter must confirm.
# verify_rally_result_chord.py measures the same sequences in the originals.
# Baseline flags are what the port did before it consumed the arrow bytes.
SEQUENCES={
    'right':((8,0),3,3),
    'right, left':((8,0,4,0),1,1),
    'both, release left':((8,0,12,8,0),1,3),
    'both, release left, press right':((8,0,12,8,0,8,0),3,3),
    'left, then right as well':((8,0,4,12,0),3,1),
    'both, right repeats':((8,0,12,8,40,0),3,3),
}


def route(binary, data, library, work, options, states):
    keys = work / 'keys'
    keys.write_bytes(bytes(1))
    # The attract trace keeps the opening demo, which the first key skips.
    env = dict(os.environ, DYLD_INSERT_LIBRARIES=str(library), RALLY_RESULT_KEYS=str(keys),
               SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_NOINTRO='1', OS_ONETHREAD='1',
               OS_RALLY_FAST_RACE='1', OS_RALLY_NAME_TRACE='1', OS_RALLY_MENU_SCRIPT='XERRREEEEEEEEE',
               OS_RALLY_ATTRACT_TRACE='1',
               OS_RALLY_BATTLE_CAPTURE=str(work/'battle.ppm'),OS_RALLY_RACE_CAPTURE=str(work/'race.ppm'))
    log = work/'game.log'
    with log.open('wb') as out:
        process = subprocess.Popen([binary,'-game','3','-data',data,'-home',work,*options],env=env,stdout=out,stderr=subprocess.STDOUT)
        try:
            wait_for(process,log,'Rally Battle finish:')
            for state in (*states,16):
                marker=f'Keyboard state {state} sampled'
                next_count=log.read_text(errors='replace').count(marker+'\n')+1
                keys.write_bytes(bytes([state]))
                if state != 16:
                    wait_for(process,log,marker+'\n',next_count)
            wait_for(process,log,'Rally Battle result: exit_flags=')
            line=next(s for s in log.read_text().splitlines() if s.startswith('Rally Battle result: exit_flags='))
            return int(line.rsplit('=',1)[1])
        finally:
            if process.poll() is None:
                process.kill()
            process.wait(timeout=10)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--baseline',action='store_true')
    parser.add_argument('--quick',action='store_true')
    args=parser.parse_args()
    binary=args.binary.resolve()
    data=Path('build/assessment/series/rally-cd').resolve()
    profiles={'STARTL':['-colors','256','-res','low'],'STARTH':['-colors','256','-res','high'],
              'START65L':['-colors','65k','-res','low'],'START65H':['-colors','65k','-res','high'],
              'Metal':['-renderer','3dfx','-backend','metal'],'OpenGL':['-renderer','3dfx','-backend','opengl']}
    result={}
    failed=[]
    with tempfile.TemporaryDirectory() as tmp:
        base=Path(tmp)
        library=prepare(base,binary,SOURCE)
        for profile,options in profiles.items():
            result[profile]={}
            for n,(label,(states,original,before)) in enumerate(SEQUENCES.items()):
                work=base/f'{profile}-{n}'
                work.mkdir()
                flags=route(binary,data,library,work,options,states)
                result[profile][label]=flags
                if flags!=(before if args.baseline else original):failed.append((profile,label,flags))
            print(profile,result[profile],flush=True)
            if args.quick:break
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    assert not failed,failed
