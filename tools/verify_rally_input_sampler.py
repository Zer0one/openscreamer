"""Drive both SDL joystick banks and the five original gameport readers with identical input."""
import ctypes as C
import itertools
import json
import os
from pathlib import Path
import shlex
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_INSN
from unicorn.x86_const import UC_X86_INS_IN, UC_X86_INS_OUT
from rally_f0_replays import Original, indexed, match, stack
from verify_rally_battle_keys import BRIDGE, State

VIRTUAL = r"""
static SDL_Joystick *devices[2];
int attach(int n){
    if(SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)) return 0;
    int id=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,SDL_CONTROLLER_AXIS_MAX,SDL_CONTROLLER_BUTTON_MAX,0);
    if(id<0 || !SDL_IsGameController(id))return 0;
    devices[n]=SDL_JoystickOpen(id);
    return devices[n]!=NULL;
}
int move(int pads,const int axes[4],int bits){
    for(int i=0;i<4;i++){
        int p=pads==2 && i>=2;
        int axis=p?i-2:i;
        if(SDL_JoystickSetVirtualAxis(devices[p],axis,axes[i]) ||
           SDL_JoystickSetVirtualButton(devices[p],axis,(bits>>i)&1))return 0;
    }
    SDL_GameControllerUpdate();
    return 1;
}
"""
DATA=Path('build/assessment/rally-dosbox/SR/CONFIG/CONTROLS.CFG')
DEST=Path('build/verification/rally-f5/controls')


def bindings(first_kind, sensitivity, distinct):
    data=bytearray(DATA.read_bytes())
    # Duplicate assignments deliberately disagree on mode and sensitivity.
    for player in range(2):
        slot=player+1
        axis=2*player
        rows=[(1,1,first_kind,slot,axis,1,sensitivity),(1,1,2-first_kind,slot,axis,-1,3),
              (1,1,0,slot,axis+1,-1,10),(1,1,2,slot,axis+1,1,2),
              (1,0,2,slot,axis,1,1<<(2*player)),(1,0,1,0,0,1,72)]
        if distinct:
            rows[1]=(1,1,2,0,axis,-1,0)
            rows[5]=(0,0,1,0,0,1,72)
        for i,row in enumerate(rows):
            struct.pack_into('<7i',data,168*player+28*i,*row)
    for axis,slot in itertools.product(range(4),range(3)):
        centre=62 if slot else 50
        struct.pack_into('<5i2f',data,336+28*(axis*10+slot),0,centre,125,1,0x201,
                         12.75 if axis%2 else 17.,17.125 if axis%2 else 12.75)
    struct.pack_into('<3i',data,1456,0x201,0x201,0x201)
    return bytes(data)


def compare(guest, native, path, pads, base):
    fields={}
    pc=match(guest,base,0x29290,fields)
    machine=guest.machine
    # Same untimed 0x201 circuit used by DOSBox-X. The guest executes its
    # own OUT, discarded reads, timer loop, fmul, conversion and binding logic.
    counts=[0]*4
    active=[0]*4
    state={'buttons':0, 'strobes':0}
    def read_port(uc,port,size,ctx):
        assert port==0x201 and size==1
        value=((~state['buttons'])&15)<<4
        for axis in range(4):
            if active[axis]:
                value|=1<<axis
                active[axis]-=1
        return value
    def write_port(uc,port,size,value,ctx):
        assert port==0x201 and size==1
        active[:]=counts
        state['strobes']+=1
    machine.hook_add(UC_HOOK_INSN,read_port,None,1,0,UC_X86_INS_IN)
    machine.hook_add(UC_HOOK_INSN,write_port,None,1,0,UC_X86_INS_OUT)
    cases=reads=0
    for kind,sensitivity,distinct in itertools.product((0,2),(0,5,10,15),range(2)):
        data=bindings(kind,sensitivity,distinct)
        path.write_bytes(data)
        native.start()
        machine.mem_write(fields[0x12939c],data[336:1456])
        machine.mem_write(fields[0x1297fc],data[1456:])
        for player in range(2):
            machine.mem_write(stack+0x2000+192*player,data[168*player:168*(player+1)]+bytes(24))
        for t in (0,1,23,30,31,32,53,54,55,56,61,62,63,64,69,70,71,72,93,94,95,96,123,126,127):
            axes=[t*512-32768,32767-t*512,min(32767,(t+1)*512-32768),t*512-32767]
            bits=(t^(t>>2))&15
            down=t&1
            counts[:]=[(a+32768)//512 for a in axes]
            state['buttons']=bits
            assert native.move(pads,(C.c_int*4)(*axes),bits)
            native.press(b'Up',down)
            machine.mem_write(fields[0x100002]+72,bytes([down]))
            for player in range(2):
                addr=stack+0x2000+192*player
                before=state['strobes']
                guest.run(pc,addr,0)
                assert state['strobes']-before==2+distinct
                reads+=state['strobes']-before
                expected=struct.unpack('<6i',machine.mem_read(addr+168,24))
                sample=State()
                native.read_player(player,C.byref(sample))
                words=(C.c_int32*6)()
                assert native.player_words(player,words)==0
                assert tuple(words)==expected,(pads,kind,sensitivity,distinct,t,player,expected,list(words))
                assert sample.steer==max(-1,min(1,-expected[2]/1024))
                assert abs(sample.gas-min(1,max(0,expected[0]/1023)))<1e-6
                assert abs(sample.brake-min(1,max(0,-expected[1]/1023)))<1e-6
                assert (sample.up,sample.down)==(bool(expected[4]),bool(expected[5]))
                cases+=1
    return dict(banks_compared=cases,original_gameport_strobes=reads)


def main():
    os.environ['SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS']='1'
    os.environ['SDL_JOYSTICK_HIDAPI']='0'
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp)
        src=tmp/'virtual.c'
        src.write_text(BRIDGE+VIRTUAL)
        dylib=tmp/'input.dylib'
        flags=shlex.split(subprocess.check_output(['sdl2-config','--cflags','--libs'],text=True))
        subprocess.run(['cc','-dynamiclib','-O2','-DOS_PORT_IMPL','-DSDL_GetKeyboardState=test_keyboard',
                        '-Iport/src','port/src/host/controls.c','port/src/host/control_choice.c','port/src/host/sdl/controls.c','port/src/host/sdl/keys.c',src,*flags,'-o',dylib],check=True)
        native=C.CDLL(str(dylib))
        path=tmp/'CONTROLS.CFG'
        os.environ['RALLY_TEST_BINDINGS']=str(path)
        base=indexed('rally')
        report={}
        for pads in (1,2):
            assert native.attach(pads-1)
            report[pads]={name:compare(Original(name),native,path,pads,base)
                          for name in ('rally','STARTH','START65L','START65H','rally-3dfx')}
            print(pads,report[pads],flush=True)
    DEST.mkdir(parents=True,exist_ok=True)
    (DEST/'gameport.json').write_text(json.dumps(report,indent=2)+'\n')

if __name__=='__main__':
    main()
