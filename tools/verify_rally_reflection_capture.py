"""Compare Rally race vertices captured at 0160:27c69f with the native renderer.

samples.json contains the original view points, normals, UV output, camera and
object matrix per call. CARS102 contains privately extracted 3DX/MLB files.
The report distinguishes a matched vertex calculation from a rendered frame.
"""
import argparse
import collections
import ctypes
import json
import math
from pathlib import Path
import struct
import subprocess
import tempfile


def word(data, offset):
    return struct.unpack_from('<I', data, offset)[0]


def models(directory):
    entries = {}
    for path in sorted(directory.glob('AUTO*.3DX')):
        data = path.read_bytes()
        material = path.with_suffix('.MLB').read_bytes()
        for bank in range(3):
            block = word(data, 24 + 52*bank)
            if not block:
                continue
            count = word(data, block + 16)
            normals = word(data, block + 32)
            if normals == 0xffffffff:
                continue
            assert word(data, normals) == count
            geometry = word(data, block + 28)
            verts = list(struct.iter_unpack('<3h', data[geometry:geometry + count*6]))
            faces = set()
            for octant in range(8):
                offset = word(data, block + 40 + octant*4)
                if not offset:
                    continue
                for (face,) in struct.iter_unpack('<H', data[block+offset:(len(data)//2)*2]):
                    if face == 65535:
                        break
                    faces.add(block + face)
            reflective = set()
            for face in faces:
                mat, n = struct.unpack_from('<2H', data, face + 4)
                if word(material, mat) == 160:
                    reflective.update(v//6 for v in struct.unpack_from('<'+'H'*n, data, face+8))
            near = word(data, 24)
            center = struct.unpack_from('<3h', data, near+4)
            key = data[normals+4:normals+4+12*count]
            entries[key] = (path.stem, bank, verts, center, reflective)
    return entries


def verify(records, catalogue, vertex):
    counts = collections.Counter()
    banks = collections.Counter()
    matrix_error = 0.0
    worst = 0
    for row in records:
        assert row['eip'] == '160:27c69f'
        count = row['count']
        assert all(len(row[field]) == count for field in ('uv','src_n','dst_n','points'))
        raw = b''.join(struct.pack('<3f', *v) for v in row['src_n'])
        model, bank, local, center, glass = catalogue[raw]
        banks[(model, bank)] += 1
        m = [q/16384 for q in row['matrix']]
        # Derive the basis from the stored camera angles independently of the
        # original per-vertex UV output. The original uses a quantized table.
        pitch, heading, roll = row['camera_record'][3:]
        yaw = heading - math.pi/2
        cy,sy,cp,sp = math.cos(yaw),math.sin(yaw),math.cos(pitch),math.sin(pitch)
        cr,sr = math.cos(-roll),math.sin(-roll)
        camera = []
        for right,up,forward in [(sy,-cy*sp,cy*cp),(0,cp,sp),(-cy,-sy*sp,sy*cp)]:
            camera.extend((-(right*cr+up*sr),up*cr-right*sr,-forward))
        matrix_error = max(matrix_error,max(abs(a-b) for a,b in zip(camera,row['cam'])))
        # Measure the distance to the PRIMARY block's transformed bounding
        # center, even when the original drew an alternate body.
        def rotated(v):
            return [sum(v[i]*m[i*3+j] for i in range(3)) for j in range(3)]
        offset = [p-q for p,q in zip(row['points'][0],rotated(local[0]))]
        distance = round(math.dist([a+b for a,b in zip(offset,rotated(center))],[0]*3))
        assert bank == int(distance >= 2000) + int(distance >= 8000)
        for i,(point,n,expected) in enumerate(zip(row['points'],row['src_n'],row['uv'])):
            assert max(abs(a+b-c) for a,b,c in zip(offset,rotated(local[i]),point)) < 2
            normal = rotated(n)
            assert max(abs(a-b) for a,b in zip(normal,row['dst_n'][i])) < 0.0002
            x,y,z = point
            nx,ny,nz = row['dst_n'][i]
            out = (ctypes.c_float*2)()
            vertex(-x,y,-z,-nx,ny,-nz,*row['scroll'],out)
            error = max(abs(out[k]-expected[k]) for k in range(2))
            worst = max(worst,error)
            counts['vertices'] += 1
            counts['exact'] += int(error == 0)
            if i in glass:
                counts['reflective_face_vertices'] += 1
                counts['reflective_exact'] += int(error == 0)
            # Before the correction, the unrolled host used right and up.
            length = math.sqrt(x*x+y*y+z*z)
            dot2 = 2*(x*nx+y*ny+z*nz)/length
            old = (-dot2*nx+x/length,dot2*ny-y/length)
            before = [127+round(v*127)-slide for v,slide in zip(old,row['scroll'])]
            counts['previous_exact'] += int(before == expected)
    assert matrix_error < 0.006 and worst <= 1
    return dict(poses=len(records),**counts,maximum_packed_error=worst,
                max_camera_matrix_error=matrix_error,
                body_banks={f'{m}/{b}':n for (m,b),n in sorted(banks.items())})


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('samples',type=Path)
    p.add_argument('cars',type=Path)
    p.add_argument('--output',type=Path,required=True)
    args = p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        adapter = Path(tmp)/'uv.c'
        lib = Path(tmp)/'uv.dylib'
        adapter.write_text('''#include "common/reflection_uv.h"
void vertex(float x,float y,float z,float nx,float ny,float nz,int u,int v,float *out){
    float d[2]; os_reflection_direction(x,y,z,nx,ny,nz,1,0,OS_REFLECTION_RALLY,d);
    out[0]=2*os_reflection_texel(d[0],u,128,OS_REFLECTION_RALLY);
    out[1]=2*os_reflection_texel(d[1],v,128,OS_REFLECTION_RALLY);
}
''')
        subprocess.run(['cc','-O2','-dynamiclib','-Iport/src',adapter,'-o',lib],check=True)
        vertex = ctypes.CDLL(str(lib)).vertex
        vertex.argtypes = [ctypes.c_float]*6+[ctypes.c_int]*2+[ctypes.POINTER(ctypes.c_float)]
        result = verify(json.loads(args.samples.read_text()),models(args.cars),vertex)
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result))

if __name__ == '__main__':
    main()
