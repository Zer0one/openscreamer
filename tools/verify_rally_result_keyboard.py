"""Drive a real Battle result through SDL keyboard snapshots and observe its exit action."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

from verify_rally_gameport_race import prepare

SOURCE = r"""
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
__attribute__((constructor)) static void stream(void){setvbuf(stdout,NULL,_IONBF,0);}
static const Uint8 *keyboard(int *count){
    static Uint8 snapshot[SDL_NUM_SCANCODES];
    static int last=-1,frames;
    int length=0;
    const Uint8 *real=SDL_GetKeyboardState(&length);
    if(length!=SDL_NUM_SCANCODES) abort();
    memcpy(snapshot, real, sizeof snapshot);
    if(count) *count=length;
    FILE *f=fopen(getenv("RALLY_RESULT_KEYS"),"rb");
    int keys=f?fgetc(f):0;
    if(f) fclose(f);
    if(keys<0) keys=0;
    snapshot[SDL_SCANCODE_LEFT]=(keys&4)!=0;
    snapshot[SDL_SCANCODE_RIGHT]=(keys&8)!=0;
    snapshot[SDL_SCANCODE_RETURN]=(keys&16)!=0;
    if(keys!=last){last=keys;frames=0;}
    if(++frames==2) printf("Keyboard state %d sampled twice\n",keys);
    return snapshot;
}
__attribute__((used,section("__DATA,__interpose"))) static const struct {
    const void *replacement,*original;
} hooks[]={{keyboard,SDL_GetKeyboardState}};
"""


def wait_for(process, log, needle, count=1):
    limit = time.monotonic() + 90
    while time.monotonic() < limit and process.poll() is None:
        if log.read_text(errors='replace').count(needle) >= count:
            return
        time.sleep(.025)
    raise RuntimeError(f'{needle}: {log.read_text(errors="replace")[-600:]}')


def route(binary, data, library, work, options):
    keys = work / 'keys'
    keys.write_bytes(bytes(1))
    env = dict(os.environ, DYLD_INSERT_LIBRARIES=str(library), RALLY_RESULT_KEYS=str(keys),
               SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_NOINTRO='1', OS_ONETHREAD='1',
               OS_RALLY_FAST_RACE='1', OS_RALLY_NAME_TRACE='1', OS_RALLY_MENU_SCRIPT='XERRREEEEEEEEE',
               OS_RALLY_BATTLE_CAPTURE=str(work/'battle.ppm'),OS_RALLY_RACE_CAPTURE=str(work/'race.ppm'))
    log = work/'game.log'
    with log.open('wb') as out:
        process = subprocess.Popen([binary,'-game','3','-data',data,'-home',work,*options],env=env,stdout=out,stderr=subprocess.STDOUT)
        try:
            wait_for(process,log,'Rally Battle finish:')
            for mask in (8,0,12,8,0,16):
                marker=f'Keyboard state {mask} sampled twice'
                next_count=log.read_text(errors='replace').count(marker)+1
                keys.write_bytes(bytes([mask]))
                if mask != 16:
                    wait_for(process,log,marker,next_count)
            wait_for(process,log,'Rally Battle result: exit_flags=')
            line=next(s for s in log.read_text().splitlines() if s.startswith('Rally Battle result: exit_flags='))
            return int(line.rsplit('=',1)[1])
        finally:
            if process.poll() is None:
                process.terminate()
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
    with tempfile.TemporaryDirectory() as tmp:
        base=Path(tmp)
        library=prepare(base,binary,SOURCE)
        for profile,options in profiles.items():
            work=base/profile
            work.mkdir()
            result[profile]=route(binary,data,library,work,options)
            assert result[profile]==(3 if args.baseline else 1),(profile,result)
            if args.quick:break
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print(result)
