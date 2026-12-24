"""Execute each original material writer's packed extent guards before viewport clipping."""
import argparse
import ctypes
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP
from rally_f0_page_routes import decode, profiles
from verify_rally_car import Original


def compare(edition, dispatch, native):
    image=Path(profiles[edition]['image']).read_bytes()
    machine=Original(image)
    cpu=machine.u
    high=edition not in ('rally','START65L')
    report={}
    for entry in sorted({int(row[0],16) for row in dispatch.values()}):
        flat=entry==int(dispatch['128'][0],16)
        ops=list(decode.disasm(image[entry:entry+2500],entry))
        xcheck=next(i for i,op in enumerate(ops) if op.mnemonic=='jo')
        begin=next(i-1 for i in range(xcheck-3,xcheck-35,-1)
                   if ops[i].mnemonic==ops[i-1].mnemonic=='push')
        assert ops[begin].op_str==('ebx' if flat else 'eax') and ops[begin+1].op_str=='edx'
        pass_pc=ops[xcheck-2].address
        reject_pc=ops[xcheck].operands[0].imm
        hooks=[cpu.hook_add(UC_HOOK_CODE,lambda uc,*_:uc.emu_stop(),begin=pc,end=pc)
               for pc in (pass_pc,reject_pc)]
        tested=0
        for height in (0,1,199,479,4096,32750,32751,32752,32753,32767,32768,32769,65534,65535):
            for top in sorted({-32768,32767-height,-(height//2)}):
                bottom=top+height
                if bottom>32767:continue
                cpu.reg_write(UC_X86_REG_ESP,machine.STACK)
                cpu.reg_write(UC_X86_REG_EBX if flat else UC_X86_REG_EAX,(top if flat else bottom)&0xffff)
                cpu.reg_write(UC_X86_REG_EDX,(bottom if flat else top)&0xffff)
                cpu.emu_start(ops[begin].address,0,count=30)
                pc=cpu.reg_read(UC_X86_REG_EIP)
                assert pc in (pass_pc,reject_pc)
                assert (pc==pass_pc)==bool(native(height,flat,high)),(edition,hex(entry),top,height,hex(pc))
                tested+=1
        for hook in hooks:cpu.hook_del(hook)
        report[hex(entry)]=tested
    return report


def compare_polygons(edition, dispatch, native):
    image = Path(profiles[edition]['image']).read_bytes()
    machine = Original(image)
    cpu = machine.u
    high = edition not in ('rally', 'START65L')
    highcolour = edition not in ('rally', 'STARTH')
    report = {}
    for kind, entries in dispatch.items():
        entry = int(entries[0], 16)
        ops = list(decode.disasm(image[entry:entry+2500], entry))
        horizontal = next(i for i, op in enumerate(ops) if op.mnemonic == 'jo')
        reject = ops[horizontal].operands[0].imm
        accept = next(op.address for op in ops[horizontal+1:] if op.mnemonic == 'pop')
        reg = 'eax' if kind == '128' else 'ebx'
        screen = next(op.operands[1].mem.disp for op in ops if op.mnemonic == 'mov'
                      and op.op_str.startswith(f'eax, dword ptr [{reg} + 0x'))
        hooks = [cpu.hook_add(UC_HOOK_CODE, lambda uc,*_: uc.emu_stop(), begin=pc,end=pc)
                 for pc in (accept,reject)]
        cases = 0
        for width in (1,320,640,32750,32751,32752,32753,32767,32768,32769,65535):
            left = -(width + 1)//2
            for top,bottom in ((-12,31),(15,318),(-32768,-1),(0,32767),(-16384,16368)):
                points = [(left,top),(left+width,bottom),(left+1,top+1)]
                for order in ((0,1,2),(1,0,2),(2,1,0)):
                    poly = [points[i] for i in order]
                    for i,(x,y) in enumerate(poly):
                        cpu.mem_write(screen+4*i,struct.pack('<Hh',y & 65535,x))
                    cpu.mem_write(machine.CAR,struct.pack('<8H',0,0,0,3,0,4,8,0))
                    cpu.reg_write(UC_X86_REG_EAX,machine.CAR)
                    cpu.reg_write(UC_X86_REG_ESP,machine.STACK)
                    machine.i(machine.STACK,machine.RET)
                    cpu.emu_start(entry,machine.RET,count=3000)
                    pc=cpu.reg_read(UC_X86_REG_EIP)
                    assert pc in (accept,reject),(edition,kind,poly,hex(pc))
                    array=(ctypes.c_float*9)(*(v for x,y in poly for v in (x,y,1)))
                    result=native(array,len(poly),int(kind),highcolour,high)
                    assert bool(result)==(pc==accept),(edition,kind,poly,hex(pc),result)
                    cases+=1
        for hook in hooks:cpu.hook_del(hook)
        report[kind]=cases
    return report


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    dispatch=json.loads(Path('build/verification/rally-f0/material-selectors.json').read_bytes())['profiles']
    with tempfile.TemporaryDirectory() as work:
        lib=Path(work)/'height.dylib'
        source='#include "screamerrally/sr_draw_projection.h"\nint check(int h,int f,int hi){return rally_face_height_visible(h,f,hi); }\nint face(float p[][3],int n,int type,int rgb,int hi){return rally_face_extents_visible(p,n,type,rgb,hi,0);}'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',lib],input=source,text=True,check=True)
        library=ctypes.CDLL(str(lib))
        native=library.check
        result={ed:compare(ed,p['initial_dispatch'],native) for ed,p in dispatch.items()}
        polygons={ed:compare_polygons(ed,p['initial_dispatch'],library.face) for ed,p in dispatch.items()}
    print('full polygon extents', {ed:sum(r.values()) for ed,r in polygons.items()})
    args.output.write_text(json.dumps(dict(height=result,polygons=polygons),indent=2)+'\n')
    print({ed:sum(r.values()) for ed,r in result.items()})
