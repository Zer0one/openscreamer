"""Compare mirror vertices and the complete scanline transfer in all four DOS software renderers."""
import ctypes as C
import json
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ESI,UC_X86_REG_EDI,UC_X86_REG_ESP,UC_X86_REG_EIP
from rally_f0_replays import Original,u32,STOP
from rally_f0_page_routes import profiles,decode,stack
from verify_rally_battle_views import entries


def check(name,start,end,scale,bpp,lib):
    exe=Original(name);u=exe.machine
    image=Path(profiles[name]['image']).read_bytes()
    ops=list(decode.disasm(image[start:end],start))
    center=next(i.operands[1].mem.disp for i in ops if i.mnemonic=='add' and i.op_str.startswith('ecx, dword ptr [0x'))
    u.mem_write(center,u32(int(35*scale*.65)))
    point=stack+0x3000;out=stack+0x3100
    u.reg_write(UC_X86_REG_ESI,point);u.reg_write(UC_X86_REG_EDI,out)
    u.reg_write(UC_X86_REG_ESP,stack+0x8000)
    rng=random.Random(411)
    screen=(C.c_float*3)()
    for n in range(4096):
        x,y,z=rng.randrange(-6000,6000),rng.randrange(-5000,5000),rng.randrange(100,50000)
        if n>=2048:
            x,y,z=rng.randint(-65536,65536),rng.randint(-65536,65536),n%64
        u.mem_write(point,struct.pack('<3i',-x,y,-z))
        u.emu_start(start,end,count=90)
        py,px=struct.unpack('<2h',u.mem_read(out,4))
        lib.project(x,y,z,scale,int(bpp==2),screen)
        assert (px,py)==(screen[0],screen[1]),(name,x,y,z,px,py,list(screen))
    scene=int(exe.functions[entries[name]]['calls'][1],16)
    window=int(exe.functions[scene]['calls'][4],16)
    ops=list(decode.disasm(image[window:window+0xc0],window))
    world=next(i.operands[0].imm for i in ops if i.mnemonic=='call')
    u.mem_write(world,b'\xc3')
    screenvar,scratchvar=[i.operands[1].mem.disp for i in ops if i.op_str.startswith('eax, dword ptr [0x')][:2]
    extent=next(i.operands[1].mem.disp for i in ops if i.op_str.startswith('ebx, dword ptr [0x'))
    w,h=320*scale,200*scale
    src,dst=0x500000,0x600000
    for address in (src,dst):u.mem_map(address,0x100000)
    source=rng.randbytes(w*35*scale*bpp)
    expected=bytearray(b'\x99'*(w*h*bpp))
    u.mem_write(dst,bytes(expected));u.mem_write(src,source)
    u.mem_write(screenvar,u32(dst));u.mem_write(scratchvar,u32(src));u.mem_write(extent,u32(35*scale))
    for y in range(35*scale):
        for x in range(w//2):
            a=(y*w+x*2)*bpp;b=((14*scale+y)*w+240*scale-x)*bpp
            expected[b:b+bpp]=source[a:a+bpp]
    u.mem_write(stack+0x8000,u32(STOP))
    for reg,value in [(UC_X86_REG_ESP,stack+0x8000),(UC_X86_REG_EAX,0),(UC_X86_REG_EDX,80*scale),(UC_X86_REG_EBX,14*scale)]:
        u.reg_write(reg,value)
    u.emu_start(window,STOP,count=300000)
    assert u.reg_read(UC_X86_REG_EIP)==STOP
    assert u.mem_read(dst,len(expected))==expected
    return dict(projected_vertices=4096,transferred_pixels=w//2*35*scale,compositor=hex(window),entry=hex(start))


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as t:
        src=Path(t)/'project.c';lib=src.with_suffix('.dylib')
        src.write_text('#include "screamerrally/sr_draw_projection.h"\nvoid project(float x,float y,float z,int s,int h,float *v){rally_project_software_mirror(x,y,z,0,s,h,v);}\n')
        subprocess.run(['cc','-shared','-O2','-Iport/src',src,'-o',lib],check=True)
        shim=C.CDLL(str(lib));shim.project.argtypes=[C.c_float,C.c_float,C.c_float,C.c_int,C.c_int,C.POINTER(C.c_float)]
        rows={n:check(n,a,b,s,p,shim) for n,a,b,s,p in [
            ('rally',0x6f4be,0x6f503,1,1),('STARTH',0x6f8e0,0x6f927,2,1),
            ('START65L',0x6a0c0,0x6a109,1,2),('START65H',0x6a4d4,0x6a51f,2,2)]}
    out=Path('build/verification/rally-f2/mirror');out.mkdir(parents=True,exist_ok=True)
    (out/'software.json').write_text(json.dumps(rows,indent=2)+'\n');print(rows)
