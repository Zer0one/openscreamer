#!/usr/bin/env python3
"""Rally AI numerical stage oracle with a prescribed target and no traffic.
Target advancement, traffic avoidance and race completion are separate checks.
"""
import argparse,ctypes as C,hashlib,random,subprocess,json,struct
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP,UC_X86_REG_EIP
from verify_rally_car import Original
class Input(C.Structure):_fields_=[('target',C.c_float*3)]+[(n,C.c_float) for n in ['route_heading','road_heading','clock','step','aggression','easing']]+[(n,C.c_int) for n in ['route_speed','arcade','started','id']]
class Output(C.Structure):_fields_=[(n,C.c_float) for n in ['steering','accelerator','handbrake','pace']]
a=argparse.ArgumentParser(description=__doc__);a.add_argument('--image',type=Path,required=True);a.add_argument('--data',type=Path,required=True);a.add_argument('--output',type=Path,default=Path('build/verification/rally-ai'));a=a.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
lib=a.output.resolve()/'ai.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src','-Iport/tests','port/src/screamerrally/sr_sim_car.c','port/src/screamerrally/sr_sim_drive.c','port/src/screamerrally/sr_sim_ai.c','port/tests/rally_ai_bridge.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.create.restype=C.c_void_p;l.create.argtypes=[C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.c_int];l.ai_fixture.argtypes=[C.c_void_p,C.POINTER(Input),C.POINTER(C.c_float),C.POINTER(Output),C.c_void_p]
files=[(a.data/'GAME/CARS.DTR').read_bytes(),(a.data/'MAP1/MAP1DAT.DTR').read_bytes(),(a.data/'CARS101/AUTO1.3DX').read_bytes()];args=[]
for b in files:args.extend([b,len(b)])
p=l.create(*args,0);assert p;image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67';o=Original(image);rng=random.Random(123116)
def skip(u,addr,size,_):
 sp=u.reg_read(UC_X86_REG_ESP);ret=struct.unpack('<I',u.mem_read(sp,4))[0];u.reg_write(UC_X86_REG_ESP,sp+8);u.reg_write(UC_X86_REG_EIP,ret)
o.u.hook_add(UC_HOOK_CODE,skip,begin=0x25380,end=0x25380)
maximum={k:0. for k in ['steering','accelerator','handbrake']}
for case in range(2000):
 v=(C.c_float*12)(rng.uniform(0,180),rng.uniform(0,6.28),rng.uniform(0,6.28),rng.uniform(-3,3),rng.uniform(-1,1),rng.random(),rng.choice([0,1]),rng.choice([.25,.9]),rng.choice([.25,.9]),rng.randrange(-10000,10000),0,rng.randrange(-10000,10000));i=Input();i.target[:]=[rng.randrange(-10000,10000),0,rng.randrange(-10000,10000)];i.route_heading=rng.uniform(0,6.28);i.road_heading=rng.uniform(0,6.28);i.clock=rng.uniform(0,30);i.step=.04;i.aggression=rng.uniform(.2,2);i.easing=.8;i.route_speed=rng.randrange(40);i.arcade=rng.randrange(2);i.started=1;i.id=0
 rec=C.create_string_buffer(0xcc8);out=Output();assert l.ai_fixture(p,C.byref(i),v,C.byref(out),rec);o.u.mem_write(o.CAR,rec.raw);o.i(o.CAR,0);o.i(o.CAR+0xb4,0);o.i(o.CAR+0xc4,0);o.i(o.CAR+0xc8,0);o.f(o.CAR+0x48,i.aggression);o.f(o.CAR+0x4c4,i.road_heading);o.f(o.CAR+0xf8,i.route_heading)
 for k,addr in [(0,0xd4),(2,0xdc)]:o.i(o.CAR+addr,int(i.target[k]))
 o.i(0x128a4c,0x1a0000);o.i(0x1a0000,0x1b0000);o.i(0x1b000c,i.route_speed);o.i(0x132908,0);o.i(0x132a28,i.arcade);o.i(0x1207d0,32);o.f(0x135d1c,i.clock);o.f(0x135d10,i.step);o.i(0x12584c,0x1d0000);o.f(0x1d0000+40*4,i.easing);o.run(0x16434,max_instructions=1000000)
 for key,addr in [('steering',0x660),('accelerator',0x1ec),('handbrake',0x1e8)]:
  error=abs(getattr(out,key)-o.getf(o.CAR+addr));maximum[key]=max(maximum[key],error);assert error<.0001,(case,key,getattr(out,key),o.getf(o.CAR+addr))
print('PASS 2000 AI cases',maximum);(a.output/'results.json').write_text(json.dumps({'passed':True,'cases':2000,'reference_image_sha256':digest,'max_errors':maximum,'scope':'prescribed target, no traffic; steering, accelerator, handbrake'},indent=2)+'\n')
