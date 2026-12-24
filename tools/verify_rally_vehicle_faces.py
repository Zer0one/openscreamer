"""Compare complete ordered face packets from original car rows and the loaded native mesh."""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDI, UC_X86_REG_EIP, UC_X86_REG_ESI, UC_X86_REG_ESP
from rally_f0_replays import Original, STOP, u32
from rally_f0_page_routes import directory, profiles, read, stack

WRAPPER = """
#include "common/mesh.h"
#include "screamerrally/sr_draw_visibility.h"
static mesh model;
int load(const char *file){mesh_drop(&model);return mesh_load_rally_vehicle(&model,file);}
int packet(int bank,int index,const int eye[3],int output[],int capacity)
{
    mesh *m=bank?model.detail+bank-1:&model;
    const struct mesh_block *b=&m->block[index];
    unsigned sector=mesh_rally_body_view(eye[0],eye[1],eye[2]);
    unsigned *row=m->face_rows[index].start;
    int count=0;
    for(unsigned at=row[sector];at<row[sector+1];at++) {
        int f=m->ordered_faces[at];
        const vec3 *p=&m->vert[m->idx[f][0]], *n=&m->normal[f];
        int vertex[3]={(int)(p->x-b->ox),(int)(p->y-b->oy),(int)(p->z-b->oz)};
        int normal[3]={(int)(n->x*16384),(int)(n->y*16384),(int)(n->z*16384)};
        if(rally_face_front(vertex,eye,normal)) {
            if(count>=capacity)return -1;
            output[count++]=f-b->fbase;
        }
    }
    return count;
}
"""


def face_offsets(data, block, offset):
    cursor=block+offset
    result=[]
    while (face:=struct.unpack_from('<h',data,cursor)[0])>0:
        result.append(face)
        cursor+=2
    assert face==-1
    return result


class FaceWalker:
    def __init__(self, name):
        image=Path(profiles[name]['image']).read_bytes()
        assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
        owner=int(read('visibility-decisions')[name]['owner'],16)
        self.start=owner+0xfc
        assert image[self.start:self.start+3]==bytes.fromhex('8bd0a1')
        self.vertex_slot=struct.unpack_from('<I',image,self.start+3)[0]
        self.uc=Original.from_image(image,{}).machine
        self.model=0x500000
        self.uc.mem_map(self.model,0x100000)

    def packet(self, block, vertices, row, eye, max_count):
        uc=self.uc
        uc.mem_write(self.vertex_slot,u32(self.model+vertices))
        sp=stack+0x8000
        packets=stack+0x1000
        uc.mem_write(sp,struct.pack('<3iI',*eye,STOP))
        for reg, value in ((UC_X86_REG_EAX,self.model+block),(UC_X86_REG_ESI,self.model+block+row),
                           (UC_X86_REG_EDI,packets),(UC_X86_REG_ESP,sp)):
            uc.reg_write(reg,value)
        uc.emu_start(self.start,STOP,count=60*(max_count+1))
        assert uc.reg_read(UC_X86_REG_EIP)==STOP
        size=uc.reg_read(UC_X86_REG_EDI)-packets
        assert 4<=size<=8*max_count+4
        data=uc.mem_read(packets,size)
        assert data[-4:]==b'\xff'*4
        return [v-self.model-block for _,v in struct.iter_unpack('<iI',data[:-4])]


def verify(native, data_dir):
    variants={n:FaceWalker(n) for n in ('rally','STARTH','START65L','START65H','rally-3dfx')}
    eyes=[(x,y,z) for y in (330,-521) for x,z in
          ((2900,4700),(4700,2900),(4700,-2900),(2900,-4700),(-2900,-4700),(-4700,-2900),(-4700,2900),(-2900,4700))]
    live=read('dos-car-submission/face-rows')
    counts={n:[0,0] for n in variants}
    live_rows=0
    for path in sorted(data_dir.glob('CARS*/*.3DX')):
        data=path.read_bytes()
        assert native.load(str(path).encode())==0
        for walk in variants.values():
            assert len(data)<0x100000
            walk.uc.mem_write(walk.model,data)
        for bank in range(3):
            for i in range(struct.unpack_from('<I',data,20)[0]):
                block,=struct.unpack_from('<I',data,24+52*bank+4*i)
                if not block:continue
                _,faces=struct.unpack_from('<2I',data,block+16)
                if not faces:continue
                verts,=struct.unpack_from('<I',data,block+28)
                rows=struct.unpack_from('<16I',data,block+40)
                face_ids=sorted({f for r in rows for f in face_offsets(data,block,r)})
                captures=[r for r in live if [f'GFX/{path.parent.name}.DAT/{path.name}',bank,i] in r['models']]
                for eye,reference in [(v,None) for v in eyes]+[(r['eye'],r) for r in captures]:
                    eye_c=(ctypes.c_int*3)(*eye)
                    out=(ctypes.c_int*faces)()
                    n=native.packet(bank,i,eye_c,out,faces)
                    assert 0<=n<=faces
                    native_faces=[face_ids[f] for f in out[:n]]
                    sector=native.mesh_rally_body_view(*eye)
                    for name,walk in variants.items():
                        expected=walk.packet(block,verts,rows[sector],eye,faces)
                        assert native_faces==expected,(name,path,bank,i,eye,native_faces[:10],expected[:10])
                        counts[name][0]+=1
                        counts[name][1]+=n
                    if reference:
                        assert native_faces==reference['submitted']
                        live_rows+=1
    assert live_rows>=len(live)
    return dict(originals=counts,live_distinct_packets=len(live),live_asset_matches=live_rows)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--data',required=True,type=Path)
    p.add_argument('--output',required=True,type=Path)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        root=Path(folder)
        wrap=root/'rows.c'
        wrap.write_text(WRAPPER)
        lib=root/'rows.dylib'
        flags=subprocess.check_output(['pkg-config','--cflags','sdl2'],text=True).split()
        subprocess.run(['cc','-dynamiclib','-O2','-DOS_PORT_IMPL','-Iport/src',*flags,'port/src/common/mesh.c',wrap,'-o',lib],check=True)
        result=verify(ctypes.CDLL(str(lib)),args.data)
        args.output.write_text(json.dumps(result,indent=2)+'\n')
        print(result)
