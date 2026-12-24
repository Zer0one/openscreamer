"""Execute the complete reflective-vertex procedure in six private DOS images.

Supply the relocated images in the order shown by --help. Each procedure
transforms normals, accumulates object motion, and emits packed UV pairs.
"""
import argparse
import ctypes as C
import hashlib
import json
import math
import random
import struct
import subprocess
from pathlib import Path

from unicorn.x86_const import UC_X86_REG_ESI
from verify_rally_car import Original
from rally_glide_oracle import GlideImage

PROFILES = [
    ('S2 indexed', 'fa6da6456248466ef558196c409af391f38260bb71e493b2c3d326d28ae868cb', 0xb0480),
    ('S2 65K', '51dd803563fd55f36e93b55efe9704ee6deb5f2059f7f09ffd52893c7151f328', 0xcf080),
    ('S2 3Dfx', '2da7c103cd9d91537f1b23c6fbe14024d71a6084323b41a31217fd5a42f55957', 0xbd180),
    ('SR indexed', '87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67', 0xaa250),
    ('SR 65K', 'bf6d09b13dc16cd2e01154a22df3325d759637f4e84deada3e76301abf987b80', 0xc2e50),
    ('SR 3Dfx', 'a1a839720b3e73381655e7c0db6b3b227935ce4a154e6f2457217645e8597154', 0xbb5f0),
]


def compile_adapter(out):
    source = Path('port/src/main.c').read_text()
    slide = source[source.index('static void car_reflection_slide('):source.index('static void s2_env_slide(const camera *cam)\n{')]
    rally_slide = source[source.index('static void view_direction('):source.index('static void to_view(')]
    (out/'adapter.c').write_text('''
#include "common/reflection_uv.h"
#include "screamerrally/sr_draw_transform.h"
#include <string.h>
typedef struct {int last[3];float sum[2],rate;} rally_reflection_motion;
typedef struct {float x,y,z; rally_reflection_motion *rally_reflection;} scene_object;
typedef struct {float x,y,z,u,v;} vtx;
static rally_reflection_motion rally;
static float g_vs,g_vc,g_vsp,g_vcp,g_vsr,g_vcr;
typedef struct {float yaw,pitch,roll;} camera;
typedef struct {float env_u,env_scroll;} car_pose;
typedef struct { float sum[2],last[3];int have;} reflection_slide;
static reflection_slide slide;
static car_pose pose;
''' + slide + rally_slide + '''
float glide_uv(float direction,int slide,int extent){
    return os_reflection_texel(direction,slide,extent,OS_REFLECTION_S2_GLIDE_MAP)/128;
}
void reset(void){memset(&slide,0,sizeof slide);memset(&rally,0,sizeof rally);}
static rally_rotation camera_axes(float yaw,float pitch,float roll){
    float unit=1024.f/(float)M_PI;
    int angles[3]={(int)lrintf(pitch*unit),(int)lrintf((yaw+(float)M_PI*.5f)*unit),(int)lrintf(-roll*unit)};
    rally_rotation camera=rally_rotation_make(angles);
    return rally_rotation_inverse(&camera);
}
void rally_camera_coefficients(float yaw,float pitch,float roll,float *result){
    rally_rotation view=camera_axes(yaw,pitch,roll);
    for(int i=0;i<3;i++)for(int j=0;j<3;j++)result[3*i+j]=view.axis[i][j]*.000061035f;
}
void advance(float x,float y,float z,float yaw,float pitch,float roll,float rate,int is_rally){
    scene_object position={x,y,z,&rally};camera cam={yaw,pitch,roll};
    if(is_rally){
        rally.rate=rate;
        rally_rotation view=camera_axes(yaw,pitch,roll);
        rally_reflection_slide(&position,&view,&pose.env_u,&pose.env_scroll);
    }else car_reflection_slide(&slide,&position,&pose,&cam,rate);
}
void vertex(float x,float y,float z,float nx,float ny,float nz,int s2,float *out){
    float uv[2];
    os_reflection_direction(x,y,z,nx,ny,nz,1,0,OS_REFLECTION_RALLY,uv);
    const int profile=s2?OS_REFLECTION_S2_MAP:OS_REFLECTION_RALLY;
    out[0]=os_reflection_texel(uv[0],pose.env_u,s2?8:128,profile)*2;
    out[1]=os_reflection_texel(uv[1],pose.env_scroll,s2?8:128,profile)*2;
}
''')
    lib = out/'adapter.dylib'
    subprocess.run(['clang','-O2','-dynamiclib','-Iport/src',out/'adapter.c','-o',lib],check=True)
    adapter=C.CDLL(str(lib))
    adapter.advance.argtypes=[C.c_float]*7+[C.c_int]
    adapter.vertex.argtypes=[C.c_float]*6+[C.c_int,C.POINTER(C.c_float)]
    adapter.glide_uv.argtypes=[C.c_float,C.c_int,C.c_int]
    adapter.glide_uv.restype=C.c_float
    return adapter


def verify(path,profile,native):
    name,digest,loop=profile
    data=path.read_bytes()
    if hashlib.sha256(data).hexdigest()!=digest:
        raise ValueError(f'Unexpected {name} image: {path}')
    o=Original(data)
    def addr(at):
        return struct.unpack_from('<I',data,at)[0]
    entry=loop-0x270
    call=entry+2 if data[entry:entry+2]==bytes.fromhex('dbe3') else entry
    positions=addr(loop-0x1d)
    normal_pointer=addr(call+7)
    actor_pointer=addr(call+0x15)
    camera_matrix=addr(call+0x62)
    transform_pointer=addr(loop+0x113)
    output=addr(loop-0x11)
    actor,transform,normals=0x260000,0x270000,0x280000
    o.i(normal_pointer,normals)
    o.i(transform_pointer,transform)
    count=8
    o.i(normals,count)
    rng=random.Random(171126)
    native.reset()
    world=[0,0,0]
    unequal=0
    worst=0.
    exact_fixed=0
    for frame in range(120):
        yaw,pitch=frame*.031,math.sin(frame*.07)*.4
        cy,sy=math.cos(yaw),math.sin(yaw)
        cp,sp=math.cos(pitch),math.sin(pitch)
        # DOS world is X/height/Z, and view is left/up/backward.
        roll=.2*math.sin(frame*.09)
        cr,sr=math.cos(roll),math.sin(roll)
        matrix=[]
        for right,up,forward in [(sy,-cy*sp,cy*cp),(0,cp,sp),(-cy,-sy*sp,sy*cp)]:
            matrix.extend((-(right*cr+up*sr),up*cr-right*sr,-forward))
        if name.startswith('SR'):
            matrix=(C.c_float*9)()
            native.rally_camera_coefficients(C.c_float(yaw),C.c_float(pitch),C.c_float(roll),matrix)
        o.u.mem_write(camera_matrix,struct.pack('<9f',*matrix))
        rate=.03 if 30<=frame%60<45 else .002
        o.f(loop+0x1f8,rate)
        for i in range(3):world[i]+=rng.randrange(-1200,1201)
        o.u.mem_write(actor+8,struct.pack('<3i',world[0],world[2],world[1]))
        o.i(actor_pointer,actor|(0x40000000 if frame or name.startswith('SR') else 0))
        native.advance(*world,yaw,pitch,roll,rate,name.startswith('SR'))
        # Supply independent rotations for the normal transform in fixed point.
        a,b=frame*.053,frame*.017
        ca,sa,cb,sb=math.cos(a),math.sin(a),math.cos(b),math.sin(b)
        mat=[ca*cb,sa*cb,-sb,-sa,ca,0,ca*sb,sa*sb,cb]
        fixed=[round(v*16384) for v in mat]
        o.u.mem_write(transform+0x118,struct.pack('<9i',*fixed))
        vertices=[]
        for i in range(count):
            pos=[rng.randrange(-12000,12001),rng.randrange(300,9000),rng.randrange(-5000,5001)]
            normal=[rng.uniform(-1,1) for _ in pos]
            length=math.sqrt(sum(t*t for t in normal))
            normal=[C.c_float(v/length).value for v in normal]
            o.u.mem_write(positions+i*12,struct.pack('<3i',*pos))
            o.u.mem_write(normals+4+i*12,struct.pack('<3f',*normal))
            rotated=[sum(normal[k]*mat[k*3+j] for k in range(3)) for j in range(3)]
            decoded=[C.c_float(sum(normal[k]*C.c_float(fixed[k*3+j]*o.getf(loop+0x1f4)).value
                                   for k in range(3))).value for j in range(3)]
            vertices.append((pos,rotated,decoded))
        o.run(entry)
        for i,(pos,n,decoded) in enumerate(vertices):
            expected=struct.unpack('<hh',o.u.mem_read(output+i*6,4))
            uv=(C.c_float*2)()
            native.vertex(-pos[0],pos[1],-pos[2],-n[0],n[1],-n[2],name.startswith('S2'),uv)
            err=max(abs(uv[k]-expected[k]) for k in range(2))
            assert all(value.is_integer() for value in uv), 'fractional coordinate after packing'
            native.vertex(-pos[0],pos[1],-pos[2],-decoded[0],decoded[1],-decoded[2],name.startswith('S2'),uv)
            exact_fixed+=tuple(uv)==expected
            worst=max(worst,err)
            unequal+=int(err!=0)
    return dict(exact_with_original_matrix=exact_fixed,edition=name,vertices=count*120,exact=count*120-unequal,max_packed_uv_error=worst)


def verify_s2_glide(path,native):
    # ce048 consumes the descriptor whose texture the original submits.
    # Measure its UV multipliers on both observed reflective face sizes.
    original=GlideImage(path.read_bytes(),s2=True)
    u=original.u
    total=0
    for extent in (8,128):
        original.heap=0x200000
        source,table,palette,descriptor=0x260000,0x2a0000,0x290000,0x154da4
        payload=bytearray(96)+bytearray(range(256))*256
        struct.pack_into('<8i',payload,0,160,64,extent,extent,0,0,0,0)
        struct.pack_into('<4i',payload,64,1,0,96,0)
        u.mem_write(source,bytes(payload))
        u.mem_write(palette,struct.pack('<256H',*(257*i for i in range(256))))
        u.mem_write(descriptor,bytes(56*3064))
        for addr,value in [(0x15476c,source),(0x154718,palette),(0x154d9c,table),(0x181374,0)]:
            original.i(addr,value)
        original.f(0x13373c,1)
        original.execute(0xce542,eax=0x40000,edx=7)
        assert struct.unpack('<2I',u.mem_read(table+8,8))==(extent,extent)
        assert original.getf(descriptor+0x2c)==original.getf(descriptor+0x30)==1
        uv,depths,xs=0x280000,0x281000,0x282000
        for addr,value in [(0xac00c,depths),(0xac0f4,xs),(0xac0ec,0),(0xac0e8,0)]:
            original.i(addr,value)
        original.f(xs,0);original.f(0xae0fc,0)
        for slide in (0,73,255):
            for direction in (-1.,-.5,0.,.5,1.):
                packed=127+round(127*direction)-slide
                for i in range(3):
                    original.i(depths+i*4,-256*(i+1))
                    u.mem_write(uv+8*i,struct.pack('<Ihh',0,packed,packed))
                original.i(original.STACK+0xc,uv);original.i(original.STACK+0x44,3)
                u.reg_write(UC_X86_REG_ESI,descriptor)
                original.execute(0xce048,0xce11f)
                for i in range(3):
                    vertex=0x180c78+i*60
                    for offset in (0x24,0x28):
                        actual=native.glide_uv(direction,slide,extent)
                        expected=original.getf(vertex+offset)/original.getf(vertex+0x20)/256
                        assert abs(expected-actual)<1e-6
                        total+=1
    return total


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('images',nargs=6,help='S2 indexed, 65K, 3Dfx, then SR indexed, 65K, 3Dfx')
    p.add_argument('--output',required=True,type=Path)
    args=p.parse_args()
    out=args.output.resolve()
    out.mkdir(parents=True,exist_ok=True)
    adapter=compile_adapter(out)
    rows=[verify(Path(path),profile,adapter) for path,profile in zip(args.images,PROFILES)]
    rows[2]['glide_submission_cases']=verify_s2_glide(Path(args.images[2]),adapter)
    print(json.dumps(rows,indent=2))
    (out/'results.json').write_text(json.dumps(rows,indent=2)+'\n')
    # One packed coordinate step is half a texel in the 128-square map.
    assert all(row['max_packed_uv_error']<=1 and
               row['exact_with_original_matrix']==row['vertices'] for row in rows)


if __name__=='__main__':
    main()
