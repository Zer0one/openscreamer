#!/usr/bin/env python3
"""Original Rally roster branch and staggered grid arithmetic oracle.

No asset loading, suspension settling, full initializer or gameplay claim.
"""
import argparse,ctypes as C,hashlib,json,random,subprocess
from pathlib import Path
from unicorn.x86_const import UC_X86_REG_EBX
from verify_rally_car import Original,Spec,Setup,Tuning
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--image',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--output',type=Path,default=Path('build/verification/rally-grid'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib=a.output.resolve()/'grid.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-fno-fast-math','-Iport/src','port/src/screamerrally/sr_sim_grid.c','port/src/screamerrally/sr_sim_car.c','-o',str(lib)],check=True);l=C.CDLL(str(lib))
l.rally_roster_models.argtypes=[C.POINTER(C.c_int)]+[C.c_int]*5
l.rally_grid_position.argtypes=[C.POINTER(C.c_int),C.c_float,C.c_float,C.c_float,C.c_int]
l.rally_attack_position.argtypes=l.rally_grid_position.argtypes
o=Original(image);cases=0
for selected in range(5):
 for mode in range(3):
  for league in range(4):
   for fifth in range(2):
    for difficulty in range(3):
     o.i(0x13291c,selected);o.i(0x134954,mode);o.i(0x12a3a8,league);o.i(0x12a388,0);o.i(0x12a450,fifth);o.i(0x12a3cc,difficulty)
     o.run(0x2b0b1,0x2c76c);out=(C.c_int*6)()
     assert l.rally_roster_models(out,selected,mode,league,fifth,difficulty)
     expected=[o.geti(0x13291c+i*0x2c) for i in range(6)]
     assert list(out)==expected,(selected,mode,league,fifth,difficulty,list(out),expected)
     cases+=1
rng=random.Random(27228196);maximum=0
for case in range(6000):
 x,z,heading=[C.c_float(v).value for v in (rng.uniform(-1e6,1e6),rng.uniform(-1e6,1e6),rng.uniform(-7,7))];slot=case%6;out=(C.c_int*2)()
 o.i(0x132928,slot);o.u.reg_write(UC_X86_REG_EBX,0);o.i(o.STACK+0x3d0,o.CAR);o.f(o.CAR+0x4e8,heading);o.f(o.STACK+0x3d4,x);o.f(o.STACK+0x3d8,z)
 o.run(0x28196,0x282ad)
 assert l.rally_grid_position(out,x,z,heading,slot)
 expected=[o.geti(o.CAR+0x4d8),o.geti(o.CAR+0x4e0)];error=max(abs(out[i]-expected[i]) for i in range(2));maximum=max(maximum,error)
 assert error==0,(case,list(out),expected,x,z,heading,slot)
for case in range(2000):
 x,z,heading=[C.c_float(v).value for v in (rng.uniform(-1e6,1e6),rng.uniform(-1e6,1e6),rng.uniform(-7,7))];side=case%2;out=(C.c_int*2)()
 o.i(0x132928,side);o.u.reg_write(UC_X86_REG_EBX,0);o.i(o.STACK+0x3d0,o.CAR);o.f(o.CAR+0x4e8,heading);o.f(o.STACK+0x3d4,x);o.f(o.STACK+0x3d8,z)
 o.run(0x28137,0x282ad);assert l.rally_attack_position(out,x,z,heading,side)
 assert list(out)==[o.geti(o.CAR+0x4d8),o.geti(o.CAR+0x4e0)],(case,list(out),x,z,heading)
l.rally_car_specs_read.argtypes=[C.c_void_p,C.c_size_t,C.POINTER(Spec)]
l.rally_car_tune_ai.argtypes=[C.POINTER(Tuning),C.POINTER(Spec),C.POINTER(Setup),C.c_int,C.POINTER(C.c_int),C.c_uint]
raw=(a.data/'GAME/CARS.DTR').read_bytes();specs=(Spec*20)();assert l.rally_car_specs_read(raw,len(raw),specs)==20
setup_cases=0
for model,spec in enumerate(specs):
 for track in range(7):
  td=(a.data/f'MAP{track+1}/MAP{track+1}DAT.DTR').read_text().split('TRACK_DATA',1)[1].split('END_LIST',1)[0]
  tokens=' '.join(line.split('*',1)[0] for line in td.splitlines()).split();preferred=(C.c_int*3)(*(int(v[1:]) for v in tokens[11:14]))
  for mode in [0,1,4]:
   for tyre in [-1,0,1,2]:
    request=Setup(2,2,tyre,2,2,2);out=Tuning()
    o.u.mem_write(o.CAR,bytes(0xcc8));o.u.mem_write(o.CAR+0x5c,bytes(spec));o.u.mem_write(o.SETUP,bytes(request));o.i(o.CAR+0xb4,0);o.i(0x13290c,track);o.i(0x132a28,mode)
    for j,v in enumerate(preferred):o.i(0x1258b0+j*4,v)
    o.run(0x14388,edx=o.SETUP)
    assert l.rally_car_tune_ai(C.byref(out),C.byref(spec),C.byref(request),track,preferred,mode)
    for name,off in [('top_speed',0x5c),('max_steer',0x6c),('grip',0x74),('brake_ratio',0x9c)]:
     assert getattr(out.spec,name)==o.getf(o.CAR+off),(model,track,mode,tyre,name,getattr(out.spec,name),o.getf(o.CAR+off))
    for j in range(4):assert out.spring[j]==o.geti(o.CAR+0x59c+j*0x70)
    setup_cases+=1
result=dict(passed=True,roster_cases=cases,grid_cases=6000,attack_grid_cases=2000,ai_setup_cases=setup_cases,max_grid_error=maximum,reference_image_sha256=digest,scope=__doc__.strip());(a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))
