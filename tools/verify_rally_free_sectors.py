"""Compare Free Driving sector crossings, persistent columns and frame draws with DOS."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,
                               UC_X86_REG_EDX, UC_X86_REG_EBP, UC_X86_REG_EIP, UC_X86_REG_ESP)

from rally_f0_page_routes import decode, hud_entries, profiles, stack
from rally_f0_replays import Original, indexed, match, u32
from source_tree import code

shim=r'''
#include <string.h>
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_sim_laps.h"
static int g_s,g_hud_native;
static void (*s2_text)(int,int,const char*,int,int,int);
static void s2_text_centred(int y,const char*s,int f,int c,int gap){}
'''+code('screamerrally/sr_hud_timing')+r'''
static rally_timing_hud hud;
static rally_race_rules rules;
static rally_race_car car;
void setup(int scale,void *draw,float *records,float lap_record){
    g_s=scale;s2_text=draw;
    rules=(rally_race_rules){.mode=8,.entrants=1,.target_laps=3,.lap_record=lap_record};
    memcpy(rules.split_record,records,sizeof rules.split_record);
    rally_race_init(&car);
    hud=(rally_timing_hud){0};
    rally_sector_reset(&hud,records[0]);
}
void hold(float time){hud.sector_hold=time;}
void frame(float time,float elapsed){
    car.lap_time=time;
    rally_sector_frame(&hud,&car,&rules,elapsed,"THIS LAP","BEST LAP");
}
int cross(float time){
    int leader=0;
    rally_race_event e;
    car.race_time=car.lap_time=time;
    if(!rally_race_split(&car,&rules,1,1,1,time,&leader,&e))return 0;
    rally_sector_event(&hud,&e,&car,rules.split_record);
    return 1;
}
'''
Draw=C.CFUNCTYPE(None,C.c_int,C.c_int,C.c_char_p,C.c_int,C.c_int,C.c_int)
F=C.c_float
sentinel=F(3599.999).value


def original_board(name,baseline):
    orig=Original(name)
    u=orig.machine
    blob=Path(profiles[name]['image']).read_bytes()
    hud=hud_entries[name][0]
    ops=list(decode.disasm(blob[hud:hud+orig.functions[hud]['bytes']],hud))
    [start]=[k+2 for k,i in enumerate(ops) if i.mnemonic=='test' and i.op_str.endswith(', 8')
             and ops[k+2].mnemonic=='fldz']
    end=ops[start-1].operands[0].imm
    sector={i.address-ops[start].address:i for i in ops if ops[start].address<=i.address<end}
    def ref(pc,arg):
        return sector[pc-0x3aaa7].operands[arg]
    def address(pc,arg):return ref(pc,arg).mem.disp
    left=ref(0x3abbd,1).imm
    right=ref(0x3abb8,1).imm
    record=address(0x3ab5a,0)
    lap=address(0x3ab88,0)
    timer=address(0x3aaa9,0)
    delta=address(0x3aad0,0)
    fmt=ref(0x3ab60,0).imm
    draw=ref(0x3abfa,0).imm
    sprintf=int(orig.functions[fmt]['calls'][0],16)
    relocated={}
    split=match(orig,baseline,0x1c97c,relocated)
    vehicle=lap-0xc40
    scale=2 if name in ('STARTH','START65H','rally-3dfx') else 1
    expected=[]
    def capture(uc,addr,size,kind):
        sp=u.reg_read(UC_X86_REG_ESP)
        def arg(k):return struct.unpack('<i',u.mem_read(sp+4*k,4))[0]
        if kind=='draw':
            x,y,ptr=[u.reg_read(r) for r in (UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX)]
            expected.append((x,y,orig.string(ptr),arg(1),arg(2),arg(3)))
        else:
            template=orig.string(arg(2))
            value=template%tuple(arg(i) for i in (3,4,5)) if b'%' in template else template
            u.mem_write(arg(1),value+b'\0')
    for pc,kind,ret in [(draw,'draw',12),(sprintf,'format',0)]:
        u.mem_write(pc,b'\xc2'+struct.pack('<H',ret))
        u.hook_add(UC_HOOK_CODE,capture,kind,begin=pc,end=pc)
    for i,(pc,label) in enumerate([(0x3aca6,b'THIS LAP'),(0x3ace6,b'BEST LAP')]):
        u.mem_write(stack+64*i,label+b'\0')
        u.mem_write(address(pc,1),u32(stack+64*i))
    def put(addr,val):u.mem_write(addr,struct.pack('<f',val))
    def draw_frame(t,elapsed):
        put(lap,t);put(delta,elapsed);expected.clear()
        u.reg_write(UC_X86_REG_EBP,stack+0x6000)
        u.reg_write(UC_X86_REG_ESP,stack+0x5c00)
        u.emu_start(sector[0].address,end,count=4000)
        assert u.reg_read(UC_X86_REG_EIP)==end and len(expected)==24
        return expected.copy()

    def reset(records,best_text):
        u.mem_write(vehicle,bytes(0xcc8))
        u.mem_write(vehicle+0xc30,u32(1))
        u.mem_write(relocated[0x132a28],u32(8))
        u.mem_write(relocated[0x1207f8],u32(0))
        u.mem_write(address(0x3aab4,1),u32(0))
        u.mem_write(ref(0x3acf5,1).imm,b'\1'+best_text+b'\0')
        for i,t in enumerate(records):
            put(record+4*i,t)
            u.mem_write(left+i*11,b'\1--:--:--\0')
            u.mem_write(right+i*11,b'\1 --:--:--\0')
        put(timer,0)
        u.mem_write(right+2,b'--:--:--\0' if records[0]==sentinel else b'00:12:00\0')

    from types import SimpleNamespace
    return SimpleNamespace(original=orig,draw=draw_frame,reset=reset,scale=scale,put=put,
                           lap=lap,timer=timer,vehicle=vehicle,split=split,start=sector[0].address)


def verify(name,lib,baseline):
    board=original_board(name,baseline)
    orig=board.original
    actual=[]
    @Draw
    def receive(*args):actual.append(args)
    count=0
    for records in [[sentinel]*5,[12.,32.,57.,82.,105.]]:
        for drain in [(3.75,.5), (4.,.25), (0.,4.25)]:
            lib.setup(board.scale,receive,(F*5)(*records),F(108.5))
            board.reset(records,b'01:48:50')
            def frame(t,elapsed):
                nonlocal count
                expected=board.draw(t,elapsed)
                actual.clear()
                lib.frame(F(t),F(elapsed))
                assert actual==expected,(name,t,expected,actual)
                count+=1
            for i,t in enumerate((10.125,35.5,57.,77.25,110.125)):
                frame(t,.04)
                board.put(board.lap,t+.125);board.put(board.vehicle+0xc3c,t+.125)
                orig.run(board.split,board.vehicle,1)
                assert lib.cross(F(t+.125))
                frame(t+.25,.04)
            # Exercise the exact zero boundary as well as crossing zero.
            board.put(board.timer,4.);lib.hold(F(4.))
            frame(.5,drain[0]);frame(1.,drain[1]);frame(1.5,.04)
    return dict(frames=count,draws=24*count,start=hex(board.start),split=hex(board.split))


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        src=Path(tmp)/'sectors.c';dll=Path(tmp)/'sectors.dylib';src.write_text(shim)
        subprocess.run(['cc','-shared','-Iport/src',src,'port/src/screamerrally/sr_sim_laps.c','-o',dll],check=True)
        lib=C.CDLL(str(dll));baseline=indexed('rally')
        report={name:verify(name,lib,baseline) for name in profiles if name!='s2'}
    out=Path('build/verification/rally-f2/free-sectors')
    out.mkdir(parents=True,exist_ok=True)
    (out/'routines.json').write_text(json.dumps(report,indent=2)+'\n')
    print(sum(p['frames'] for p in report.values()),'frames and',sum(p['draws'] for p in report.values()),'text draws matched')
