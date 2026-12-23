"""Verify adjacent rear-window faces and their original 65K blend order at rest."""
import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import shutil
import tempfile
from types import SimpleNamespace

from verify_rally_ranked_glass import run
from verify_rally_ranked_layers import instrument


def sequences(lines):
    cells=defaultdict(list)
    for line in lines:
        x,y,kind,_,_,_,under,result,*_=map(int,line.split(','))
        cells[x,y].append((kind,under,result))
    return cells


def inspect(cells,width):
    scale=640//width
    join=317//scale
    expected={(x,y//scale) for x in range(312//scale,324//scale+1) for y in (246,256,266)}
    assert set(cells)==expected
    frames=[]
    for (x,y),writes in cells.items():
        order=[160,160,256,256] if x==join else [160,256]
        n,rest=divmod(len(writes),len(order))
        assert n and not rest,(x,y,writes)
        for k in range(n):
            sample=writes[k*len(order):(k+1)*len(order)]
            assert [w[0] for w in sample]==order,(x,y,sample)
            assert all(a[2]==b[1] for a,b in zip(sample,sample[1:])),(x,y,sample)
        frames.append(n)
    return dict(column=join,cells=len(cells),minimum_draws=min(frames),maximum_draws=max(frames))


def compare(args,exe,edition):
    ref=args.references/edition
    out=args.output/edition
    width=640 if edition=='START65H' else 320
    expected=inspect(sequences((ref/'dos-layers.csv').read_text().splitlines()),width)
    for label,binary in [('observed',exe),('installed',args.binary)]:
        path=out/label
        path.mkdir(parents=True,exist_ok=True)
        for name in ('dos.png','dos-frame.json'):
            shutil.copyfile(ref/name,path/name)
        run(SimpleNamespace(exe=edition,condition=0,camera_delay=2,check_course=True,
                            choice=args.choice,recording=args.recording,data=args.data,
                            binary=binary,output=path,reuse_dos=True))
    observed=out/'observed'
    native=inspect(sequences(line[6:] for line in (observed/'metal.log').read_text().splitlines()
                             if line.startswith('LAYER ')),width)
    frame=(out/'installed/metal.ppm').read_bytes()
    assert frame==(observed/'metal.ppm').read_bytes()
    return dict(original=expected,native=native,installed_frame_sha256=hashlib.sha256(frame).hexdigest())


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('build','binary','references','output','choice','recording','data'):
        p.add_argument('--'+name,type=Path,required=True)
    opt=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        executable=instrument(opt.build,Path(d),True)
        result={edition:compare(opt,executable,edition) for edition in ('START65L','START65H')}
    (opt.output/'results.json').write_text(json.dumps(result,indent=2)+'\n')
    print(result)
