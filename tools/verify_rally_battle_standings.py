"""Compare Battle's lap, position and lead-icon draws for both local drivers."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_ESP,UC_X86_REG_EBP,UC_X86_REG_EIP

from rally_f0_replays import Original,u32
from rally_f0_page_routes import decode,hud_entries,profiles,stack
from source_tree import code

shim=r'''
#include <stdio.h>
#include <stdlib.h>
static int g_s,g_hud_native;
static int (*text)(int,int,const char*,int,int,int);
static void (*sprite)(int,int,int);
static int s2_text(int x,int y,const char*s,int f,int c,int gap){
    if (!g_hud_native) abort();
    return text(x,y,s,f,c,gap);
}
static void hud_sprite_px(int x,int y,int id){sprite(x,y,id);}
'''+code('screamerrally/sr_hud_split')+r'''
void init(int scale,void *draw,void *icon){g_s=scale;text=draw;sprite=icon;}
void row(int player,int lap,int target,int place,int flags){rally_battle_standing(player,lap,target,place,flags);}
'''
Text=C.CFUNCTYPE(C.c_int,C.c_int,C.c_int,C.c_char_p,C.c_int,C.c_int,C.c_int)
Icon=C.CFUNCTYPE(None,C.c_int,C.c_int,C.c_int)


def verify(name,lib):
    original=Original(name)
    uc=original.machine
    blob=Path(profiles[name]['image']).read_bytes()
    pc=hud_entries[name][0]
    fn=original.functions[pc]
    code=list(decode.disasm(blob[pc:pc+fn['bytes']],pc))
    start=next(i.address for i in code if i.op_str=='edi, 5')
    ops=[i for i in code if i.address>=start]
    end=next(i.operands[0].imm for i in ops if i.mnemonic=='jge')
    laps=next(i.operands[1].mem.disp for i in ops if i.mnemonic=='mov' and 'dword ptr [esi +' in i.op_str)
    target=next(i.operands[1].mem.disp for i in ops if i.op_str.startswith('ebx, dword ptr [0x'))
    place=next(i.operands[0].mem.disp for i in ops if i.mnemonic=='cmp' and 'dword ptr [esi +' in i.op_str)
    flags=next(i.operands[0].mem.disp for i in ops if i.mnemonic=='test' and 'byte ptr [esi +' in i.op_str)
    timer=next(i.operands[0].mem.disp for i in ops if i.mnemonic=='fcomp')
    calls=[int(x,16) for x in fn['calls']]
    drawn=[]
    native=[]
    scale=2 if name in ('STARTH','START65H','rally-3dfx') else 1
    def width(s):
        # Controlled font measure shared by the original and native callers.
        return 7*scale*len(s)+1
    @Text
    def text(x,y,s,f,c,gap):
        native.append(('text',x,y,s.decode(),f,c,gap))
        return width(s)
    @Icon
    def icon(x,y,s):
        native.append(('sprite',x,y,s))
    lib.init(scale,text,icon)
    def capture(uc,addr,size,kind):
        a,d,b,c,sp=[uc.reg_read(r) for r in (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP)]
        def arg(i):
            return struct.unpack('<i',uc.mem_read(sp+4*i,4))[0]
        if kind=='format':
            fmt=original.string(arg(2)).decode()
            args=(arg(3),arg(4)) if fmt=='%d%c' else arg(3)
            uc.mem_write(arg(1),(fmt%args).encode()+b'\0')
        elif kind=='measure': uc.mem_write(d,u32(width(original.string(c))))
        elif kind=='text': drawn.append(('text',d,b,original.string(c).decode(),arg(1),arg(2),arg(3)))
        elif kind=='sprite': drawn.append(('sprite',d,b,c))
    for idx,kind,pop in [(4,'format',0),(5,'measure',8),(6,'text',12),(9,'sprite',0),
                         (12,'overlay',0),(13,'overlay',0)]:
        at=calls[idx]
        uc.mem_write(at,b'\xc2'+struct.pack('<H',pop))
        uc.hook_add(UC_HOOK_CODE,capture,kind,begin=at,end=at)
    uc.mem_write(timer,u32(0))
    cases=0
    for limit in (1,3,5,10):
        uc.mem_write(target,u32(limit))
        for finished in range(4):
            for completed in (0,limit-1,limit,limit+1):
                for lead in (0,1):
                    native.clear()
                    drawn.clear()
                    for i in range(2):
                        lap=max(completed-i,0)
                        pos=1 if lead==i else 2+i
                        flag=(finished>>i)&1
                        for address,value in [(laps,lap),(place,pos),(flags,flag)]:
                            uc.mem_write(address+i*0xcc8,u32(value))
                        lib.row(i,lap,limit,pos,flag)
                    uc.reg_write(UC_X86_REG_EBP,stack+0x6000)
                    uc.reg_write(UC_X86_REG_ESP,stack+0x5c00)
                    uc.emu_start(start,end,count=1500)
                    assert uc.reg_read(UC_X86_REG_EIP)==end
                    assert native==drawn,(name,completed,native,drawn)
                    cases+=1
    return dict(entry=hex(pc),cases=cases,sha256=profiles[name]['image_sha256'])


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        src=Path(tmp)/'standing.c'
        dll=Path(tmp)/'standing.dylib'
        src.write_text(shim)
        subprocess.run(['cc','-shared','-Iport/src',src,'-o',dll],check=True)
        lib=C.CDLL(str(dll))
        report={n:verify(n,lib) for n in profiles if n!='s2'}
    out=Path('build/verification/rally-f2/battle-instruments')
    out.mkdir(parents=True,exist_ok=True)
    (out/'standing.json').write_text(json.dumps(report,indent=2)+'\n')
    print(sum(v['cases'] for v in report.values()),'two-player lap and position draw lists matched')
