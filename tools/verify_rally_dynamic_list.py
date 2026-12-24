"""Compare complete dynamic candidate lists before the projection and sort passes."""
import ctypes as C
import hashlib
import json
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EDI, UC_X86_REG_ESI, UC_X86_REG_EAX
from rally_f0_page_routes import directory, profiles
from verify_rally_car import Original
from verify_rally_textured_clip import vertex_segments

WRAPPER='''
#include "screamerrally/sr_draw_order.h"
int candidate(int x,int y,int z,int *eye,int *bounds,unsigned cutoff,unsigned *result){
    rally_scene_axis xs={.world_low=bounds[0],.world_high=bounds[3]};
    rally_scene_axis zs={.world_low=bounds[2],.world_high=bounds[5]};
    if(!rally_dynamic_in_bounds(x,z,xs,zs))return 0;
    *result=rally_scene_distance(x-eye[0],y-eye[1],z-eye[2]);
    return *result<cutoff;
}
unsigned distance_key(int x,int y,int z){ return rally_scene_distance(x,y,z); }'''


def verify(name,profile,lib):
    image=Path(profile['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profile['image_sha256']
    sig=bytes.fromhex('ada90000004075')
    assert image.count(sig)==1
    loop=image.index(sig)
    pc=loop-(0x82033-0x81fbc)
    def address(site):
        return struct.unpack_from('<I',image,pc+site-0x81fbc)[0]
    table_ptr=address(0x81fbe)
    cam_ptr=address(0x81fca)
    box=address(0x81fdf)
    output_count=address(0x82047)
    cutoff_site=pc+0x82023-0x81fbc
    assert image[cutoff_site-1]==0x3d
    machine=Original(image)
    vertex_segments(machine)
    table,records,out=0x200000,0x220000,0x240000
    put=lambda at,*values: machine.u.mem_write(at,struct.pack('<'+'I'*len(values),*(n&0xffffffff for n in values)))
    machine.i(table_ptr,table)
    machine.i(cam_ptr,machine.CAR)
    rng=random.Random(827)
    count=retained=rect=wrapped=0
    for eye in ((0,0,0),(-32627,550,38400),(1040000,400,-1040000)):
        for distance in (8000,27000,43808):
            cutoff=(distance+8192)**2>>3
            # This operand is patched by the original on track detail changes.
            put(cutoff_site,cutoff)
            machine.u.ctl_remove_cache(pc,loop+28)
            bounds=[max(-1048576,eye[0]-8192),0,max(-1048576,eye[2]-distance),
                    min(1048575,eye[0]+distance),0,min(1048575,eye[2]+8192)]
            put(box,*bounds)
            put(machine.CAR+12,*eye)
            rows=[(eye[0],y,eye[2]) for y in (eye[1],eye[1]+distance+8192,eye[1]+524288)]
            for a in (bounds[0],bounds[3]):
                for b in (bounds[2],bounds[5]):
                    rows.extend((a+d,eye[1],b+e) for d in (-1,0,1) for e in (-1,0,1))
            rows += [tuple(axis+rng.randint(-35000,35000) for axis in eye) for _ in range(160)]
            expected=[]
            for idx,xyz in enumerate(rows):
                record=records+32*idx
                tag=(0xc0000000 if idx%11==8 else 0)
                put(table+idx*4,record^tag)
                put(record+8,*xyz)
                unit=C.c_uint()
                accepted=lib.candidate(*xyz,(C.c_int*3)(*eye),(C.c_int*6)(*bounds),cutoff,C.byref(unit))
                if not tag and accepted:
                    expected.append((unit.value,record|0x40000000))
                full=sum((a-b)**2 for a,b in zip(xyz,eye))>>3
                if not accepted and not tag and full<cutoff:rect+=1
                if accepted and not tag and full>=2**32:wrapped+=1
            put(table+len(rows)*4,0)
            machine.i(output_count,0)
            machine.u.reg_write(UC_X86_REG_EDI,out)
            machine.run(pc)
            n=machine.geti(output_count)
            actual=list(struct.iter_unpack('<II',machine.u.mem_read(out,n*8)))
            assert actual==expected,(name,eye,distance,n,len(expected),actual[:3],expected[:3])
            count+=len(rows)
            retained+=n
    sig=bytes.fromhex('0face9038bc15d5f5a3d')
    layers=[i-54 for i in range(len(image)) if image.startswith(sig,i)]
    assert len(layers)==2
    static_cases=0
    for layer in layers:
        assert image[layer:layer+3]==bytes.fromhex('525755')
        for extent in (16384,524288,1048576):
            for _ in range(120):
                eye=[rng.randint(-extent,extent) for _ in range(3)]
                point=[rng.randint(-extent,extent) for _ in range(3)]
                put(machine.CAR+12,*eye)
                put(records+8,*point)
                machine.u.reg_write(UC_X86_REG_ESI,records)
                machine.run(layer,layer+63,edx=machine.CAR)
                key=machine.u.reg_read(UC_X86_REG_EAX)
                assert key==lib.distance_key(*(a-b for a,b in zip(point,eye)))
                static_cases+=1
    assert rect and wrapped
    return dict(entry=hex(pc),image_sha256=profile['image_sha256'],rows=count,submitted=retained,
                static_layers=list(map(hex,layers)),static_cases=static_cases,inside_range_outside_rectangle=rect,retained_wrapped_distance=wrapped)


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as work:
        path=Path(work)/'dynamic.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',path],input=WRAPPER,text=True,check=True)
        lib=C.CDLL(str(path))
        lib.distance_key.restype=C.c_uint
        result={n:verify(n,p,lib) for n,p in profiles.items()}
    (directory/'dynamic-lists.json').write_text(json.dumps(result,indent=2)+'\n')
    print(result)
