"""Compare authored scenery transforms and block-space eyes with the five DOS renderers."""
import argparse
import ctypes
import json
from pathlib import Path
import subprocess
import tempfile

from verify_rally_body_pose import WRAPPER


def compare(lib, path):
    integer=ctypes.c_int
    six=integer*6
    rows=json.loads(path.read_text())
    models=set()
    static=animated=0
    for row in rows:
        assert not row['dynamic'], row
        actor=six(*row['actor'][2:8])
        eye=six(*row['eye'])
        block=six(*row['pose'])
        matrix=(integer*12)()
        local=(integer*3)()
        lib.pose(actor,eye,block,matrix)
        lib.block_eye(actor,eye,block,local)
        assert list(matrix)==row['matrix'],(path,row,list(matrix))
        assert list(local)==row['inverse'][9:],(path,row,list(local))
        models.add(row['actor'][0])
        if row['bind']==row['pose']:static+=1
        else:animated+=1
    assert static and models
    return dict(blocks=len(rows),models=len(models),bind_pose=static,changed_pose=animated)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--original',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        src=WRAPPER+"""
void block_eye(const int *actor,const int *eye,const int *block,int *out)
{
    rally_rotation body=rally_rotation_make(actor+3);
    int relative[3];
    for(int i=0;i<3;i++) relative[i]=actor[i]-eye[i+3];
    rally_block_eye(&body,relative,block+3,block,out);
}
"""
        dylib=Path(d)/'check.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',dylib],input=src,text=True,check=True)
        lib=ctypes.CDLL(str(dylib))
        report={p.parent.name:compare(lib,p) for p in sorted(args.original.glob('*/scenery-blocks.json'))}
        assert report
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(report)
