#!/usr/bin/env python3
"""Original Rally traffic/steering oracle with prescribed target and road distances.
Path advancement and full frame ordering are verified separately.
"""
import argparse,ctypes as C,hashlib,random,subprocess,json,struct
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP,UC_X86_REG_EIP
from verify_rally_car import Original
class Input(C.Structure):_fields_=[('target',C.c_float*3)]+[(n,C.c_float) for n in ['route_heading','road_heading','clock','step','aggression','easing']]+[(n,C.c_int) for n in ['route_speed','arcade','started','id']]
class Output(C.Structure):_fields_=[(n,C.c_float) for n in ['steering','accelerator','handbrake','pace']]
a=argparse.ArgumentParser(description=__doc__);a.add_argument('--image',type=Path,required=True);a.add_argument('--data',type=Path,required=True);a.add_argument('--output',type=Path,default=Path('build/verification/rally-traffic'));a.add_argument('--coordinate-extent',type=int,default=10000);a=a.parse_args();assert 1<=a.coordinate_extent<=10000000;a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
lib=a.output.resolve()/'ai.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src','-Iport/tests','port/src/screamerrally/sr_sim_car.c','port/src/screamerrally/sr_sim_drive.c','port/src/screamerrally/sr_sim_ai.c','port/tests/rally_ai_bridge.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.create.restype=C.c_void_p;l.create.argtypes=[C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.c_int];l.ai_fixture.argtypes=[C.c_void_p,C.POINTER(Input),C.POINTER(C.c_float),C.POINTER(Output),C.c_void_p]
files=[(a.data/'GAME/CARS.DTR').read_bytes(),(a.data/'MAP1/MAP1DAT.DTR').read_bytes(),(a.data/'CARS101/AUTO1.3DX').read_bytes()];args=[]
for b in files:args.extend([b,len(b)])
p=l.create(*args,0);assert p;image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67';o=Original(image);rng=random.Random(123116)
def skip(u,addr,size,_):
 sp=u.reg_read(UC_X86_REG_ESP);ret=struct.unpack('<I',u.mem_read(sp,4))[0];u.reg_write(UC_X86_REG_ESP,sp+8);u.reg_write(UC_X86_REG_EIP,ret)
o.u.hook_add(UC_HOOK_CODE,skip,begin=0x25380,end=0x25380)
maximum={k:0. for k in ['steering','accelerator','handbrake']}
class Vehicle(C.Structure):_fields_=[('position',C.c_int*3)]+[(n,C.c_int) for n in ['width','length','controlled']]+[(n,C.c_float) for n in ['speed','distance','lateral']]+[('flags',C.c_uint)]
l.traffic_fixture.argtypes=[C.c_void_p,C.POINTER(Input),C.POINTER(C.c_float),C.POINTER(Output),C.c_void_p,C.POINTER(Vehicle),C.c_int]
counts={'marked':0,'following':0,'overtaking':0}
for surface in range(64):
 for tyre in range(3):o.f(0x11e518+surface*36+tyre*4,1.)
for case in range(6000):
 v=(C.c_float*12)(rng.uniform(0,180),rng.uniform(0,6.28),rng.uniform(0,6.28),rng.uniform(-3,3),rng.uniform(-1,1),rng.random(),rng.choice([0,1]),rng.choice([.25,.9]),rng.choice([.25,.9]),rng.randrange(-a.coordinate_extent,a.coordinate_extent),0,rng.randrange(-a.coordinate_extent,a.coordinate_extent));i=Input();i.target[:]=[rng.randrange(-a.coordinate_extent,a.coordinate_extent),0,rng.randrange(-a.coordinate_extent,a.coordinate_extent)];i.route_heading=rng.uniform(0,6.28);i.road_heading=rng.uniform(0,6.28);i.clock=rng.uniform(0,30);i.step=.04;i.aggression=rng.uniform(.2,2);i.easing=.8;i.route_speed=rng.randrange(40);i.arcade=rng.randrange(2);i.started=1;i.id=0
 
 count=rng.randrange(1,7);i.id=rng.randrange(count)
 i.clock=rng.choice([3.,6.,6.01,8.,30.]);i.road_heading=i.route_heading if case%2 else i.road_heading
 traffic=(Vehicle*count)();rec=C.create_string_buffer(0xcc8);out=Output();assert l.ai_fixture(p,C.byref(i),v,C.byref(out),rec)
 width,length=struct.unpack_from('<i',rec.raw,0x4c8)[0],struct.unpack_from('<i',rec.raw,0x4d0)[0]
 for j,c in enumerate(traffic):
  c.position[:]=[rng.randrange(-a.coordinate_extent,a.coordinate_extent),0,rng.randrange(-a.coordinate_extent,a.coordinate_extent)];c.width=width;c.length=length;c.controlled=rng.randrange(2);c.speed=rng.uniform(0,180);c.distance=rng.randrange(-2000,2000);c.lateral=rng.randrange(-1000,1000);c.flags=rng.randrange(256)
 traffic[i.id].position[:]=[int(v[9]),0,int(v[11])];traffic[i.id].speed=v[0]
 # Put some slower cars directly on the predicted-to-target segment.
 if case%3==0 and count>1:
  import math
  j=(i.id+1)%count;ahead=v[0]*i.step*1.5*111;ax=int(v[9])+math.sin(v[1])*ahead;az=int(v[11])-math.cos(v[1])*ahead;t=rng.uniform(-.1,.9)
  traffic[j].position[:]=[int(ax+(i.target[0]-ax)*t+rng.randrange(-50,51)),0,int(az+(i.target[2]-az)*t+rng.randrange(-50,51))];traffic[j].speed=v[0]*.5
 before=bytes(traffic)
 assert l.traffic_fixture(p,C.byref(i),v,C.byref(out),rec,traffic,count)
 o.CAR=0x11906c+0xcc8*i.id
 for j in range(count):
  base=0x11906c+j*0xcc8;c=Vehicle.from_buffer_copy(before[j*C.sizeof(Vehicle):(j+1)*C.sizeof(Vehicle)])
  o.u.mem_write(base,bytes(0xcc8))
  for k in range(3):o.i(base+0x4d8+4*k,c.position[k])
  for off,val in [(0x4c8,c.width),(0x4d0,c.length),(0xb4,c.controlled),(0x4c,c.flags)]:o.i(base+off,val)
  for off,val in [(0x500,c.speed),(0x4bc,c.distance),(0x4c0,c.lateral)]:o.f(base+off,val)
 o.u.mem_write(o.CAR,rec.raw);o.i(o.CAR,i.id);self=Vehicle.from_buffer_copy(before[i.id*C.sizeof(Vehicle):(i.id+1)*C.sizeof(Vehicle)]);o.i(o.CAR+0xb4,self.controlled);o.i(o.CAR+0x4c,self.flags);o.f(o.CAR+0x4bc,self.distance);o.f(o.CAR+0x4c0,self.lateral);o.i(o.CAR+0xc4,0);o.i(o.CAR+0xc8,0);o.f(o.CAR+0x48,i.aggression);o.f(o.CAR+0x4c4,i.road_heading);o.f(o.CAR+0xf8,i.route_heading)
 for k,addr in [(0,0xd4),(2,0xdc)]:o.i(o.CAR+addr,int(i.target[k]))
 o.i(0x128a4c,0x1a0000);o.i(0x1a0000,0x1b0000);o.i(0x1b000c,i.route_speed);o.i(0x132908,count);o.i(0x132a28,i.arcade);o.i(0x1207d0,32);o.f(0x135d1c,i.clock);o.f(0x135d10,i.step);o.i(0x12584c,0x1d0000);o.f(0x1d0000+40*4,i.easing);o.run(0x16434,max_instructions=1000000)
 for j,c in enumerate(traffic):
  assert c.flags==o.geti(0x11906c+j*0xcc8+0x4c),(case,'flags',j,c.flags,o.geti(0x11906c+j*0xcc8+0x4c))
 if traffic[i.id].flags&32:counts['marked']+=1
 if abs(i.road_heading-i.route_heading)<.9 and i.clock>6:counts['overtaking']+=1
 else:counts['following']+=1
 for key,addr in [('steering',0x660),('accelerator',0x1ec),('handbrake',0x1e8)]:
  error=abs(getattr(out,key)-o.getf(o.CAR+addr));maximum[key]=max(maximum[key],error);assert error<.0001,(case,key,getattr(out,key),o.getf(o.CAR+addr))
print('PASS 6000 traffic cases',maximum,counts);(a.output/'results.json').write_text(json.dumps({'passed':True,'cases':6000,'coordinate_extent':a.coordinate_extent,'branches':counts,'reference_image_sha256':digest,'max_errors':maximum,'scope':'prescribed target and road distances; 1-6 cars, traffic flags, steering, accelerator, handbrake'},indent=2)+'\n')
