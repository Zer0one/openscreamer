#!/usr/bin/env python3
"""Compare original 0x1a394 body load transfer, including persistent spring goals.
No hooks: original math and easing routines execute, with prescribed easing rows.
"""
import argparse,ctypes as C,hashlib,json,random,subprocess
from pathlib import Path
from verify_rally_car import Original,Suspension,f32
class Lean(C.Structure):_fields_=[('goal',C.c_float*4),('pitch',C.c_float),('roll',C.c_float)]
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--image',type=Path,required=True);p.add_argument('--s2-image',type=Path);p.add_argument('--output',type=Path,default=Path('build/verification/rally-lean'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
b=a.image.read_bytes();sha=hashlib.sha256(b).hexdigest();assert sha=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib=a.output.resolve()/'lean.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src','port/src/screamerrally/sr_sim_car.c','port/src/screamerrally/sr_sim_drive.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.rally_lean_step.argtypes=[C.POINTER(Lean),C.POINTER(Suspension)]+[C.c_float]*5+[C.c_int]*3+[C.POINTER(C.c_float)]
s2=None
if a.s2_image:
 raw=a.s2_image.read_bytes();s2sha=hashlib.sha256(raw).hexdigest();assert s2sha=='cd437a8a46f150ff828561f12815482e652b8afb92524219d82ae6764904415b';s2=Original(raw)
o=Original(b);r=random.Random(10394);maximum=0;maximum_s2=0
for case in range(5000):
 s=Suspension();t=Lean();speed=f32(r.uniform(0,250));previous=speed if case%8==0 else f32(speed+r.uniform(-10,10));slip=0 if case%8==0 else f32(r.uniform(-3,3));step=f32(r.choice([.02,.04,.1]));clock=f32(r.random());width=r.randrange(1000,2200);length=r.randrange(2000,3500);blocked=case%7==0;ease=(C.c_float*100)(*[r.random() for _ in range(100)])
 o.u.mem_write(o.CAR,bytes(0xcc8));o.i(0x12584c,0x1a0000);o.u.mem_write(0x1a0000,bytes(ease));o.f(0x135d10,step)
 for off,value in [(0x500,speed),(0x75c,previous),(0x4d4,slip),(0x30,clock)]:o.f(o.CAR+off,value)
 o.i(o.CAR+0x4c8,width);o.i(o.CAR+0x4d0,length);o.i(o.CAR+0x4c,8 if blocked and case%2 else 0);o.i(o.CAR+0x150,int(blocked and not case%2))
 for i in range(4):
  w=s.wheel[i];w.rest=r.uniform(50,200);w.travel=r.uniform(10,180);t.goal[i]=r.uniform(-100,300)
  for off,v in [(0x18,w.rest),(0x20,w.travel),(0x1c,t.goal[i])]:o.f(o.CAR+0x574+i*0x70+off,v)
 t.pitch=r.uniform(-.5,.5);t.roll=r.uniform(-.5,.5);o.f(o.CAR+0xc18,t.pitch);o.f(o.CAR+0xc20,t.roll)
 if s2:
  s2.u.mem_write(s2.CAR,bytes(o.u.mem_read(o.CAR,0xcc8)));s2.i(0x1240c0,0x1a0000);s2.u.mem_write(0x1a0000,bytes(ease));s2.f(0x133350,step);s2.run(0x1c4fb)
 o.run(0x1a394);assert l.rally_lean_step(C.byref(t),C.byref(s),speed,previous,slip,step,clock,width,length,blocked,ease)
 for i,native in list(enumerate(t.goal))+[(4,t.pitch),(5,t.roll)]:
  original=o.getf(o.CAR+(0x574+i*0x70+0x1c if i<4 else 0xc18 if i==4 else 0xc20));error=abs(native-original);maximum=max(maximum,error);assert error<.0001,(case,i,native,original)
  if s2:
   other=s2.getf(s2.CAR+(0x574+i*0x70+0x1c if i<4 else 0xc18 if i==4 else 0xc20));maximum_s2=max(maximum_s2,abs(other-original));assert abs(other-original)<.0001,(case,i,'S2/Rally',other,original)
result=dict(passed=True,cases=5000,max_float_error=maximum,reference_image_sha256=sha,scope=__doc__,s2_original_cases=5000 if s2 else 0,max_s2_rally_error=maximum_s2,s2_image_sha256=s2sha if s2 else None);(a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))
