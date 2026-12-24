#!/usr/bin/env python3
"""Original Rally 0x25764 rank, SKILLS and DISTANCER oracle. Developer-only."""
import argparse,ctypes as C,random,struct,json,hashlib,subprocess
from pathlib import Path
from verify_rally_car import Original
class Config(C.Structure):_fields_=[('skills',(C.c_float*7)*3)]+[(n,C.c_float) for n in ['spacing_km','spacing_strength','overtake_seconds']]
class Car(C.Structure):_fields_=[(n,C.c_float) for n in ['progress','distance','handicap']]+[('flags',C.c_uint),('controlled',C.c_int),('place',C.c_int)]
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--image',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--output',type=Path,default=Path('build/verification/rally-competition'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
lib=a.output.resolve()/'competition.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-fno-fast-math','-Iport/src','port/src/screamerrally/sr_sim_competition.c','port/src/screamerrally/sr_sim_car.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.rally_competition_read.argtypes=[C.c_char_p,C.c_size_t,C.POINTER(Config)];l.rally_competition_step.argtypes=[C.POINTER(Car),C.c_int,C.POINTER(Config),C.c_int,C.c_uint,C.c_float]
t=(a.data/'GAME/MISC.DTR').read_bytes();config=Config();assert l.rally_competition_read(t,len(t),C.byref(config));image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67';o=Original(image);rng=random.Random(171116);base=0x11906c;maximum=0
for case in range(5000):
 count=rng.randrange(1,7);cars=(Car*count)();clock=C.c_float(rng.choice([0,3,5.9,6,8,8.9,16.2,24,40,80,160,1.2,9.9])).value;level=rng.randrange(3);mode=rng.choice([0,1,2,4,8,16,32,64,128]);rows=[rng.uniform(0,9) for _ in range(21)] if case%3==0 else list(sum([list(r) for r in config.skills],[]));params=Config();C.memmove(C.byref(params),C.byref(config),C.sizeof(config));params.spacing_strength=rng.choice([0,.2,1]);params.overtake_seconds=rng.choice([5,20,30]);params.spacing_km=rng.choice([.1,.2,.4])
 for i,v in enumerate(rows):params.skills[i//7][i%7]=v;o.f(0x12081c+i*4,v)
 for j,v in enumerate([params.spacing_km,params.spacing_strength,params.overtake_seconds]):o.f(0x120870+j*4,v)
 o.i(0x132908,count);o.i(0x132a28,mode);o.i(0x132a64,level);o.f(0x135d1c,clock)
 for i,c in enumerate(cars):
  c.progress=rng.choice([0,10,12,12,100,rng.uniform(-30,300)]);c.distance=rng.uniform(-500000,500000);c.handicap=rng.random()*5;c.flags=rng.choice([0,0,2]);c.controlled=rng.randrange(2);c.place=rng.randrange(1,count+1)
  o.u.mem_write(base+0xcc8*i,bytes(0xcc8));o.f(base+0xcc8*i+0x4b8,c.progress);o.f(base+0xcc8*i+0x4bc,c.distance);o.f(base+0xcc8*i+0x48,c.handicap);o.i(base+0xcc8*i+0x4c,c.flags);o.i(base+0xcc8*i+0xb4,c.controlled);o.i(base+0xcc8*i+0xc30,c.place)
 before=bytes(cars);assert l.rally_competition_step(cars,count,C.byref(params),level,mode,clock);o.run(0x25764,max_instructions=200000)
 for i,c in enumerate(cars):
  original=o.getf(base+0xcc8*i+0x48);error=abs(c.handicap-original);maximum=max(maximum,error)
  assert c.place==o.geti(base+0xcc8*i+0xc30),(case,'place',i,c.place,o.geti(base+0xcc8*i+0xc30))
  
  if error>=.00001:print('fixture',case,[(Car.from_buffer_copy(before[j*C.sizeof(Car):(j+1)*C.sizeof(Car)]).distance,Car.from_buffer_copy(before[j*C.sizeof(Car):(j+1)*C.sizeof(Car)]).controlled) for j in range(count)],'spacing',params.spacing_km,params.spacing_strength,flush=True)
  assert error<.00001,(case,'handicap',i,c.handicap,original,clock,params.overtake_seconds,[Car.from_buffer_copy(before[j*C.sizeof(Car):(j+1)*C.sizeof(Car)]).controlled for j in range(count)])
(a.output/'results.json').write_text(json.dumps(dict(passed=True,cases=5000,maximum_handicap_error=maximum,reference_image_sha256=digest,scope='prescribed progress/distance; original rank, SKILLS and DISTANCER numeric stage'),indent=2)+'\n');print('PASS 5000 original competition cases; max error',maximum)
