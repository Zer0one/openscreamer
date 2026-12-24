#!/usr/bin/env python3
"""Compare reflection UV scale with Rally's original Glide vertex submission.

Runs private original x86 instructions in Unicorn. No original data is copied
into source or the app. This covers coordinate units, not full-frame fidelity.
"""
import argparse
import ctypes as C
import hashlib
import json
import math
import random
from pathlib import Path
import struct
import subprocess
from unicorn.x86_const import UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBX, UC_X86_REG_EBP
from rally_glide_oracle import GlideImage


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--image',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    args=p.parse_args();out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
    image=args.image.read_bytes();digest=hashlib.sha256(image).hexdigest()
    if digest!='a1a839720b3e73381655e7c0db6b3b227935ce4a154e6f2457217645e8597154':
        p.error('requires the pinned Italian Rally STRT3FX relocated image')
    wrapper=out/'uv.c'
    wrapper.write_text('#include "common/reflection_uv.h"\n'
        'float native_uv(float d,float s,unsigned n,int legacy){return os_reflection_texel(d,s,n,legacy)/(float)n;}\n'
        'void native_vector(float x,float y,float z,float nx,float ny,float nz,float *uv) {'
        'float d[2];os_reflection_direction(x,y,z,nx,ny,nz,1,0,OS_REFLECTION_RALLY,d);'
        'uv[0]=os_reflection_texel(d[0],0,128,OS_REFLECTION_RALLY)/128;'
        'uv[1]=os_reflection_texel(d[1],0,128,OS_REFLECTION_RALLY)/128;}\n')
    library=out/'uv.dylib'
    subprocess.run(['clang','-dynamiclib','-O2','-Iport/src',wrapper,'-o',library],check=True)
    native=C.CDLL(str(library));native.native_uv.argtypes=[C.c_float,C.c_float,C.c_uint,C.c_int]
    native.native_uv.restype=C.c_float
    native.native_vector.argtypes=[C.c_float]*6+[C.POINTER(C.c_float)]
    native.native_vector.restype=None
    original=GlideImage(image);u=original.u
    source,table,palette=0x260000,0x2a0000,0x290000
    # The actual Rally face material and environment map both have extent 128.
    payload=bytearray(96+65536)
    struct.pack_into('<8i',payload,0,160,64,128,128,0,0,0,0)
    struct.pack_into('<4i',payload,64,1,0,96,0)
    u.mem_write(source,bytes(payload));u.mem_write(palette,bytes(512))
    u.mem_write(0x1479d4,bytes(56*3064))
    for address,value in [(0x14739c,source),(0x1479cc,table),(0x147348,palette)]:
        original.i(address,value)
    original.f(0x12374c,1)
    original.execute(0xccae2,eax=0x40000,edx=7)
    # Use the real converter's coordinate multipliers, not a prescribed copy.
    assert original.getf(0x147a00)==original.getf(0x147a04)==1
    uv,depths,xs=0x280000,0x281000,0x282000
    for address,value in [(0xaa5dc,depths),(0xaa6c4,xs),(0xaa6bc,0),(0xaa6b8,0)]:
        original.i(address,value)
    original.f(xs,0);original.f(0xac6cc,0)
    errors=[];old_differences=0
    for depth in [-256,-1024,-10000]:
        for value in [0,32,64,96,127,128,192,254]:
            for scroll in [0,17,127,255]:
                for corner in range(3):
                    original.i(depths+4*corner,depth)
                    u.mem_write(uv+8*corner,struct.pack('<Ihh',0,value-scroll,254-value-scroll))
                original.i(original.STACK+0xc,uv);original.i(original.STACK+0x44,3)
                u.reg_write(UC_X86_REG_ESI,0x1479d4)
                # Original vertex loop writes sow/tow and reciprocal depth.
                original.execute(0xcc5e8,0xcc6bf)
                for corner in range(3):
                    vertex=0x1738a8+corner*60;q=original.getf(vertex+0x20)
                    for component,canonical in [(0,value),(1,254-value)]:
                        expected=original.getf(vertex+0x24+4*component)/q/256
                        actual=native.native_uv((canonical-127)/127,scroll,128,2)
                        old=native.native_uv((canonical-127)/127,scroll,128,1)
                        error=abs(expected-actual)
                        assert error<2e-6,(depth,canonical,scroll,expected,actual)
                        errors.append(error);old_differences+=abs(expected-old)>2e-6
    # Original FISTP stage: fractional reflected components are rounded
    # before the integer origin and slide are applied (0xbb65c..0xbb68a).
    fractional_cases=0
    rng=random.Random(171126)
    config=0xbb6a0;destination=0x283000
    directions=[rng.uniform(-1,1) for _ in range(1000)]
    directions += [(n+.5)/127 for n in range(-127,127)]
    for direction in directions:
        slide=rng.randrange(256)
        direction=C.c_float(direction).value
        # The private stub loads x87 input before the owning original multiply.
        original.f(0x284000,direction)
        original.i(config+0xc,slide);original.i(config+0x14,slide)
        # Two components are expected on the x87 stack; use two FLD instructions
        # in the private stub rather than synthesizing x87 register bits.
        u.mem_write(0x285000,b'\xd9\x05'+struct.pack('<I',0x284000)+b'\xd9\x05'+struct.pack('<I',0x284000)+b'\xe9'+struct.pack('<i',0xbb65c-(0x28500c+5)))
        original.f(config+0x34,127)
        original.i(original.STACK,1)
        u.reg_write(UC_X86_REG_ESI,config)
        u.reg_write(UC_X86_REG_EDI,destination)
        original.execute(0x285000,0xbb68a)
        expected=struct.unpack('<h',u.mem_read(destination,2))[0]/256
        actual=native.native_uv(direction,slide,128,2)
        assert abs(expected-actual)<2e-6,(direction,slide,expected,actual)
        fractional_cases+=1

    # The file's initial rate is .008, but gameplay overwrites it. Check the
    # original selector, including its player-only ownership, before inferring
    # a renderer discrepancy from that initial constant.
    rate_cases=0
    actor=0x286000
    for player in (False,True):
        for kind in (0,1,10,11,12,255):
            u.mem_write(actor,bytes(0xcc8))
            original.i(actor,7)
            original.i(actor+0x6b0,kind)
            original.i(0x13148c,7 if player else 8)
            original.f(0xbb7e8,.008)
            original.execute(0x2cfb4,eax=actor)
            expected=.03 if kind==11 else .002
            if not player:expected=.008
            assert original.getf(0xbb7e8)==C.c_float(expected).value
            assert original.geti(actor+0xc84)==(0x8000 if kind==11 else 0)
            rate_cases+=1

    vector_cases=2000;vector_differences=0;vector_max_error=0
    rng=random.Random(171117)
    positions,normals,destination=0x286000,0x287000,0x288000
    for _ in range(vector_cases):
        xyz=[rng.randrange(-10000,10001),rng.randrange(-10000,10001),rng.randrange(100,10001)]
        n=[rng.uniform(-1,1) for _ in range(3)]
        length=math.sqrt(sum(x*x for x in n));n=[C.c_float(x/length).value for x in n]
        # Original view is left/up/backward; native view is right/up/forward. Object/normal/camera transforms are outside this test.
        u.mem_write(positions,struct.pack('<3i',-xyz[0],xyz[1],-xyz[2]))
        u.mem_write(normals,struct.pack('<3f',-n[0],n[1],-n[2]))
        original.i(config+0xc,0);original.i(config+0x14,0)
        original.f(config+0x34,127)
        for reg,value in [(UC_X86_REG_ESI,config),(UC_X86_REG_EBX,positions),
                          (UC_X86_REG_EBP,normals),(UC_X86_REG_EDI,destination)]:
            u.reg_write(reg,value)
        original.execute(0xbb5f0,0xbb68a)
        expected=struct.unpack('<hh',u.mem_read(destination,4))
        actual=(C.c_float*2)();native.native_vector(*xyz,*n,actual)
        error=max(abs(actual[k]-expected[k]/256) for k in range(2))
        vector_max_error=max(vector_max_error,error);vector_differences+=error!=0
        assert error<=1/256,(xyz,n,expected,list(actual))

    # Retain S2's 8-texel face -> 128-texel shared-map convention.
    for value in [-1.,0.,1.]:
        old_s2=(127+127*value)*8/256*16/128
        assert abs(native.native_uv(value,0,8,1)/16-old_s2)<2e-6
    report=dict(passed=True,original_sha256=digest,
                reference='Original texture setup 0xccae2 and vertex loop 0xcc5e8..0xcc6bf',
                cases=len(errors),fractional_cases=fractional_cases,rate_cases=rate_cases,
                vector_cases=vector_cases,vector_exact_cases=vector_cases-vector_differences,
                vector_maximum_uv_error=vector_max_error,
                maximum_normalized_error=max(errors),
                old_mapping_differences=old_differences,
                scope='UV scale, component quantization, view-space reflection equation and rate selection; object/normal/camera transforms and whole-frame parity remain separate')
    (out/'results.json').write_text(json.dumps(report,indent=2)+'\n');print(report)


if __name__=='__main__':main()
