"""Compare both original starting-offset paths to Rally C on every Rally edition."""
import ctypes as C
import hashlib
import json
from pathlib import Path
import random
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EBX
from rally_f0_page_routes import directory, profiles, read
from verify_rally_car import Original


def locate(name):
    [owner] = [r for r in read(name+'-census')
               if {'misc','ashadow'} <= {s['text'] for s in r['original_strings']}]
    rows = read('direct-closure/'+name+'-facts')['functions']
    ops = next(r['instructions'] for r in rows if r['entry']==owner['entry'])
    candidates = [j-4 for j,s in enumerate(ops) if s['text']=='IDIV ECX'
                  and [v['text'] for v in ops[j-3:j]]==['MOV EDX,EAX','MOV ECX,0x2','SAR EDX,0x1f']
                  and ops[j+2]['text']=='FLD float ptr [EAX + 0x4e8]']
    a,b = candidates
    start,grid = (int(ops[j]['at'],16) for j in candidates)
    assert grid-start == 0x28196-0x28137
    [slot] = [r['target'] for r in ops[a]['references'] if r['type']=='DATA']
    assert ops[a]['text']==ops[b]['text']
    endpoint = grid+(0x282ad-0x28196)
    assert any(int(s['at'],16)==endpoint for s in ops)
    return start,grid,endpoint,int(slot,16)


def compare(name,lib):
    start,grid,end,slot = locate(name)
    blob=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest()==profiles[name]['image_sha256']
    dos=Original(blob)
    # Keep car and stack outside the original image in all profiles.
    dos.CAR=0x280000
    assert len(blob)<dos.CAR
    rng=random.Random(28196)
    for i in range(160):
        x,z,yaw = (C.c_float(rng.uniform(-m,m)).value for m in (100000,100000,7))
        for attack,pc,slots,service in [(False,grid,6,lib.rally_grid_position),(True,start,2,lib.rally_attack_position)]:
            for side in range(slots):
                dos.i(slot,side)
                dos.u.reg_write(UC_X86_REG_EBX,0)
                dos.i(dos.STACK+0x3d0,dos.CAR)
                dos.f(dos.CAR+0x4e8,yaw)
                dos.f(dos.STACK+0x3d4,x)
                dos.f(dos.STACK+0x3d8,z)
                dos.run(pc,end)
                out=(C.c_int*2)()
                assert service(out,x,z,yaw,side)==1
                assert list(out)==[dos.geti(dos.CAR+o) for o in (0x4d8,0x4e0)], (name,i,attack,side)
    return dict(attack=hex(start),grid=hex(grid),stop=hex(end),slot=hex(slot),
                normal_cases=960,attack_cases=320,source_sha256=hashlib.sha256(Path('port/src/screamerrally/sr_sim_grid.c').read_bytes()).hexdigest())


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        dylib=Path(tmp)/'grid.dylib'
        subprocess.run(['cc','-Iport/src','-dynamiclib','-O2','-ffp-contract=off','port/src/screamerrally/sr_sim_grid.c','-o',str(dylib)],check=True)
        lib=C.CDLL(str(dylib))
        for service in (lib.rally_grid_position,lib.rally_attack_position):
            service.argtypes=[C.POINTER(C.c_int),C.c_float,C.c_float,C.c_float,C.c_int]
        result={n:compare(n,lib) for n in profiles if n!='s2'}
    (directory/'starting-grid.json').write_text(json.dumps(result,indent=2)+'\n')
    for name,r in result.items():
        print(name,r['grid'],r['normal_cases'],r['attack_cases'])
