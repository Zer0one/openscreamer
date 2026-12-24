"""Compare solid and cut-out texture polygons to the unmodified DOS column writers."""
import argparse
import ctypes as C
import json
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from rally_menu_fixups import profiles
from verify_rally_car import Original
from verify_rally_reflection_columns import Vertex
from unicorn.x86_const import UC_X86_REG_EFLAGS

# Slots 0 of material types 16 and 64 in each edition's writer table.
WRITERS = {'rally': (0xbb570, 0xccbb0), 'STARTH': (0xbaa10, 0xcc0e0),
           'START65L': (0xd8b50, 0xe4660), 'START65H': (0xd7f60, 0xe3b50)}


def adapter(root):
    source = root/'columns.c'
    source.write_text('''
#include "screamerrally/sr_draw_column.h"
void columns(rally_column_vertex *v,int count,int lo,int hi,int pitch,int tail,int cut,
             const unsigned char *page,unsigned short *image){
    for(int x=lo;x<=hi;x++){
        rally_column_span s;
        if(!rally_reflection_column(v,count,x,hi,RALLY_COLUMN_TEXTURE,&s))continue;
        for(int y=s.top;y<s.bottom+tail;y++){
            int k=(y<s.bottom?y:s.bottom-1)-s.top;
            unsigned index=page[rally_column_texel(&s,k,RALLY_COLUMN_TEXTURE)];
            if(!cut || index)image[y*pitch+x]=index;
        }
    }
}
int tail(int type,int highcolour,int high){return rally_column_tail(type,highcolour,high);}
''')
    lib = root/'columns.dylib'
    subprocess.run(['cc', '-O2', '-dynamiclib', '-Iport/src', source, '-o', lib], check=True)
    lib = C.CDLL(str(lib))
    lib.columns.argtypes = [C.POINTER(Vertex)]+[C.c_int]*6+[C.c_char_p, C.POINTER(C.c_ushort)]
    return lib


def verify(name, native, kind):
    data = Path(profiles[name]['image']).read_bytes()
    word = lambda a: struct.unpack_from('<I', data, a)[0]
    entry = WRITERS[name][kind == 64]
    limit = entry+0x1200
    find = lambda pattern, start=entry: data.index(bytes.fromhex(pattern), start, limit)
    assert data[entry:entry+3] == bytes.fromhex('8bf00f') and data[entry+6:entry+8] == b'\x03\x05'
    indexed = name in ('rally', 'STARTH')
    wide = name in ('START65H', 'STARTH')
    stride, bpp = 640 if wide else 320, 1 if indexed else 2
    machine = Original(data)
    cpu = machine.u
    surface, material, palette, texels = 0x200000, 0x295000, 0x2a8000, 0x284000
    machine.i(word(entry+8), material)
    machine.i(word(find('8b15')+2), texels)
    screen = word(find('8b83')+2)
    depth = word(find('8b045d')+3)
    recip = word(find('0faf04ad', find('0faf04ad')-1)+4)
    for h in range(1, 400):
        machine.i(recip+4*h, 32767//h)
    phase = word(find('8b1081e100000600')-4)
    machine.i(phase, 0)
    row_table = word(find('8b3cbd', find('0faf04ad')-0x30)+3)
    for y in range(400):
        machine.i(row_table+4*y, y*stride*bpp)
    for k, v in ((4, 256), (8, 256), (12, 256), (16, palette), (256, 1), (264, 4096)):
        machine.i(material+k, v)
    cpu.mem_write(palette, struct.pack('<256H', *range(256)))
    # Surface base: the first ADD ESI,[slot] after the edge loops.
    site = find('0335')
    machine.i(word(site+2), surface)
    # Distance fog off; a 256-colour high/low switch stays at its low bit clear.
    fog = find('f705', site)
    while data[fog+6:fog+10] != b'\xff'*4:
        fog = find('f705', fog+1)
    machine.i(word(fog+2), 0)
    if indexed:
        machine.i(word(find('0fba25')+3), 0)
    rng = random.Random(241226)
    tail = native.tail(kind, int(not indexed), int(wide))
    cases = pixels = 0
    yy, xx = 100, 100
    for case in range(60):
        corners = 3+case % 2
        while True:
            points = [(rng.randrange(2, 97), rng.randrange(2, 90)) for _ in range(corners)]
            turn = [(b[0]-a[0])*(c[1]-b[1])-(b[1]-a[1])*(c[0]-b[0])
                    for a, b, c in ((points[i], points[(i+1) % corners], points[(i+2) % corners]) for i in range(corners))]
            if all(t > 40 for t in turn):
                break
        uv = [(rng.randrange(0, 255), rng.randrange(0, 255)) for _ in points]
        page = bytes(rng.randrange(1, 256) if kind == 16 or rng.random() < .7 else 0 for _ in range(65536))
        out = (C.c_ushort*(xx*yy))()
        vertices = (Vertex*corners)(*(Vertex(x, y, 8*u, 8*v, 1.) for (x, y), (u, v) in zip(points, uv)))
        native.columns(vertices, corners, min(p[0] for p in points), max(p[0] for p in points),
                       xx, tail, int(kind == 64), page, out)
        cpu.mem_write(machine.CAR, struct.pack('<Ihh', 0, 0, corners)+struct.pack('<%dH' % corners, *range(0, 12*corners, 12)))
        for k, ((x, y), (u, v)) in enumerate(zip(points, uv)):
            cpu.mem_write(screen+12*k, struct.pack('<hh', y, x))
            machine.i(depth+24*k, -300)
            cpu.mem_write(texels+12*k, struct.pack('<hh', u, v))
        cpu.mem_write(material+4096, page)
        cpu.mem_write(surface, bytes(yy*stride*bpp))
        cpu.reg_write(UC_X86_REG_EFLAGS, 2)
        machine.run(entry, max_instructions=900000)
        original = struct.unpack('<%d%s' % (yy*stride, 'B' if indexed else 'H'), cpu.mem_read(surface, yy*stride*bpp))
        wrong = [(x, y, out[y*xx+x], original[y*stride+x]) for y in range(yy) for x in range(xx)
                 if out[y*xx+x] != original[y*stride+x]]
        assert not wrong, (name, kind, points, uv, len(wrong), wrong[:8])
        cases += 1
        pixels += sum(bool(p) for p in out)
    return dict(polygons=cases, covered_pixels=pixels, tail=tail, entry=hex(entry))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        native = adapter(Path(tmp))
        result = {n: {k: verify(n, native, k) for k in (16, 64)} for n in WRITERS}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2)+'\n')
    print(result)
