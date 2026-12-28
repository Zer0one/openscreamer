"""Execute the original league sort and report draw with tied and distinct point totals."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP,UC_X86_REG_EIP
from rally_f0_page_routes import decode,profiles,read,stack
from rally_f0_replays import Original,u32
from verify_rally_solo_finish import entries
from source_tree import code

emit=C.CFUNCTYPE(None,C.c_int,C.c_int,C.c_int,C.c_int,C.c_char_p)
shim=r"""
#include <stdio.h>
static char sr_strings[200][40]={[15]="NEXT",[159]="DONE",[160]="LEFT"};
static void (*send)(int,int,int,int,const char*);
static void s2_sprite_centred(int y,int id){send(y,id,0,0,"");}
static void s2_text_centred(int y,const char*s,int font,int clr,int gap){send(y,font,clr,gap,s);}
"""+code('screamerrally/sr_menu_league_report')+r"""
void report(int *points,int round,int rounds,int ticks,void *cb){send=cb;static const char names[6][4]={"ABC","CP1","CP2","CP3","CP4","CP5"};sr_league_report(points,names,6,round,rounds,ticks);}
"""
def verify(name,lib):
    orig=Original(name);u=orig.machine;raw=Path(profiles[name]['image']).read_bytes()
    pc=int(read('page-catalog/'+name+'-routes')['award_return']['owner'],16)
    ins=list(decode.disasm(raw[pc:pc+0xf00],pc))
    def locate(mn,op,start=0):return next(i for i in range(start,len(ins)) if ins[i].mnemonic==mn and ins[i].op_str==op)
    sort=locate('mov','ecx, 0x6c')
    begin=ins[sort-16].address
    points=next(x.operands[1].mem.disp for x in ins[sort-12:sort] if x.op_str.startswith('ebx, dword ptr [ecx +'))
    sort_end=next(ins[i+1].address for i in range(sort,len(ins)) if ins[i].mnemonic=='call')
    pos=locate('mov','edi, 0x26')
    draw=ins[pos-2].address;title=ins[pos+1].operands[0].imm
    count=ins[pos+3].operands[1].mem.disp
    first_text=next(i for i in range(pos+2,len(ins)) if ins[i].mnemonic=='call')
    fmt=ins[first_text].operands[0].imm
    text=next(x.operands[0].imm for x in ins[first_text+1:] if x.mnemonic=='call')
    base=next(i for i in range(first_text,len(ins)) if ins[i].op_str.startswith('eax, dword ptr [0x') and ins[i].op_str.endswith(', 0x1c'))
    league=ins[base].operands[1].mem.disp
    round_at=ins[base+1].operands[1].mem.disp
    rounds=ins[base+2].operands[1].mem.disp
    done=next(x.operands[1].mem.disp for x in ins[base+3:] if x.op_str.startswith('ebp, dword ptr [0x'))
    flash=locate('and','eax, 0x7f',base);ticks=ins[flash-1].operands[1].mem.disp
    end=ins[flash+2].operands[0].imm
    expected=[];actual=[]
    @emit
    def collect(*args):actual.append(args)
    def hook(uc,at,size,kind):
        a,d,b,c,sp=[uc.reg_read(r) for r in (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP)]
        def arg(i):return int.from_bytes(u.mem_read(sp+4*i,4),'little')
        if kind=='title':expected.append((d,a,0,0,b''))
        elif kind=='text':expected.append((d,b,c,arg(1),orig.string(a)))
        else:
            pattern=orig.string(arg(2))
            data=(arg(3),orig.string(arg(4)),arg(5)) if b'%c' in pattern else (orig.string(arg(3)),arg(4))
            u.mem_write(arg(1),pattern%data+b'\0')
    for addr,k,pop in ((title,'title',0),(text,'text',4),(fmt,'format',0)):
        u.mem_write(addr,b'\xc2'+struct.pack('<H',pop));u.hook_add(UC_HOOK_CODE,hook,k,begin=addr,end=addr)
    for offset,label in ((0,b'DONE'),(4,b'LEFT'),(-144*4,b'NEXT')):
        addr=stack+0x1000+offset*2;u.mem_write(addr,label+b'\0');u.mem_write(done+offset,u32(addr))
    for i,n in enumerate(('ABC','CP1','CP2','CP3','CP4','CP5')):u.mem_write(points-4+12*i,n.encode()+b'\0')
    def execute(a,b):
        u.emu_start(a,b,count=30000);assert u.reg_read(UC_X86_REG_EIP)==b
    total=0
    for scores in ([0]*6,[1,10,1,6,0,1],[70,60,50,40,30,20],[0,10,20,30,40,50],[3,3,3,3,6,3]):
        for i,val in enumerate(scores):u.mem_write(points+12*i,u32(val))
        for round_number in (1,3,4):
            for blink in (0,63,64,127):
                for a,v in ((count,6),(league,0),(round_at,round_number),(ticks,blink)):u.mem_write(a,u32(v))
                n=int.from_bytes(u.mem_read(rounds,4),'little');assert n==4
                u.reg_write(UC_X86_REG_ESP,stack+0x8000);execute(begin,sort_end)
                expected.clear();actual.clear();execute(draw,end)
                lib.report((C.c_int*6)(*scores),round_number,n,blink,collect)
                assert expected==actual,(name,scores,round_number,expected,actual)
                total+=1
    return dict(entry=hex(pc),cases=total)
if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        src=Path(tmp)/'report.c';dylib=src.with_suffix('.dylib');src.write_text(shim)
        subprocess.run(['cc','-dynamiclib','-Iport/src',src,'-o',dylib],check=True)
        lib=C.CDLL(str(dylib));data={n:verify(n,lib) for n in entries}
    out=Path('build/verification/rally-f2/solo-results/league-report.json');out.parent.mkdir(parents=True,exist_ok=True)
    out.write_text(json.dumps(data,indent=2)+'\n')
    print(sum(x['cases'] for x in data.values()),'original/native league reports')
