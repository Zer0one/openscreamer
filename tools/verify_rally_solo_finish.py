"""Compare the opening solo result draw list and its four-second boundary with DOS."""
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

entries={
    'rally':(0x3b6c4,0x3be90,0x3c6c4), 'STARTH':(0x3ba54,0x3c22c,0x3ca78),
    'START65L':(0x3c37c,0x3cb44,0x3d36c), 'START65H':(0x3c714,0x3cee4,0x3d720),
    'rally-3dfx':(0x4c8e4,0x4d0bc,0x4d908),
}
emit=C.CFUNCTYPE(None,C.c_int,C.c_char_p,C.c_int,C.c_int,C.c_int)
shim=r'''
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_hud_instruments.h"
static char rally_game_text[64][40];
static void (*s2_text_centred)(int,const char*,int,int,int);
'''+code('screamerrally/sr_hud_solo_result')+r'''
void init(void *cb){s2_text_centred=cb;}
void label(int i,const char *s){snprintf(rally_game_text[i],40,"%s",s);}
void draw(int mode,int place,float total,float best,float timer,unsigned flags){
    rally_session s={0};s.mode=mode;s.place[0]=place;
    s.timing[0].race_time=total;s.timing[0].best_lap=best;
    rally_solo_finish_opening(&s,timer,flags);
}
'''
def verify(name,mode,pc,native,labels):
    orig=Original(name)
    blob=Path(profiles[name]['image']).read_bytes()
    ins=list(decode.disasm(blob[pc:pc+512],pc))
    code=ins[:next(i for i,x in enumerate(ins) if x.mnemonic=='ret')+1]
    calls=[i.operands[0].imm for i in code if i.mnemonic=='call']
    machine=orig.machine
    def first(mnem,prefix):
        return next(i for i in code if i.mnemonic==mnem and i.op_str.startswith(prefix))
    def mem(mnem,prefix,operand):
        return first(mnem,prefix).operands[operand].mem.disp
    total=mem('push','dword ptr [eax +',0)
    table=mem('mov','eax, dword ptr [0x',1)-(23 if mode==4 else 7)*4
    timer=mem('fld','dword ptr [',0)
    step=[i.operands[0].mem.disp for i in code if i.mnemonic=='fld'][-1]
    status=mem('test','byte ptr [',0)
    threshold=mem('fcomp','dword ptr [',0)
    assert struct.unpack('<f',machine.mem_read(threshold,4))==(4.,)
    keyboard,centre=calls[:2]
    clock=calls[2] if mode==4 else calls[-2]
    format_service=int(orig.functions[clock]['calls'][-1],16)
    for i,s in enumerate(labels):
        pos=stack+0x200+i*64
        machine.mem_write(table+4*i,u32(pos));machine.mem_write(pos,s+b'\0')
    expected=[];observed=[]
    @emit
    def output(*args):observed.append(args)
    native.init(output)
    def service(uc,at,size,kind):
        a,d,b,c,sp=[uc.reg_read(r) for r in (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP)]
        def arg(n):return int.from_bytes(uc.mem_read(sp+4*n,4),'little')
        if kind=='draw':expected.append((d,orig.string(a),b,c,arg(1)))
        if kind=='format':
            fmt=orig.string(arg(2))
            vals=[orig.string(arg(i)) for i in (3,4)] if fmt==b'%s %s' else [arg(i) for i in (3,4,5)]
            uc.mem_write(arg(1),(fmt%tuple(vals) if b'%' in fmt else fmt)+b'\0')
    for at,kind,pop in ((keyboard,'keyboard',0),(centre,'draw',4),(format_service,'format',0)):
        machine.mem_write(at,b'\xc2'+struct.pack('<H',pop));machine.hook_add(UC_HOOK_CODE,service,kind,begin=at,end=at)
    # The second stage has a different contract. Return immediately on its entry.
    beyond=first('jae','').operands[0].imm
    machine.mem_write(beyond,bytes(machine.mem_read(code[-8].address,code[-1].address+1-code[-8].address)))
    count=0
    for rank in (1,2,6):
        if mode!=4:machine.mem_write(mem('mov','ebx, dword ptr [eax +',1),u32(rank))
        for race,best in ((61.125,19.75),(3599.999,3599.999)):
            for start in (0.,3.99,4.,4.01):
                for flags in (0,8):
                    for addr,val in ((timer,start),(step,.04),(total,race),(total+8,best)):
                        machine.mem_write(addr,struct.pack('<f',val))
                    machine.mem_write(status,u32(flags))
                    expected.clear();observed.clear()
                    orig.run(pc,0,0)
                    native.draw(mode,rank,race,best,start,flags)
                    assert observed==expected,(name,mode,start,rank,flags,expected,observed)
                    count+=1
    return dict(entry=hex(pc),cases=count,following_stage=hex(beyond))

if __name__=='__main__':
    labels=[s for s in Path('build/assessment/series/rally-dec/LOCAL/GAME.TXT').read_bytes().splitlines() if not s.startswith(b'*')][:41]
    with tempfile.TemporaryDirectory() as t:
        src=Path(t)/'test.c';library=Path(t)/'test.dylib';src.write_text(shim)
        subprocess.run(['cc','-shared','-Iport/src',src,'-o',library],check=True)
        native=C.CDLL(str(library));native.draw.argtypes=[C.c_int,C.c_int,C.c_float,C.c_float,C.c_float,C.c_uint]
        for i,s in enumerate(labels):native.label(i,s)
        report={n:[verify(n,m,pc,native,labels) for m,pc in zip((1,2,4),pcs)] for n,pcs in entries.items()}
    out=Path('build/verification/rally-f2/solo-results');out.mkdir(exist_ok=True,parents=True)
    (out/'opening.json').write_text(json.dumps(report,indent=2)+'\n')
    print(sum(row['cases'] for rows in report.values() for row in rows),'solo result comparisons')
