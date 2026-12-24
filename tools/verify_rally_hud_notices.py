"""Compare original/native gap, best-lap and wrong-way HUD draws and timer state."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EDX,
                               UC_X86_REG_ESI,UC_X86_REG_EBP,UC_X86_REG_EIP,UC_X86_REG_ESP)
from rally_f0_page_routes import decode,hud_entries,profiles,stack
from rally_f0_replays import Original,u32
from source_tree import code

shim=r'''
#include <string.h>
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_sim_laps.h"
static int g_hud_native,g_s;
static void s2_text(int x,int y,const char*s,int f,int c,int gap){}
static void (*s2_text_centred)(int,const char*,int,int,int);
'''+code('screamerrally/sr_hud_timing')+r'''
void init(void *fn){s2_text_centred=fn;}
void gap(int split,int player,int place,int sign,float time){
    rally_timing_hud hud={0};
    rally_race_event evt={.gap_sign=sign,.gap=3.125f};
    rally_timing_event(&hud,&evt,player);hud.gap_time=time;
    rally_draw_gap(&hud,split,player,place);
}
float best(float value,float elapsed){
    rally_timing_hud hud={.best_time=value};
    rally_draw_best_lap(&hud,elapsed,"BEST");
    return hud.best_time;
}
void wrong(float*timer,float dir,float dt,int n,int split,int paused,int view){
    for(int i=0;i<n;i++)rally_wrong_way(timer+i,i==1?-1.f:dir,dt,i,split,paused,view,"WRONG");
}
'''
Draw=C.CFUNCTYPE(None,C.c_int,C.c_char_p,C.c_int,C.c_int,C.c_int)
F=C.c_float


def verify(name,lib):
    o=Original(name);u=o.machine
    a=hud_entries[name][0];p=Path(profiles[name]['image']).read_bytes()
    code=list(decode.disasm(p[a:a+o.functions[a]['bytes']],a))
    def pcops(a,b): return [i for i in code if a<=i.address<b]
    def ref(op,idx):return op.operands[idx].mem.disp
    def field(ops,op,prefix,idx):
        return ref(next(i for i in ops if i.mnemonic==op and i.op_str.startswith(prefix)),idx)
    def putf(a,f):u.mem_write(a,struct.pack('<f',f))
    def getf(a):return struct.unpack('<f',u.mem_read(a,4))[0]
    def store_label(at,value,ptr):
        u.mem_write(ptr,value+b'\0');u.mem_write(at,u32(ptr))
    def execute(start,end):
        u.reg_write(UC_X86_REG_EBP,stack+0x6000);u.reg_write(UC_X86_REG_ESP,stack+0x5c00)
        u.emu_start(start,end,count=3000)
        assert u.reg_read(UC_X86_REG_EIP)==end,(name,hex(start),hex(u.reg_read(UC_X86_REG_EIP)))
    expected=[];actual=[]
    @Draw
    def emit(*args):actual.append(args)
    lib.init(emit)
    solo=next(j for j,i in enumerate(code) if i.mnemonic=='cmp' and i.op_str.startswith('byte ptr [0x') and i.op_str.endswith('0x2b'))
    start=code[solo-5].address;end=code[solo-1].operands[0].imm
    gap=ref(code[solo],0)-1;timer=ref(code[solo-4],0)
    center=next(i.operands[0].imm for i in pcops(start,end) if i.mnemonic=='call')
    def capture(uc,pc,size,data):
        a,y,font,color,sp=[u.reg_read(r) for r in (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP)]
        space=struct.unpack('<i',uc.mem_read(sp+4,4))[0]
        expected.append((y,o.string(a),font,color,space))
    u.mem_write(center,b'\xc2\x04\0');u.hook_add(UC_HOOK_CODE,capture,begin=center,end=center)
    split=next(j for j,i in enumerate(code) if i.mnemonic=='cmp' and i.op_str.startswith('dword ptr [esi +') and i.op_str.endswith('], 2'))
    split_start=code[split-5].address;split_end=code[split-1].operands[0].imm
    place_address=ref(code[split],0)
    result={'gap':0,'best':0,'wrong_way':0}
    for divided,player in [(0,0),(1,0),(1,1)]:
        for pos in (1,2,4):
            for sign in (-1,1):
                for time in (-.1,0,.25,4.):
                    actual.clear();expected.clear()
                    u.mem_write(gap,b'\1'+(b'+' if sign>0 else b'-')+b'00:03:12\0')
                    putf(timer,time);u.reg_write(UC_X86_REG_ESI,player*0xcc8)
                    u.mem_write(place_address+0xcc8*player,u32(pos))
                    u.reg_write(UC_X86_REG_EBX,player*100)
                    execute(split_start if divided else start,split_end if divided else end)
                    lib.gap(divided,player,pos,sign,F(time))
                    assert actual==expected,(name,'gap',actual,expected)
                    result['gap']+=1
    best=next(j for j,i in enumerate(code) if i.mnemonic=='test' and 'ebp -' in i.op_str and i.op_str.endswith('], 1')
              and any(op.mnemonic=='fmul' for op in code[j-5:j]))
    scan=code[best-17:best+16]
    sub=next(i for i in scan if i.mnemonic=='fsubr')
    first=code[code.index(sub)-1]
    best_end=next(i.operands[0].imm for i in code[best+1:] if i.mnemonic=='je')
    best_timer=ref(sub,0);delta=ref(first,0)
    store_label(field(pcops(first.address,best_end),'mov','eax, dword ptr [0x',1),b'BEST',stack+0x800)
    for time in (0.,.5,1.,1.5,2.,2.5,3.,3.5,4.):
        for dt in (0.,.04,.5,1.25):
            putf(best_timer,time);putf(delta,dt);expected.clear();actual.clear()
            execute(first.address,best_end)
            after=lib.best(F(time),F(dt))
            assert actual==expected and after==getf(best_timer),(name,time,actual,expected)
            result['best']+=1
    wrong=next(j for j,i in enumerate(code) if i.mnemonic=='test' and i.op_str.endswith('], 0x10'))
    start=code[wrong].address;end=code[wrong+1].operands[0].imm
    ops=pcops(start,end)
    flags=ref(ops[0],0);camera=ref(ops[2],1)
    u.mem_write(camera,u32(stack+0x1000))
    count=field(ops,'mov','edi, dword ptr [0x',1)
    select=next(ref(i,1) for i in ops if i.mnemonic=='cmp' and i.op_str.startswith('eax, dword ptr [0x'))
    direction=next(ref(i,0) for i in ops if i.mnemonic=='cmp' and i.op_str.endswith('], 0xbf800000'))
    time_addr=field(ops,'mov','dword ptr [esi +',0)
    mode=next(ref(i,0) for i in ops if i.mnemonic=='test' and i.op_str.endswith('], 0x40'))
    label=next(ref(ops[j-1],1) for j,i in enumerate(ops) if i.mnemonic=='call' and i.operands[0].imm==center)
    store_label(label,b'WRONG',stack+0x900);u.mem_write(select,u32(0))
    for racers,split in [(1,0),(6,0),(2,1),(6,1)]:
        for paused in (0,1):
            for view in (1,3):
                u.mem_write(flags,u32(16*paused));u.mem_write(stack+0x1000+0xae4,u32(view))
                u.mem_write(mode,u32(64*split));u.mem_write(count,u32(racers))
                timers=(F*racers)(*[.75+i/8 for i in range(racers)])
                for i,t in enumerate(timers):putf(time_addr+i*0xcc8,t)
                for facing,dt in [(-1.,.375),(-1.,.875),(-.999,.25),(-1.,1.125),(1.,.5)]:
                    for i in range(racers):putf(direction+i*0xcc8,-1. if i==1 else facing)
                    expected.clear();actual.clear();putf(delta,dt)
                    execute(start,end);lib.wrong(timers,F(facing),F(dt),racers,split,paused,view)
                    assert list(timers)==[getf(time_addr+0xcc8*i) for i in range(racers)] and actual==expected,(name,'wrong way',timers[:],actual,expected)
                    result['wrong_way']+=1
    return result


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        src=Path(tmp)/'notices.c';dll=src.with_suffix('.dylib');src.write_text(shim)
        subprocess.run(['cc','-shared','-Iport/src',src,'-o',dll],check=True)
        lib=C.CDLL(str(dll));lib.best.restype=F
        result={name:verify(name,lib) for name in profiles if name!='s2'}
    out=Path('build/verification/rally-f2/free-sectors')
    out.mkdir(parents=True,exist_ok=True);(out/'notices.json').write_text(json.dumps(result,indent=2)+'\n')
    print(result)
