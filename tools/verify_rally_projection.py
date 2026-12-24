#!/usr/bin/env python3
"""Compare Rally race projection and both near-edge walks with the original x86."""
import argparse
import ctypes as C
import hashlib
import json
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from unicorn.x86_const import (UC_X86_REG_EBP, UC_X86_REG_EBX, UC_X86_REG_ECX,
                               UC_X86_REG_EDI, UC_X86_REG_ESI, UC_X86_REG_ESP)
from verify_rally_car import Original

IMAGE_SHA256 = 'a1a839720b3e73381655e7c0db6b3b227935ce4a154e6f2457217645e8597154'
WRAPPER = """
#include "screamerrally/sr_draw_projection.h"
static int mirror;
void rear(int selected){mirror=selected;}
void project(float x, float y, float z, float *screen) {
    rally_glide_project_logical(x,y,z,0,mirror,mirror?45:260,screen);
    rally_glide_viewport(screen,mirror,640,480);
}
void cross_edge(const float *a, const float *b, float *screen) {
    int64_t za = llrintf(a[2]), zb = llrintf(b[2]);
    float x = (float)rally_near_coordinate(a[0], b[0], za, zb);
    float y = (float)rally_near_coordinate(a[1], b[1], za, zb);
    rally_glide_project_logical(x,y,0,1,mirror,mirror?45:260,screen);
    rally_glide_viewport(screen,mirror,640,480);
}
"""


def verify(image, lib, mirror=False):
    lib.rear(int(mirror))
    sign=1 if mirror else -1
    original = Original(image)
    u = original.u
    original.i(0x81e3c, 45 if mirror else 260)
    original.i(0x79ecc, -128)
    original.i(0xaa5b0, int(mirror))
    a, b, output = 0x280000, 0x281000, 0x282000
    screen = (C.c_float * 3)()
    point = C.c_float * 3
    lib.project.argtypes = [C.c_float, C.c_float, C.c_float, C.POINTER(C.c_float)]
    lib.cross_edge.argtypes = [C.POINTER(C.c_float)] * 3
    lib.project.restype = lib.cross_edge.restype = None
    rng = random.Random(790)
    def check(depth):
        y, x = struct.unpack('<2h', u.mem_read(output, 4))
        if mirror:
            assert screen[0]==((x+322)>>1)-161
            assert screen[1]==C.c_float(C.c_float((y+28)*1.2).value-34).value,(screen[1],y)
        else:
            assert screen[0]==x and screen[1]==C.c_float(y*C.c_float(1.2).value).value
        assert screen[2] == C.c_float(1 / (depth + 128)).value
    for i in range(4096):
        z = [0, 1, 24, 127, 128, 129, 8000, 49999][i % 8] if i < 64 else rng.randrange(50000)
        x, y = rng.randrange(-1800,1800), rng.randrange(-1800,1800)
        if i>=2048:
            z=i%64
            x,y=rng.randint(-65536,65536),rng.randint(-65536,65536)
        u.mem_write(a, struct.pack('<3i', sign*x, y, -z))
        u.reg_write(UC_X86_REG_ESI, a)
        u.reg_write(UC_X86_REG_EDI, output)
        u.reg_write(UC_X86_REG_ESP, original.STACK)
        u.emu_start(0x7abe6 if mirror else 0x7aae0, 0x7ac2f if mirror else 0x7ab2b,count=90)
        lib.project(x, y, z, screen)
        check(z)
    for i in range(1024):
        za, zb = rng.randrange(0, 1500), -rng.randrange(1, 1200)
        inside = (rng.randrange(-1500,1500), rng.randrange(-1500,1500), za)
        outside = (rng.randrange(-1500,1500), rng.randrange(-1500,1500), zb)
        u.mem_write(a, struct.pack('<2i', sign*inside[0], inside[1]))
        u.mem_write(b, struct.pack('<2i', sign*outside[0], outside[1]))
        original.i(original.STACK, za - zb)
        lib.cross_edge(point(*inside), point(*outside), screen)
        for start, end, ebp, ebx in [(0xcfbc2, 0xcfc17, b, a), (0xcfc4c, 0xcfca2, a, b)]:
            for reg, value in [(UC_X86_REG_EBP, ebp), (UC_X86_REG_EBX, ebx),
                               (UC_X86_REG_ECX, za), (UC_X86_REG_EDI, output),
                               (UC_X86_REG_ESP, original.STACK)]:
                u.reg_write(reg, value)
            u.emu_start(start, end, count=90)
            check(0)
    return dict(ordinary_vertices=4096, clipped_edges=2048, directions=2)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', type=Path, required=True)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    image = args.image.read_bytes()
    if hashlib.sha256(image).hexdigest() != IMAGE_SHA256:
        parser.error('requires the pinned relocated Rally STRT3FX image')
    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp)
        source = folder / 'projection.c'
        library = folder / 'projection.dylib'
        source.write_text(WRAPPER)
        include = Path(__file__).resolve().parents[1] / 'port/src'
        subprocess.run(['cc', '-shared', '-fPIC', '-O2', '-I', str(include), source, '-o', library], check=True)
        lib=C.CDLL(str(library))
        result=verify(image,lib)
        result["mirror"]=verify(image,lib,True)
    print(json.dumps(result))
    if args.output:
        args.output.write_text(json.dumps(result, indent=2) + '\n')


if __name__ == '__main__':
    main()
