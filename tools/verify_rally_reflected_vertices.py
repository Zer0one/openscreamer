"""Reproduce the packed UV pair for each original car vertex in a garage or a race."""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from verify_rally_body_pose import WRAPPER

Float3=ctypes.c_float*3
Int3=ctypes.c_int32*3
Int12=ctypes.c_int32*12


def models(assets):
    result={}
    for path in sorted(assets.glob('CARS*/*.3DX')):
        data=path.read_bytes()
        count=struct.unpack_from('<I',data,20)[0]
        offsets={struct.unpack_from('<I',data,24+0x34*detail+4*i)[0]
                 for detail in range(3) for i in range(count)}
        for offset in sorted(offsets-{0}):
            address=struct.unpack_from('<i',data,offset+0x20)[0]
            if address<0:continue
            n=struct.unpack_from('<I',data,offset+0x10)[0]
            if n==0 or struct.unpack_from('<I',data,address)[0]!=n:continue
            raw=data[address+4:address+4+12*n]
            key=hashlib.sha256(raw).hexdigest()
            block=struct.unpack_from('<I',data,offset+12)[0]
            bind=struct.unpack_from('<6i',data,block+4)
            result.setdefault(key,(str(path.relative_to(assets)),bind,list(struct.iter_unpack('<3f',raw))))
    return result


def compare(sample,bank,library):
    model,bind,normals=bank[sample['normals_sha']]
    matrix=Int12(*sample['matrix'])
    if 'camera' in sample:
        predicted=Int12()
        six=ctypes.c_int32*6
        library.pose(six(*sample['actor'][2:8]),six(*sample['camera']),six(*bind),predicted)
        assert list(predicted)==list(matrix),(model,bind,list(predicted),list(matrix))
    packed=(ctypes.c_int32*2)()
    slide=(ctypes.c_int32*2)(*sample['scroll'])
    for i,(p,n,pair) in enumerate(zip(sample['points'],normals,sample['uv'],strict=True)):
        library.uv(Int3(*p),Float3(*n),matrix,slide,packed)
        assert list(packed)==pair,(model,i,list(packed),pair)
    return dict(model=model,vertices=len(normals),scroll=list(slide),matrix_from_menu_pose='camera' in sample)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--assets',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('references',type=Path,nargs='+')
    args=p.parse_args()
    mesh=models(args.assets)
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)
        source=path/'test.c'
        source.write_text(WRAPPER+"""
#include "common/reflection_uv.h"
void uv(const int *point,const float *normal,const int *original,const int *slide,int *out)
{
    float m[4][3]={{0}},direction[2];
    for(int i=0;i<3;i++)for(int k=0;k<3;k++)
        m[i][k]=(float)(k==1?original[3*i+k]:-original[3*i+k])/16384.f;
    rally_reflected_vertex(-point[0],point[1],-point[2],normal,m,direction);
    for(int k=0;k<2;k++)
        out[k]=(int)os_reflection_texel(direction[k],slide[k],128,OS_REFLECTION_RALLY_SOFTWARE);
}
""")
        lib=path/'test.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',source,'-o',lib],check=True)
        native=ctypes.CDLL(str(lib))
        native.uv.argtypes=[Int3,Float3,Int12,ctypes.POINTER(ctypes.c_int32),ctypes.POINTER(ctypes.c_int32)]
        report={str(file):[compare(row,mesh,native) for row in json.loads(file.read_text())]
                for file in args.references}
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(sum(len(s) for s in report.values()),'actors,',sum(x['vertices'] for s in report.values() for x in s),'matching UV pairs')
