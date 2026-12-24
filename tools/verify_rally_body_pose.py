"""Replay the captured actor, body block and eye publications through the native transform."""
import argparse
import ctypes
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from rally_menu_fixups import profiles

WRAPPER = """
#include "screamerrally/sr_draw_transform.h"
int trig(int angle,int component){return rally_turn_table[angle][component];}
void pose(const int *actor,const int *eye,const int *block,int *out)
{
    rally_rotation body=rally_rotation_make(actor+3);
    rally_rotation camera=rally_rotation_make(eye);
    rally_rotation view=rally_rotation_inverse(&camera);
    int relative[3];
    for(int i=0;i<3;i++)relative[i]=actor[i]-eye[i+3];
    rally_body_transform(&body,&view,relative,block+3,block,out);
}
"""


def verify_table(trig):
    start=0xb5ab8
    original=Path(profiles['rally']['image']).read_bytes()[start:start+8*2048]
    pairs=[(s>>1,c>>1) for s,c in struct.iter_unpack('<h2xh2x',original)]
    assert pairs==[(trig(i,0),trig(i,1)) for i in range(2048)]
    return {name:hex(Path(profiles[name]['image']).read_bytes().index(original))
            for name in ('rally','STARTH','START65L','START65H','rally-3dfx','s2')}


def verify(directory,model,transform):
    raw=model.read_bytes()
    block=struct.unpack_from('<I',raw,0x18)[0]
    count=struct.unpack_from('<I',raw,block+0x10)[0]
    offset=struct.unpack_from('<I',raw,block+0x1c)[0]
    vertices=list(struct.iter_unpack('<3h',raw[offset:offset+count*6]))
    assert len(vertices)==141
    results=[]
    for row in json.loads((directory/'poses/poses.json').read_text()):
        six=ctypes.c_int32*6
        m=(ctypes.c_int32*12)()
        transform(six(*row['pose'][2:8]),six(*row['camera_draw']),six(*row['block_pose']),m)
        assert list(m)==row['matrix'],(directory,row['record'],list(m),row['matrix'])
        projected=[[round(m[9+k]+sum(v[i]*m[3*i+k] for i in range(3))/16384)
                    for k in range(3)] for v in vertices]
        assert projected==row['points'],(directory,row['record'])
        results.append(dict(record=row['record'],matrix_coefficients=12,vertices=len(projected)))
    assert results
    return results


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--references',type=Path,required=True)
    p.add_argument('--model',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('editions',nargs='+')
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)
        source=path/'test.c'
        source.write_text(WRAPPER)
        lib=path/'test.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',source,'-o',lib],check=True)
        native=ctypes.CDLL(str(lib))
        pose=native.pose
        pose.argtypes=[ctypes.POINTER(ctypes.c_int32)]*4
        report=dict(table_offsets=verify_table(native.trig),editions={ed:verify(args.references/ed,args.model,pose)
                                                           for ed in args.editions})
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(report)
