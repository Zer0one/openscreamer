"""Run the main-view projection and both near-edge walks in each DOS software edition."""
import argparse
import ctypes as C
import json
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from unicorn.x86_const import (UC_X86_REG_EBP, UC_X86_REG_EBX, UC_X86_REG_ECX,
                               UC_X86_REG_EDI, UC_X86_REG_ESI, UC_X86_REG_ESP, UC_X86_REG_EIP)
from rally_menu_fixups import profiles,decoder
from verify_rally_car import Original

# Main-view transform, incoming and outgoing cuts of the reflective polygon.
PATHS={
    'rally':(0x6f3c0,0xcb915,0xcba5d,1),
    'STARTH':(0x6f7e0,0xcae1d,0xcaf69,2),
    'START65L':(0x69fc0,0xe345d,0xe35a5,1),
    'START65H':(0x6a3d0,0xe2925,0xe2a71,2),
}


def compare(name,adapter):
    begin,enter,leave,scale=PATHS[name]
    image=Path(profiles[name]['image']).read_bytes()
    machine=Original(image)
    u=machine.u
    points=0x280000
    output=0x281000
    main=list(decoder.disasm(image[begin:begin+104],begin))
    end=next(op for op in main if op.op_str=='dword ptr [edi], edx')
    center=next(op for op in main if op.op_str.startswith('ecx, dword ptr [0x'))
    center=struct.unpack_from('<I',image,center.address+2)[0]
    cuts=[]
    for start in (enter,leave):
        ops=list(decoder.disasm(image[start:start+160],start))
        stop=[op.address+op.size for op in ops if op.mnemonic=='stosw'][1]
        plane=next(op for op in ops if op.mnemonic=='idiv' and '0x' in op.op_str)
        machine.i(struct.unpack_from('<I',image,plane.address+2)[0],-128)
        cuts.append((start,stop))
    native=(C.c_float*3)()
    rng=random.Random(3011)
    ordinary=clipped=0
    for cy in (130*scale,int((100*scale-2)*.65)):
        machine.i(center,cy)
        for k in range(1024):
            z=(0,1,16,128,255,1580,40000,50000)[k%8] if k<64 else rng.randrange(50000)
            limit=55000 if k%4==0 else 1200
            x=rng.randint(-limit,limit);y=rng.randint(-limit,limit)
            u.mem_write(points,struct.pack('<3i',-x,y,-z))
            u.reg_write(UC_X86_REG_ESI,points);u.reg_write(UC_X86_REG_EDI,output)
            u.reg_write(UC_X86_REG_ESP,machine.STACK)
            u.emu_start(begin,end.address+end.size,count=80)
            py,px=struct.unpack('<2h',u.mem_read(output,4))
            adapter.project(x,y,z,0,scale,cy,int('65' in name),native)
            assert (px,py)==tuple(native[:2]),(name,k,px,py,list(native))
            ordinary+=1
        for k in range(512):
            zi=rng.randrange(1500); zo=-rng.randint(1,1000)
            limit=37000 if k%4==0 else 1200
            a,b=[(rng.randint(-limit,limit),rng.randint(-limit,limit)) for _ in range(2)]
            inner,outer=points,points+32
            u.mem_write(inner,struct.pack('<2i',-a[0],a[1]))
            u.mem_write(outer,struct.pack('<2i',-b[0],b[1]))
            machine.i(machine.STACK,zi-zo)
            x=adapter.near(a[0],b[0],zi,zo);y=adapter.near(a[1],b[1],zi,zo)
            adapter.project(x,y,0,1,scale,cy,int('65' in name),native)
            for (pc,stop),bp,bx in zip(cuts,(outer,inner),(inner,outer)):
                for reg,value in ((UC_X86_REG_EBP,bp//2),(UC_X86_REG_EBX,bx//2),
                                  (UC_X86_REG_ECX,zi),(UC_X86_REG_EDI,output),(UC_X86_REG_ESP,machine.STACK)):
                    u.reg_write(reg,value)
                u.emu_start(pc,stop,count=75)
                assert u.reg_read(UC_X86_REG_EIP)==stop
                py,px=struct.unpack('<2h',u.mem_read(output,4))
                assert (px,py)==tuple(native[:2]),(name,hex(pc),px,py,list(native))
                clipped+=1
    return dict(ordinary_vertices=ordinary,clipped_edges=clipped,entry=hex(begin),viewports=2)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output',type=Path,required=True)
    opt=p.parse_args()
    with tempfile.TemporaryDirectory() as t:
        root=Path(t);src=root/'project.c';lib=root/'project.dylib'
        src.write_text('#include "screamerrally/sr_draw_projection.h"\n'
            'void project(float x,float y,float z,int k,int s,int c,int hi,float *out){rally_project_software(x,y,z,k,s,c,hi,out);}\n'
            'int near(float a,float b,int zi,int zo){return (int)rally_near_coordinate(a,b,zi,zo);}\n')
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',src,'-o',lib],check=True)
        adapter=C.CDLL(str(lib))
        adapter.project.argtypes=[C.c_float]*3+[C.c_int]*4+[C.POINTER(C.c_float)]
        adapter.near.argtypes=[C.c_float,C.c_float,C.c_int,C.c_int]
        result={n:compare(n,adapter) for n in PATHS}
    opt.output.parent.mkdir(exist_ok=True,parents=True)
    opt.output.write_text(json.dumps(result,indent=2)+'\n')
    print(result)
