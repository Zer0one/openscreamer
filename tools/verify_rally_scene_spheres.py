"""Execute the original whole-object visibility branches in solo, mirror and split viewports."""
import ctypes
import json
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_ESI,
                               UC_X86_REG_EIP,UC_X86_REG_ESP)
from capture_rally_object_order import sites
from rally_f0_replays import Original,stack
from rally_menu_fixups import profiles,decoder


def check(ed,fn):
    image=Path(profiles[ed]['image']).read_bytes()
    _,key,_=sites(image)
    ops=list(decoder.disasm(image[key:key+270],key))
    begin=next(op.address for op in ops if op.op_str=='eax, esi' and op.mnemonic=='sub')
    tests=[op for op in ops if op.mnemonic in ('cmp','add') and op.op_str.startswith('eax, dword ptr [0x')]
    far,cx,_,right,cy,_,bottom=[struct.unpack_from('<I',image,op.address+op.size-4)[0] for op in tests[:7]]
    reject=next(int(op.op_str,16) for op in ops if op.address>begin and op.mnemonic=='jg')
    keep=next(ops[i+2].address for i,op in enumerate(ops) if op.address==tests[6].address)
    mirror=next(struct.unpack_from('<I',image,op.address+2)[0] for op in ops if op.mnemonic=='test' and op.op_str.endswith('], 1'))
    guest=Original.from_image(image,{}).machine
    for pc in (keep,reject):
        guest.hook_add(UC_HOOK_CODE,lambda uc,*_: uc.emu_stop(),begin=pc,end=pc)
    scale=1 if ed in ('rally','START65L') else 2
    pos=ctypes.c_int32*3
    rng=random.Random(243)
    outcomes=[0,0]
    for extent,center,reflected in ((200*scale,130*scale,0),(35*scale,int(35*scale*.65),1),
                                    (100*scale-2,int((100*scale-2)*.65),0)):
        for distance in (20000,43808,50000):
            for address,v in ((far,-distance),(cx,80*scale),(cy,center>>1),(right,160*scale-1),(bottom,extent>>1),(mirror,reflected)):
                guest.mem_write(address,struct.pack('<i',v))
            for n in range(250):
                radius=rng.choice((0,100,1500,10000,12978))
                z=rng.choice((radius-1,radius,radius+1,-distance-radius-1,-distance-radius,-distance-radius+1,
                              rng.randrange(-60000,1000)))
                x,y=rng.choices(range(-55000,55001),k=2)
                for reg,v in ((UC_X86_REG_EAX,z),(UC_X86_REG_EDX,x),(UC_X86_REG_ECX,y),(UC_X86_REG_ESI,radius),
                              (UC_X86_REG_ESP,stack+0x8000)):
                    guest.reg_write(reg,v & 0xffffffff)
                guest.emu_start(begin,0,count=110)
                pc=guest.reg_read(UC_X86_REG_EIP)
                assert pc in (keep,reject)
                got=fn(pos(x,y,z),radius,distance,scale,reflected,center>>1,extent>>1)
                assert got==(pc==keep),(ed,x,y,z,radius,hex(pc),hex(keep),got)
                outcomes[got]+=1
    return dict(cases=sum(outcomes),rejected=outcomes[0],retained=outcomes[1])


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as work:
        lib=Path(work)/'scene.dylib'
        source='''#include "screamerrally/sr_draw_order.h"
        int test(const int *v,int r,int f,int scale,int m,int cy,int bottom){
            const rally_rotation identity={{{16384,0,0},{0,16384,0},{0,0,16384}}};
            return rally_sphere_in_view(v,&identity,r,f,scale,m,cy,bottom);
        }'''
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',lib],text=True,input=source,check=True)
        fn=ctypes.CDLL(str(lib)).test
        result={ed:check(ed,fn) for ed in ('rally','STARTH','START65L','START65H','rally-3dfx')}
        out=Path('build/verification/rally-f5/scene-order/spheres.json')
        out.parent.mkdir(parents=True,exist_ok=True)
        out.write_text(json.dumps(result,indent=2)+'\n')
        print(result)
