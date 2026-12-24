"""Compare all three near-plane polygon walkers with the five original executables."""
import argparse
import ctypes
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import (UC_X86_REG_EBP, UC_X86_REG_EDI, UC_X86_REG_EIP, UC_X86_REG_ESP, UC_X86_REG_FS,
                               UC_X86_REG_GDTR, UC_X86_REG_GS, UC_X86_REG_SS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_CS)
from rally_menu_fixups import profiles, decoder
from verify_rally_car import Original
from verify_rally_visibility import descriptor


def vertex_segments(machine):
    u = machine.u
    gdt, depths, coords = 0x210000, 0x220000, 0x230000
    descriptors = struct.pack('<5Q',0,0xcf9b000000ffff,descriptor(0),descriptor(depths),descriptor(coords))
    u.mem_write(gdt, descriptors)
    u.reg_write(UC_X86_REG_GDTR,(0,gdt,len(descriptors)-1,0))
    u.reg_write(UC_X86_REG_CS,8)
    for reg in (UC_X86_REG_DS,UC_X86_REG_ES,UC_X86_REG_SS): u.reg_write(reg,16)
    u.reg_write(UC_X86_REG_FS,24)
    u.reg_write(UC_X86_REG_GS,32)
    return u, depths, coords


def verify(name, dispatch, draw, material):
    image = Path(profiles[name]['image']).read_bytes()
    entry = int(dispatch[str(material)][2],16)
    assert all(v[2]==dispatch['64'][2] for k,v in dispatch.items() if k not in ('128','160'))
    decoder.detail = True
    ops = list(decoder.disasm(image[entry:entry+1400],entry))
    def memory_operand(prefix):
        return next(i.operands[-1].mem.disp for i in ops if i.op_str.startswith(prefix))
    surface = memory_operand('edi, dword ptr [0x')
    plane = next(i.operands[0].mem.disp for i in ops if i.mnemonic=='idiv' and '0x' in i.op_str)
    mode = next(i.operands[0].mem.disp for i in ops if i.mnemonic=='test' and i.op_str.endswith('], 1'))
    first_div = next(j for j,i in enumerate(ops) if i.mnemonic=='idiv')
    centre = next(i.operands[1].mem.disp for i in ops[first_div:] if i.mnemonic=='add'
                  and i.op_str.startswith(('ax, word ptr [0x','eax, dword ptr [0x')))
    machine = Original(image)
    u, depths, coords = vertex_segments(machine)
    face, target, scratch = 0x240000, 0x250000, 0x260000
    u.mem_write(face+4,struct.pack('<7H',0,4,0,4,8,12,0))
    if material!=128:
        materials=next(i.operands[1].mem.disp for i in ops if i.mnemonic=='add'
                       and i.op_str.startswith('eax, dword ptr [0x'))
        machine.i(materials,0x280000)
    if material==64:
        machine.i(memory_operand('esi, dword ptr [0x'),0x270000)
    machine.i(plane,-128)
    scale = 1 if name in ('rally','START65L') else 2
    tests = accepted = 0
    extremes = (-32768,-20000,-16500,-16384,-16000,-160,-1,0,1,160,16000,16383,16384,20000,32767)
    for mirror in (False,True):
        cy = int(35*scale*.65) if mirror else 130*scale
        machine.i(mode,int(mirror))
        machine.i(centre,cy)
        for x,y in [(a,b) for a in extremes for b in extremes]:
            # One edge on each side of the near plane. Keep X/Y constant
            # across each crossing so the tested value is exact.
            corners = [(x,y,-100),(x,y,100),(0,0,100),(0,0,-100)]
            for i,(px,py,pz) in enumerate(corners):
                machine.i(depths+8*i,-pz)
                u.mem_write(coords+8*i,struct.pack('<2i',-px,py))
            machine.i(surface,scratch)
            u.reg_write(UC_X86_REG_EBP,face)
            u.reg_write(UC_X86_REG_EDI,target+8)
            try: machine.run(entry)
            except Exception as exc: raise RuntimeError((name,hex(u.reg_read(UC_X86_REG_EIP)),hex(u.reg_read(UC_X86_REG_ESP)),hex(plane))) from exc
            keep = u.reg_read(UC_X86_REG_EDI)==target+8
            result = (ctypes.c_float*3)()
            expected = bool(draw(material,name not in ('rally','STARTH'),x,y,scale,mirror,cy,result))
            assert keep==expected,(name,mirror,x,y,keep,expected)
            if keep:
                # The first edge crosses from outside into the view.
                py,px = struct.unpack('<2h',u.mem_read(scratch+(12 if material==128 else 16),4))
                assert (px,py)==tuple(result[:2]),(name,mirror,x,y,(px,py),list(result))
            tests+=1
            accepted+=keep
    return dict(entry=hex(entry),cases=tests,accepted=accepted,rejected=tests-accepted)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output',type=Path,required=True)
    opt=p.parse_args()
    dispatch=json.loads(Path('build/verification/rally-f0/material-selectors.json').read_text())['profiles']
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)
        source=path/'test.c'
        source.write_text('#include "screamerrally/sr_draw_projection.h"\nint edge(int t,int h,int x,int y,int s,int m,int c,float *p){return rally_material_near(t,h,x,y,s,m,c,p);}\n')
        lib=path/'test.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',source,'-o',lib],check=True)
        draw=ctypes.CDLL(str(lib)).edge
        draw.argtypes=[ctypes.c_int]*7+[ctypes.POINTER(ctypes.c_float)]
        report={name:{t:verify(name,p['initial_dispatch'],draw,t) for t in (64,128,160)}
                for name,p in dispatch.items()}
    opt.output.parent.mkdir(exist_ok=True,parents=True)
    opt.output.write_text(json.dumps(report,indent=2)+'\n')
    print(report)
