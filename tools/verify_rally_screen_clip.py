"""Compare complete clipped vertex rings against each original textured screen walker."""
import argparse
import ctypes as C
import json
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EBX,
    UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EFLAGS, UC_X86_REG_ESI,
    UC_X86_REG_EDI, UC_X86_REG_EIP, UC_X86_REG_ESP, UC_X86_REG_FPCW)
from rally_f0_page_routes import decode, profiles, read
from verify_rally_car import Original


class Vertex(C.Structure):
    _fields_ = [('x',C.c_int),('y',C.c_int),('u',C.c_float),('v',C.c_float),('z',C.c_float)]


def material_walkers(edition):
    slots=read('original-render-tables')['profiles'][edition]['consecutive_fixup_slots']
    image=Path(profiles[edition]['image']).read_bytes()
    def edge_branch(material):
        entry=int(slots[material//4]['initial_target'],16)
        ops=list(decode.disasm(image[entry:entry+3000],entry))
        guard=next(i for i,op in enumerate(ops) if op.mnemonic=='jo')
        return next(op.operands[0].imm for op in ops[guard:] if op.mnemonic=='jmp')
    wrapper=edge_branch(0)
    textured=next(op.operands[0].imm for op in decode.disasm(image[wrapper:wrapper+80],wrapper) if op.mnemonic=='call')
    return textured,edge_branch(128)


def screen_layout(image,entry):
    ops=list(decode.disasm(image[entry:entry+0x800],entry))
    depth=next(op.operands[1].mem.disp for op in ops if op.mnemonic=='lea' and op.op_str.startswith('ebp, ['))
    sides=[op.operands[1].imm for op in ops if op.bytes[0]==0xbb and op.size==5]
    assert len(sides)==3 and sides[:2]==[0,0]
    lower=next(ops[i] for i in range(len(ops)-3)
               if ops[i].mnemonic==ops[i+1].mnemonic=='mov' and ops[i].op_str.startswith('ebx, dword ptr')
               and ops[i+1].op_str.startswith('eax, dword ptr') and ops[i+3].op_str=='eax, ebx')
    return depth,sides[2],lower.address+lower.disp_offset


def compare(edition, entry, clip):
    image = Path(profiles[edition]['image']).read_bytes()
    machine = Original(image)
    cpu = machine.u
    depth,right,operand=screen_layout(image,entry)
    lower=struct.unpack_from('<I',image,operand)[0]
    rng = random.Random(1997)
    result = {}
    for bottom in (200*(right+1)//320, 100*(right+1)//320-2, 35*(right+1)//320):
        machine.i(lower,bottom)
        cases=0
        for _ in range(120):
            x0,x1=sorted(rng.sample(range(-right//2,right*3//2),2))
            y0,y1=sorted(rng.sample(range(-bottom//2,bottom*3//2),2))
            xy=[(x0,y0),(x1,y0+3),(x1-4,y1),(x0+2,y1-1)]
            if _%3==0:xy.pop(1)
            if _%2:xy.reverse()
            rows=[(x,y,rng.randrange(-1024,1024),rng.randrange(-1024,1024),rng.randrange(-12000,1)) for x,y in xy]
            source=machine.CAR
            cpu.mem_write(source,b''.join(struct.pack('<4h',y,x,u,v) for x,y,u,v,z in rows))
            cpu.mem_write(depth,struct.pack('<'+'i'*len(rows),*(r[4] for r in rows)))
            machine.i(machine.STACK,machine.RET)
            for reg,value in ((UC_X86_REG_EAX,max(y for x,y in xy)),(UC_X86_REG_EDX,min(y for x,y in xy)),
                              (UC_X86_REG_EBX,min(x for x,y in xy)<<16),(UC_X86_REG_EBP,max(x for x,y in xy)<<16),
                              (UC_X86_REG_ECX,len(rows)),(UC_X86_REG_ESI,source),(UC_X86_REG_ESP,machine.STACK)):
                cpu.reg_write(reg,value & 0xffffffff)
            cpu.reg_write(UC_X86_REG_EFLAGS,2)
            cpu.reg_write(UC_X86_REG_FPCW,0x127f)
            cpu.emu_start(entry,machine.RET,count=10000)
            flags=cpu.reg_read(UC_X86_REG_EFLAGS)
            original=[]
            if bool(flags&128)==bool(flags&2048):
                size=cpu.reg_read(UC_X86_REG_ECX)
                assert 3<=size<=24
                address=cpu.reg_read(UC_X86_REG_ESI)
                for i in range(size):
                    y,x,u,v=struct.unpack('<4h',cpu.mem_read(address+i*8,8))
                    original.append((x,y,u,v,machine.geti(depth+4*i)))
            poly=(Vertex*24)(*(Vertex(*row) for row in rows))
            n=clip(poly,len(rows),right,bottom,0)
            actual=[(p.x,p.y,round(p.u),round(p.v),round(p.z)) for p in poly[:n]]
            assert actual==original,(edition,bottom,rows,actual,original)
            cases+=1
        result[bottom]=cases
    return result


def compare_flat(edition, entry, clip):
    image=Path(profiles[edition]['image']).read_bytes()
    machine=Original(image)
    cpu=machine.u
    ops=list(decode.disasm(image[entry:entry+1000],entry))
    assert ops[0].op_str=='eax, esi'
    source=ops[1].operands[1].mem.disp
    end=next(op.address for i,op in enumerate(ops) if op.op_str=='eax, ecx' and ops[i+1].op_str=='eax, 2')
    bottom_addr=next(op.operands[1].mem.disp for op in ops if op.mnemonic=='cmp' and op.op_str.startswith('bx, word ptr ['))
    right=next(op.operands[1].imm>>16 for op in ops if op.mnemonic=='cmp' and op.op_str.startswith('dword ptr [') and op.operands[1].imm>0xffff)
    cpu.hook_add(UC_HOOK_CODE,lambda uc,*_: uc.emu_stop(),begin=machine.RET,end=machine.RET)
    rng=random.Random(741)
    count=0
    for bottom in (200 if right<320 else 400,98 if right<320 else 198,35 if right<320 else 70):
        machine.i(bottom_addr,bottom)
        for _ in range(160):
            x0,x1=sorted(rng.sample(range(-right//2,right*3//2),2))
            y0,y1=sorted(rng.sample(range(-bottom//2,bottom*3//2),2))
            xy=[(x0,y0),(x1,y0+3),(x1-4,y1),(x0+2,y1-1)]
            if _%3==0:xy.pop(1)
            if _%2:xy.reverse()
            packed=b''.join(struct.pack('<hh',y,x) for x,y in xy)
            cpu.mem_write(source,packed*2)
            machine.i(machine.STACK,machine.RET)
            for reg,value in ((UC_X86_REG_ESI,min(x for x,y in xy)<<16),(UC_X86_REG_ECX,max(x for x,y in xy)<<16),
                              (UC_X86_REG_EDX,((len(xy)-1)<<16)|(max(y for x,y in xy)&65535)),
                              (UC_X86_REG_EBX,min(y for x,y in xy)&65535),(UC_X86_REG_EDI,source+2*len(packed)),
                              (UC_X86_REG_ESP,machine.STACK)):
                cpu.reg_write(reg,value & 0xffffffff)
            cpu.reg_write(UC_X86_REG_EFLAGS,2)
            cpu.emu_start(entry,end,count=10000)
            original=[]
            if cpu.reg_read(UC_X86_REG_EIP)==end:
                size=cpu.reg_read(UC_X86_REG_ECX)
                assert size<=24
                address=cpu.reg_read(UC_X86_REG_ESI)
                original=[(x,y) for y,x in struct.iter_unpack('<hh',cpu.mem_read(address,size*4))]
            poly=(Vertex*24)(*(Vertex(x,y,0,0,-300) for x,y in xy))
            n=clip(poly,len(xy),right,bottom,1)
            actual=[(v.x,v.y) for v in poly[:n]]
            assert actual==original,(edition,xy,actual,original)
            count+=1
    return count


def live_packets(root, clip):
    report={}
    for path in sorted(root.rglob('screen-polygons.json')):
        packets=json.loads(path.read_bytes())
        changed=vertices=0
        for packet in packets:
            rows=packet['input']
            poly=(Vertex*24)(*(Vertex(*r) for r in rows))
            n=clip(poly,len(rows),packet['right'],packet['bottom'],0)
            actual=[[p.x,p.y,round(p.u),round(p.v),round(p.z)] for p in poly[:n]]
            assert actual==packet['output'],(path,rows,actual,packet['output'])
            vertices+=n
            changed+=actual!=rows
        assert changed
        report[path.parent.name]=dict(polygons=len(packets),changed=changed,output_vertices=vertices)
    assert len(report)==5,report
    return report


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--live',type=Path,help='directory containing original race packets for all five editions')
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        lib=Path(work)/'clip.dylib'
        source='#include "screamerrally/sr_draw_clip.h"\nint clip(rally_screen_vertex *p,int n,int r,int b,int flat){return rally_screen_clip(p,n,r,b,flat);}'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',lib],input=source,text=True,check=True)
        clip=C.CDLL(str(lib)).clip
        result={}
        for edition in profiles:
            textured,flat=material_walkers(edition)
            result[edition]=dict(textured=compare(edition,textured,clip),flat=compare_flat(edition,flat,clip),
                                 textured_entry=hex(textured),flat_entry=hex(flat))
        if args.live:result['race']=live_packets(args.live,clip)
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print(result)
