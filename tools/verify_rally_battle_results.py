"""Compare both local finish panels, choice edges and race-exit flags with DOS."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESP

from rally_f0_page_routes import decode, profiles, stack
from rally_f0_replays import Original, u32
from source_tree import code

entries = {'rally':0x3b434,'STARTH':0x3b7c4,'START65L':0x3c0ec,
           'START65H':0x3c484,'rally-3dfx':0x4c654}
shim = r'''
#include <stdio.h>
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_hud_instruments.h"
static char rally_game_text[64][40];
static void (*emit)(int,int,int,int,const char*,int,int,int);
static void s2_text_centred(int y,const char*t,int font,int bank,int gap){
    emit(0,0,y,320,t,font,bank,gap);
}
static int s2_text_wide(const char*t,int font,int gap){return 0;}
static void s2_text(int x,int y,const char*t,int font,int bank,int gap){
    emit(1,x-80,y,160,t,font,bank,gap);
}
static void rally_hud_shade(int x,int y,int w,int h){emit(2,x,y,w,"",h,0,0);}
'''+code('screamerrally/sr_hud_battle_result')+r'''
void init(void *cb){emit=cb;}
void label(int index,const char*s){snprintf(rally_game_text[index],40,"%s",s);}
int run(int mask,int *sel,int event,int blink,int first,int second){
    rally_session s={0};
    s.place[0]=first;s.place[1]=second;
    s.timing[0].flags=mask&1;s.timing[1].flags=(mask>>1)&1;
    s.timing[0].race_time=61.125f;s.timing[1].race_time=75.5f;
    int previous=*sel;
    int exit_flags=mask==3?rally_battle_result_event(sel,event):0;
    rally_battle_results(&s,*sel,previous==*sel?blink:32);
    return exit_flags;
}
'''
CB=C.CFUNCTYPE(None,C.c_int,C.c_int,C.c_int,C.c_int,C.c_char_p,C.c_int,C.c_int,C.c_int)


def verify(name,pc,lib,labels):
    orig=Original(name)
    u=orig.machine
    blob=Path(profiles[name]['image']).read_bytes()
    code=list(decode.disasm(blob[pc:pc+orig.functions[pc]['bytes']],pc))
    calls=[int(x,16) for x in orig.functions[pc]['calls']]
    def addr(mnemonic,prefix,operand):
        return next(i.operands[operand].mem.disp for i in code if i.mnemonic==mnemonic and i.op_str.startswith(prefix))
    flags=addr('test','byte ptr [esi +',0)
    rank=addr('mov','eax, dword ptr [esi +',1)
    times=addr('push','dword ptr [esi +',0)
    table=addr('mov','edx, dword ptr [eax*4',1)+4
    mode=next(i.operands[0].mem.disp for i in code if i.mnemonic=='test' and i.op_str.endswith(', 0x40'))
    choice=next(i.operands[0].mem.disp for i in code if i.mnemonic=='cmp' and i.op_str.endswith('], 1'))
    clock=next(i.operands[0].mem.disp for i in code if i.mnemonic=='mov' and i.op_str.endswith('], 0x20'))
    event_addr=next(i.operands[0].mem.disp for i in code if i.mnemonic=='cmp' and i.op_str.endswith('], 4'))
    exited=addr('or','byte ptr [',0)
    for i,t in enumerate(labels):
        p=stack+0x200+64*i
        u.mem_write(table+4*i,u32(p))
        u.mem_write(p,t+b'\0')
    u.mem_write(mode,u32(64))
    u.mem_write(times,struct.pack('<f',61.125))
    u.mem_write(times+0xcc8,struct.pack('<f',75.5))
    expected=[]
    observed=[]
    scale=2 if name in ('rally-3dfx','STARTH','START65H') else 1
    @CB
    def visit(*args): observed.append(args)
    lib.init(visit)
    def hook(uc,at,size,kind):
        a,d,b,c,sp=[u.reg_read(r) for r in (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP)]
        def arg(k): return struct.unpack('<I',u.mem_read(sp+4*k,4))[0]
        if kind=='format':
            fmt=orig.string(arg(2))
            values=tuple(orig.string(arg(i)) for i in (3,4)) if fmt==b'%s %s' else tuple(arg(i) for i in (3,4,5))
            u.mem_write(arg(1),fmt%values+b'\0')
        elif kind=='center':expected.append((0,0,d,320,orig.string(a),b,c,arg(1)))
        elif kind=='half':expected.append((1,c,d,b,orig.string(a),arg(1),arg(2),2))
        elif kind=='poll':u.reg_write(UC_X86_REG_EAX,int(event!=0))
        elif kind=='shade':
            coords=(a,d,b,c) if rgb_software else (d,b,c,arg(1))
            x,y,w,h=(v//scale for v in coords)
            expected.append((2,x,y,w,b'',h,0,0))
    rgb_software=name in ('START65L','START65H')
    for idx,kind,pop in [(0,'keyboard',0),(1,'format',0),(2,'center',4),(5,'driving',0),
                         (7,'poll',0),(9,'audio',0),(10,'key-release',0),(12,'shade',0 if rgb_software else 4),(13,'half',8)]:
        at=calls[idx];u.mem_write(at,b'\xc2'+struct.pack('<H',pop));u.hook_add(UC_HOOK_CODE,hook,kind,begin=at,end=at)
    count=0
    for placement in [(1,2),(6,3)]:
        for i,p in enumerate(placement):u.mem_write(rank+0xcc8*i,u32(p))
        for mask in range(4):
            for i in range(2):u.mem_write(flags+0xcc8*i,u32((mask>>i)&1))
            for selection in range(2):
                for blink in (0,32):
                    for event in (0,4,8,16,32):
                        for key,value in [(clock,blink),(choice,selection),(event_addr,event),(exited,0)]:
                            u.mem_write(key,u32(value))
                        expected.clear();observed.clear()
                        orig.run(pc,0,0)
                        new=C.c_int(selection)
                        action=lib.run(mask,C.byref(new),event,blink,*placement)
                        assert action==u.mem_read(exited,1)[0] and new.value==u.mem_read(choice,1)[0]
                        assert expected==observed,(name,mask,selection,event,expected,observed)
                        count+=1
    return dict(entry=hex(pc),cases=count,sha256=profiles[name]['image_sha256'])


if __name__=='__main__':
    labels=[s for s in Path('build/assessment/series/rally-dec/LOCAL/GAME.TXT').read_bytes().splitlines() if not s.startswith(b'*')][:16]
    with tempfile.TemporaryDirectory() as tmp:
        source=Path(tmp)/'result.c';dll=Path(tmp)/'result.dylib'
        source.write_text(shim)
        subprocess.run(['cc','-shared','-Iport/src',source,'-o',dll],check=True)
        lib=C.CDLL(str(dll))
        for i,label in enumerate(labels):lib.label(i,label)
        report={name:verify(name,pc,lib,labels) for name,pc in entries.items()}
    out=Path('build/verification/rally-f2/battle-results')
    out.mkdir(parents=True,exist_ok=True)
    (out/'routines.json').write_text(json.dumps(report,indent=2)+'\n')
    print(sum(v['cases'] for v in report.values()),'original/native finish cases')
