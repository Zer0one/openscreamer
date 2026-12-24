"""Check the original sixteen-direction mesh selector and the authored Rally car rows."""
from collections import Counter
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,
                              UC_X86_REG_EIP, UC_X86_REG_ESI, UC_X86_REG_ESP)
from rally_f0_page_routes import directory, profiles, read, stack
from rally_f0_replays import Original, STOP, u32
from verify_rally_menu_banks import member


def direction(x, y, z):
    if x >= 0:
        sector = int(z <= x) if z >= 0 else 2 + int(-z > x)
    else:
        sector = 4 + int(-z <= -x) if z < 0 else 6 + int(z > -x)
    return sector + 8 * int(y < 0)


def selector(image, start, native=None):
    machine = Original.from_image(image,{}).machine
    block = stack + 0x1000
    machine.mem_write(struct.unpack_from('<I',image,start+2)[0],u32(block))
    machine.mem_write(block+40,struct.pack('<16I',*(0x100+2*i for i in range(16))))
    counts = Counter()
    for x in (-4096,-9,-1,0,1,9,4096):
        for z in (-4096,-9,-1,0,1,9,4096):
            for y in (-1,0,1):
                sp = stack + 0x8000
                machine.mem_write(sp,u32(STOP))
                for reg,value in ((UC_X86_REG_ESP,sp),(UC_X86_REG_EAX,x),
                                  (UC_X86_REG_EBX,y),(UC_X86_REG_ECX,z)):
                    machine.reg_write(reg,value)
                machine.emu_start(start,STOP,count=40)
                assert machine.reg_read(UC_X86_REG_EIP)==STOP
                wanted = direction(x,y,z)
                if native:
                    assert native.view(x,y,z)==wanted
                assert machine.reg_read(UC_X86_REG_EAX)==wanted
                assert machine.reg_read(UC_X86_REG_ESI)==block+0x100+2*wanted
                counts[wanted] += 1
    assert len(counts)==16
    return dict(entry=hex(start),cases=sum(counts.values()),per_sector=counts)


def inspect(data,native=None):
    blocks = {}
    count = struct.unpack_from('<I',data,20)[0]
    assert 0 < count <= 13
    for bank in range(3):
        for i, block in enumerate(struct.unpack_from(f'<{count}I',data,24+bank*52)):
            if not block:
                continue
            vertices, faces = struct.unpack_from('<2I',data,block+16)
            if not faces:
                continue
            rows = []
            for offset in struct.unpack_from('<16I',data,block+40):
                assert offset and block+offset+2 <= len(data)
                pos = block+offset
                row = []
                while True:
                    face, = struct.unpack_from('<h',data,pos)
                    pos += 2
                    if face <= 0:
                        assert face == -1
                        break
                    assert face+36 <= len(data)-block and len(row)<faces
                    row.append(face)
                assert len(set(row))==len(row)
                rows.append(tuple(row))
            upper, lower = (set().union(*rr) for rr in (rows[:8],rows[8:]))
            if native is not None:
                faces_by_index = sorted(upper|lower)
                for sector, row in enumerate(rows):
                    assert native.size(bank,i,sector)==len(row)
                    assert tuple(faces_by_index[native.face(bank,i,sector,f)] for f in range(len(row)))==row
            blocks[f'{bank}/{i}'] = dict(vertices=vertices,declared=faces,
                unique=len(upper|lower),additional_lower=len(lower-upper),
                distinct_orders=len(set(rows)),distinct_sets=len({frozenset(r) for r in rows}),
                changes_across_height=sum(rows[n]!=rows[n+8] for n in range(8)))
    return blocks


def audit(native, tmp):
    first = Path(profiles['rally']['image']).read_bytes()
    signature = first[0x766b2:0x766fc]
    cases = {}
    for name, profile in profiles.items():
        image = Path(profile['image']).read_bytes()
        assert hashlib.sha256(image).hexdigest()==profile['image_sha256']
        assert image.count(signature)==1
        cases[name]=selector(image,image.index(signature)-6,native)
    index = read('asset-index')['archives']
    models = {}
    for path,archive in index.items():
        if not path.startswith('GFX/CARS'):
            continue
        for e in archive['entries']:
            if e['name'].endswith('.3DX'):
                data=member(path[4:-4],e['name'],index)
                car=tmp/'car.3dx'
                car.write_bytes(data)
                assert native.load(str(car).encode())==0
                models[path+'/'+e['name']] = inspect(data,native)
    blocks=[item for model in models.values() for item in model.values()]
    summary=dict(models=len(models),blocks=len(blocks),changes_across_height=sum(b['changes_across_height']>0 for b in blocks),
                 additional_lower_faces=sum(b['additional_lower'] for b in blocks),
                 different_membership=sum(b['distinct_sets']>1 for b in blocks))
    (directory/'vehicle-face-rows.json').write_text(json.dumps(dict(selectors=cases,models=models,summary=summary),indent=2)+'\n')
    print(summary, {n:r['cases'] for n,r in cases.items()})


def main():
    with tempfile.TemporaryDirectory() as d:
        tmp=Path(d)
        wrapper=tmp/'view.c'
        wrapper.write_text('''#include "common/mesh.h"
static mesh vehicle;
static mesh *lod(int b) { return b ? vehicle.detail+b-1 : &vehicle; }
int load(const char *path) { return mesh_load_rally_vehicle(&vehicle,path); }
int view(int x,int y,int z) { return mesh_rally_body_view(x,y,z); }
int size(int b,int i,int s) { mesh *m=lod(b); unsigned *rows=m->face_rows[i].start; return rows[s+1]-rows[s]; }
int face(int b,int i,int s,int f) { mesh *m=lod(b); return m->ordered_faces[m->face_rows[i].start[s]+f]-m->block[i].fbase; }
''')
        sdl=subprocess.check_output(['pkg-config','--cflags','sdl2'],text=True).split()
        lib=tmp/'views.dylib'
        subprocess.run(['cc','-shared','-fPIC','-DOS_PORT_IMPL','-Iport/src',*sdl,
                        'port/src/common/mesh.c',wrapper,'-o',lib],check=True)
        audit(ctypes.CDLL(str(lib)),tmp)


if __name__=='__main__':
    main()
