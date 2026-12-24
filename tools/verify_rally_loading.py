"""Execute all five original loading callbacks against identifiable DOS rank tables."""
import ctypes as C
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_ESP,UC_X86_REG_EIP
from rally_f0_page_routes import decode,profiles,read,stack
from rally_f0_replays import Original,u32
from source_tree import code

ASSETS=Path('build/assessment/series/rally-dec')
TEXT=[l for l in (ASSETS/'LOCAL/STRINGS.TXT').read_bytes().splitlines() if not l.startswith(b'*')]
BUFFER=(C.c_char*32)*2


def fixture():
    block=bytearray(34048)
    for group in range(105):
        off=0x9f4+300*group
        struct.pack_into('<f',block,off,3599.999 if group%4==0 else 12.061+group*.9031)
        block[off+60:off+64]=f'{group:03}'.encode()+b'\0'
    return bytes(block)


def exercise(name,native,scores):
    scale=1 if name in ('rally','START65L') else 2
    pc=int(read('requirement-coverage')['original_addresses']['F2.22'][name]['at'],16)
    image=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    original=Original(name)
    machine=original.machine
    functions=[int(x,16) for x in original.functions[pc]['calls']]
    init,fmt,_,load=functions[:4]
    final=functions[-1]
    metric,writer=functions[7:9]
    ops=list(decode.disasm(image[pc:pc+2300],pc))
    setup=next(i for i,op in enumerate(ops) if op.mnemonic=='call' and op.operands[0].imm==functions[6])
    gate=ops[setup+1]
    category_addr=gate.operands[1].mem.disp
    context=next(o.operands[1].imm for o in ops[setup+1:] if o.mnemonic=='mov' and o.op_str.startswith('eax, 0x') and o.operands[1].imm>0x100000)
    title=next(o.operands[1].mem.disp for o in ops[setup+2:] if o.mnemonic=='mov' and o.op_str.startswith('esi, dword ptr [0x'))
    # The first track-index load prepares the character in load_%c%c.bkk.
    circuit=next(op.operands[1].mem.disp for i,op in enumerate(ops[:setup]) if op.mnemonic=='mov' and
                 op.op_str.startswith('eax, dword ptr [0x') and any(q.op_str.endswith('0x31') for q in ops[i+1:i+5]))
    base=int(read('choice-roundtrip')[name]['decoded_base'],16)
    machine.mem_write(base,scores)
    for i in range(2):
        address=stack+0x400+64*i
        machine.mem_write(address,TEXT[20+i]+b'\0')
        machine.mem_write(title+4*i,u32(address))
    data=0x700000
    machine.mem_map(data,0x100000)
    font=(ASSETS/'GRAF2'/('MENUH.FNT' if scale==2 else 'MENUL.FNT')).read_bytes()
    n=font[0];pos=1+32*n
    machine.mem_write(data,font[1:pos])
    glyphs=data+0x10000
    for i in range(n):
        size=8*struct.unpack_from('<I',font,1+i*32+8)[0]
        machine.mem_write(glyphs+1280*i,font[pos:pos+size]);pos+=size
    shift=4 if name in ('rally','STARTH') else 0
    for off,val in ((0x40,data+0x30000),(0x44,n),(0x48,glyphs),(0x4c,data),(0x54,data+0x20000)):
        machine.mem_write(context+shift+off,u32(val))
    seen=[]
    assets=[]
    def hook(uc,addr,size,_):
        sp=uc.reg_read(UC_X86_REG_ESP)
        def arg(i):return int.from_bytes(uc.mem_read(sp+i*4,4),'little')
        if addr==fmt:
            f=original.string(arg(2))
            nums=[arg(i+3) for i in range(f.count(b'%'))]
            if f==b'%s %s':nums=[original.string(x) for x in nums]
            out=f%tuple(nums)
            if b'.bkk' in out:assets.append(out.decode())
            uc.mem_write(arg(1),out+b'\0')
        elif addr==writer:
            x,y,ptr=(uc.reg_read(r) for r in (UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX))
            seen.append((original.string(ptr).decode('latin1'),x,y,arg(1),arg(2),arg(3)))
    for fn,pop in ((init,0),(fmt,0),(writer,12)):
        machine.mem_write(fn,b'\xc2'+struct.pack('<H',pop))
        machine.hook_add(UC_HOOK_CODE,hook,begin=fn,end=fn)
    end=next(op.address for op in ops if op.mnemonic=='call' and op.operands[0].imm==final)
    src=(C.c_char*len(scores)).from_buffer_copy(scores)
    report={}
    for track in range(7):
        for category in (-1,0,1,2,3,4):
            for length in (range(4) if category in (0,1,2) else (1,)):
                machine.mem_write(circuit,u32(track))
                machine.mem_write(category_addr,u32(category&0xffffffff))
                machine.mem_write(base+0x40,u32(length))
                machine.reg_write(UC_X86_REG_ESP,stack+0x8000)
                assets.clear();seen.clear()
                uc=machine
                startload=next(op.address for op in ops if op.mnemonic=='call' and op.operands[0].imm==load)
                uc.emu_start(pc,startload,count=2000)
                assert [a.lower() for a in assets]==[f'load_{track+1}{"h" if scale==2 else "l"}.bkk']
                uc.emu_start(gate.address,end,count=25000)
                assert uc.reg_read(UC_X86_REG_EIP)==end
                out=BUFFER()
                active=native(src,category,track,length,C.byref(out))
                assert bool(active)==(category in (0,1,2))
                labels=([TEXT[20].decode(),out[0].value.decode(),TEXT[21].decode(),out[1].value.decode()] if active else [])
                assert labels==[r[0] for r in seen],(name,track,category,length,labels,seen)
                report[f'{track+1}/{category}/{length}']=list(seen)
    return report


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as path:
        lib=Path(path)/'loading.dylib'
        cmd=['cc','-shared','-Iport/src','port/src/screamerrally/sr_save_choice.c','-x','c','-','-o',lib]
        subprocess.run(cmd,input='#include "screamerrally/sr_hud_instruments.h"\n#include "screamerrally/sr_save_choice.h"\n'+code('screamerrally/sr_race_loading')+'int records(const rally_choice_disk *s,int c,int t,int n,char r[2][32]){return rally_loading_records(s,c,t,n,r);}',text=True,check=True)
        draw=C.CDLL(str(lib)).records
        draw.argtypes=[C.c_void_p,C.c_int,C.c_int,C.c_int,C.c_void_p]
        data=fixture()
        result={}
        for name in profiles:
            if name!='s2':
                result[name]=exercise(name,draw,data)
                print(name,len(result[name]),flush=True)
        path=Path('build/verification/rally-f2/loading-original.json')
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_text(json.dumps(result,indent=2)+'\n')
