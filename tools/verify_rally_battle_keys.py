#!/usr/bin/env python3
"""Compare both native keyboard banks against the original DOS polling routine."""
import ctypes as C
import json
from pathlib import Path
import shlex
import struct
import subprocess
import tempfile
from rally_f0_replays import Original, indexed, match
from rally_f0_page_routes import stack, profiles

BRIDGE='''
#include <SDL.h>
#include "host/controls.h"
#include "host/port.h"
#include <stdlib.h>
#include <string.h>
static Uint8 keys[SDL_NUM_SCANCODES];
const Uint8 *test_keyboard(int *n){if(n)*n=SDL_NUM_SCANCODES;return keys;}
FILE *os_config_open(const char *s){(void)s;return fopen(getenv("RALLY_TEST_BINDINGS"),"rb");}
int os_game(void){return OS_GAME_RALLY;}
FILE *os_game_config_open(int game,const char *s){(void)game;return os_config_open(s);}
int os_both_games(void){return 0;}
const char *os_home_dir(void){return "/nonexistent";}
void cfg_key_names(int game,char key[6][40]){(void)game;memset(key,0,6*sizeof *key);}
static player_input players[2];
void start(void){memset(players,0,sizeof players);controls_init(NULL);}
void read_player(int player,controls_state *out){controls_read(player,&players[player],out);}
int player_words(int player,int32_t words[6]){memcpy(words,players[player].words,sizeof players[player].words);return players[player].sampled_kind_plus_one-1;}
void press(const char *key,int down){keys[SDL_GetScancodeFromName(key)]=down;}
'''
class State(C.Structure):
    _fields_=[(n,C.c_float) for n in ('gas','brake','steer')]+[(n,C.c_int) for n in ('analog','brake_analog','left','right','shift','up','down')]


def test(lib, bindings, case, directory):
    base=indexed('rally')
    # Make the read-only SDL config adapter open the actual fixture.
    (directory/'CONTROLS.CFG').write_bytes(bindings)
    lib.start()
    report={}
    keys=('Up','Down','Left','Right','Right Shift','Left Ctrl','W','X','A','D','2','1')
    scans=(72,80,75,77,54,29,17,45,30,32,3,2)
    for name in profiles:
        if name=='s2':continue
        original=Original(name)
        fields={}
        pc=match(original,base,0x29290,fields)
        uc=original.machine
        for i in range(2):
            uc.mem_write(stack+0x2000+192*i,bytes(bindings[168*i:168*(i+1)])+bytes(24))
        masks=[(n,0) for n in range(64)]+[(0,n) for n in range(64)]+[(n,63-n) for n in range(64)]
        for m1,m2 in masks:
            for i,(key,scan) in enumerate(zip(keys,scans)):
                down=((m1,m2)[i//6]>>(i%6))&1
                lib.press(key.encode(),down)
                uc.mem_write(fields[0x100002]+scan,bytes([down]))
            for i in range(2):
                addr=stack+0x2000+192*i
                original.run(pc,addr,0)
                gas,brake,left,right,up,down=struct.unpack('<6I',uc.mem_read(addr+168,24))
                result=State()
                lib.read_player(i,C.byref(result))
                assert (result.left*1023,result.right*1023)==(left,right)
                assert (result.gas,result.brake,result.steer,result.up,result.down)==(
                    gas/1023,brake/1023,(left-right)/1024,bool(up),bool(down)),(name,case,m1,m2,i)
        report[name]=len(masks)
    return report


def main():
    import os
    root=Path.cwd()
    case_file=root/'build/assessment/rally-dosbox/SR/CONFIG/CONTROLS.CFG'
    bindings=case_file.read_bytes()
    # Preserve the reference paths used by the executable inventory. The host
    # config bridge maps just CONTROLS.CFG to an isolated configurable path.
    with tempfile.TemporaryDirectory() as tmp:
        directory=Path(tmp)
        source=directory/'bridge.c'
        source.write_text(BRIDGE)
        dylib=directory/'bindings.dylib'
        flags=shlex.split(subprocess.check_output(['sdl2-config','--cflags','--libs'],text=True))
        subprocess.run(['cc','-shared','-O2','-DOS_PORT_IMPL','-DSDL_GetKeyboardState=test_keyboard','-Iport/src',
                        'port/src/host/controls.c','port/src/host/control_choice.c','port/src/host/sdl/controls.c','port/src/host/sdl/keys.c',str(source),*flags,'-o',str(dylib)],check=True)
        native=C.CDLL(str(dylib))
        os.environ['RALLY_TEST_BINDINGS']=str(directory/'CONTROLS.CFG')
        cases={'installed':bindings}
        custom=bytearray(bindings)
        struct.pack_into('<i',custom,0,0)  # P1 throttle disabled
        struct.pack_into('<i',custom,6*28+24,72)  # P2 throttle shares the up key
        struct.pack_into('<i',custom,8*28+20,-1)  # key path ignores joystick polarity
        cases['customized']=custom
        report={label:test(native,data,label,directory) for label,data in cases.items()}
    dest=root/'build/verification/rally-f2/battle-input'
    dest.mkdir(parents=True,exist_ok=True)
    (dest/'keyboard.json').write_text(json.dumps(report,indent=2)+'\n')
    print(sum(sum(r.values()) for r in report.values()),'two-player keyboard samples matched')

if __name__=='__main__':
    main()
