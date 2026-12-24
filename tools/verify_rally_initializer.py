#!/usr/bin/env python3
"""Original numeric constructor tail 0x28396..0x284ac with five original geometries and all twenty standard car tunings.
World queries supplied flat; asset allocation and final tuning are separate oracles.
"""
import argparse,ctypes as C,hashlib,json,random,struct,subprocess
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP,UC_X86_REG_EIP,UC_X86_REG_EAX
from verify_rally_car import Original
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--image',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--output',type=Path,default=Path('build/verification/rally-initializer'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
b=a.image.read_bytes();sha=hashlib.sha256(b).hexdigest();assert sha=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib=a.output.resolve()/'init.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src','-Iport/tests','port/src/screamerrally/sr_sim_car.c','port/src/screamerrally/sr_sim_drive.c','port/tests/rally_init_bridge.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.create.argtypes=[C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.c_int];l.create.restype=C.c_void_p;l.init_fixture.argtypes=[C.c_void_p,C.c_int,C.c_int,C.c_float,C.c_void_p,C.c_void_p];l.init_tune.argtypes=[C.c_void_p,C.c_void_p,C.c_size_t,C.c_int];l.export_roads.argtypes=[C.c_void_p,C.c_void_p]
o=Original(b)
def world(u,addr,size,_):
 if addr==0x21b00:
  o.i(0x3fe6c,0);o.i(0x3fec0,3)
  for k,v in enumerate([0,16384,0]):o.i(0x3fe74+k*4,v)
 else:o.f(0x11e504,0)
 sp=u.reg_read(UC_X86_REG_ESP);ret=o.geti(sp);u.reg_write(UC_X86_REG_ESP,sp+4);u.reg_write(UC_X86_REG_EIP,ret);u.reg_write(UC_X86_REG_EAX,1)
for addr in [0x21b00,0x22bfc]:o.u.hook_add(UC_HOOK_CODE,world,begin=addr,end=addr)
o.run(0x25fca,0x2603c,max_instructions=3000000);o.i(0x12584c,0x120a2c+49*400);o.f(0x135d10,.02);r=random.Random(272);maximum=0
for model in range(1,6):
 args=[]
 for name in ['GAME/CARS.DTR','MAP1/MAP1DAT.DTR',f'CARS101/AUTO{model}.3DX']:
  raw=(a.data/name).read_bytes();args.extend([raw,len(raw)])
 state=l.create(*args,0);assert state;roads=C.create_string_buffer(64*36);l.export_roads(state,roads);o.u.mem_write(0x11e514,roads.raw)
 for fixture in range(400):
  assert l.init_tune(state,args[0],args[1],fixture//100*5+model-1)
  x,z=r.randrange(-100000,100000),r.randrange(-100000,100000);yaw=C.c_float(r.uniform(-6,6)).value;before=C.create_string_buffer(0xcc8);after=C.create_string_buffer(0xcc8);assert l.init_fixture(state,x,z,yaw,before,after)
  o.u.mem_write(o.CAR,before.raw);o.i(o.STACK+0x3d0,o.CAR);o.run(0x28396,0x284ac)
  for off in [0x4d8,0x4dc,0x4e0]+[0x5a4+i*0x70 for i in range(4)]:assert struct.unpack_from('<i',after.raw,off)[0]==o.geti(o.CAR+off),(model,fixture,hex(off),struct.unpack_from('<i',after.raw,off)[0],o.geti(o.CAR+off))
  for off in [0x500,0x508,0x510]+[0x588+i*0x70 for i in range(4)]+list(range(0x514,0x574,4)):
   native=struct.unpack_from('<f',after.raw,off)[0];original=o.getf(o.CAR+off);error=abs(native-original);maximum=max(maximum,error);assert error<.01,(model,fixture,hex(off),native,original)
result=dict(passed=True,cases=2000,max_float_error=maximum,reference_image_sha256=sha,scope=__doc__);(a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))
