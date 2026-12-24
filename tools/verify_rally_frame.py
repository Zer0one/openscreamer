#!/usr/bin/env python3
"""Coupled original Rally frame: all physical cars, sweep/retry/separation/controls.

Original 0x23d34 executes; prescribed clock/rank, flat world, no route/lap,
audio or graphical side effects. Never treat these fixtures as full-race parity.
"""
import argparse,ctypes as C,hashlib,json,random,struct,subprocess,math
from pathlib import Path
from capstone import Cs,CS_ARCH_X86,CS_MODE_32
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import *
from verify_rally_car import Original
class Event(C.Structure):
 _fields_=[('fraction',C.c_float),('edge_share',C.c_float),('point',C.c_float*3),('velocity',C.c_float*3),('impulse',C.c_float)]+[(n,C.c_int) for n in ['a','b','corner','edge']]+[('affected',C.c_uint),('sample',C.c_int)]
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--image',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--output',type=Path,default=Path('build/verification/rally-coupled-frame'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib=a.output.resolve()/'frame.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-fno-fast-math','-Iport/src','-Iport/tests','port/src/screamerrally/sr_sim_car.c','port/src/screamerrally/sr_sim_drive.c','port/src/screamerrally/sr_sim_collision.c','port/src/screamerrally/sr_sim_frame.c','port/tests/rally_frame_bridge.c','-o',str(lib)],check=True)
l=C.CDLL(str(lib));l.create.argtypes=[C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,C.c_int];l.create.restype=C.c_void_p;l.export_roads.argtypes=[C.c_void_p,C.c_void_p];l.frame_fixture.argtypes=[C.c_void_p,C.POINTER(C.c_float),C.c_int,C.c_void_p,C.c_void_p,C.POINTER(Event)]
args=[]
for name in ['GAME/CARS.DTR','MAP1/MAP1DAT.DTR','CARS101/AUTO1.3DX']:
 b=(a.data/name).read_bytes();args.extend([b,len(b)])
state=l.create(*args,0);assert state;o=Original(image);roads=C.create_string_buffer(64*36);l.export_roads(state,roads);o.u.mem_write(0x11e514,roads.raw)
md=Cs(CS_ARCH_X86,CS_MODE_32)
ignored=[0x3dc48,0x3e5b3,0x25764,0x1575c,0x157c4,0x1cd84,0x23378,0xa8b64,0xa8d00,0xa8f28,0xa8fa8,0x146f8]
pops={addr:next((int(i.op_str,0) if i.op_str else 0 for i in md.disasm(image[addr:addr+8192],addr) if i.mnemonic=='ret')) for addr in ignored}
calls=[];fraction=[2.]
def hook(u,addr,size,_):
 if addr in [0x19630,0x15748,0x19b68,0x1f484,0x1e5d8,0x15628]:calls.append((hex(addr),u.reg_read(UC_X86_REG_EAX)))
 if addr==0x23ee1:fraction[0]=o.getf(u.reg_read(UC_X86_REG_ESP)+4)
 if addr not in ignored and addr not in [0x21b00,0x22bfc]:return
 eax=None
 if addr==0x21b00:
  eax=1;o.i(0x3fe6c,0);o.i(0x3fec0,3)
  for j,v in enumerate([0,16384,0]):o.i(0x3fe74+4*j,v)
 elif addr==0x22bfc:o.f(0x11e504,0);eax=1
 sp=u.reg_read(UC_X86_REG_ESP);ret=struct.unpack('<I',u.mem_read(sp,4))[0];u.reg_write(UC_X86_REG_ESP,sp+4+pops.get(addr,0));u.reg_write(UC_X86_REG_EIP,ret)
 if eax is not None:u.reg_write(UC_X86_REG_EAX,eax)
for addr in set(ignored+[0x21b00,0x22bfc,0x19630,0x15748,0x19b68,0x1f484,0x1e5d8,0x15628,0x23ee1]):o.u.hook_add(UC_HOOK_CODE,hook,begin=addr,end=addr)
o.run(0x25fca,0x2603c,max_instructions=3000000)
for addr,value in [(0x1207d0,32),(0x132a6c,1),(0x132a64,2),(0x132a28,0),(0x132a20,0),(0x1207f0,-1),(0x132a2c,0)]:o.i(addr,value)
o.f(0x112b84,.8);o.f(0x11e3fc+8,.05)
rng=random.Random(230034);maximum={};hits=0;retry=0
for case in range(600):
 count=case%5+2;values=(C.c_float*(count*8))()
 for i in range(count):
  speed=rng.uniform(5,100);heading=rng.uniform(-.3,.3)
  values[i*8:i*8+8]=[rng.uniform(-1800,1800),rng.uniform(-3500,3500),heading,speed,rng.uniform(-1500,1500),rng.uniform(-10000,5000),1,0]
 before=C.create_string_buffer(count*0xcc8);after=C.create_string_buffer(count*0xcc8);event=Event();assert l.frame_fixture(state,values,count,before,after,C.byref(event))
 o.u.mem_write(0x11906c,before.raw[:count*0xcc8]);o.i(0x132908,count);o.f(0x135d10,.04);o.f(0x135d14,.04);o.f(0x135d1c,7);o.i(0x400de,700);o.i(0x12584c,0x120a2c+25*400)
 for i in range(count):
  key=0x190000+i*0xc0;o.u.mem_write(key,bytes(0xc0));o.i(key+0x40,1);o.i(key+0x14,1);o.i(key+0x30,1);o.i(key+0xa8,1023)
 calls.clear();o.run(0x23d34,max_instructions=5000000)
 hits+=event.affected!=0;retry+=o.geti(0x11e4d0)!=0
 for i in range(count):
  for off in [0x4d8,0x4dc,0x4e0]:
   actual=struct.unpack_from('<i',after.raw,i*0xcc8+off)[0];original=o.geti(0x11906c+i*0xcc8+off);error=abs(actual-original);maximum[hex(off)]=max(maximum.get(hex(off),0),error)
   assert error<=5,(case,i,hex(off),actual,original,event.fraction,calls)
  residual=.04*(1-event.fraction) if event.affected&(1<<i) and .04*(1-event.fraction)>.005 else .04
  # Integer truncation after a swept hit can move the previous body origin
  # by one unit when the gate differs by a few ULP. Bound speed by the actual
  # displacement-vector difference, using the reverse triangle inequality.
  displacement=[]
  for k in range(3):
   now=struct.unpack_from('<i',after.raw,i*0xcc8+0x4d8+4*k)[0];was=struct.unpack_from('<i',after.raw,i*0xcc8+0x734+4*k)[0]
   orig_now=o.geti(0x11906c+i*0xcc8+0x4d8+4*k);orig_was=o.geti(0x11906c+i*0xcc8+0x734+4*k)
   assert abs(was-orig_was)<=1,(case,i,'previous origin',k,was,orig_was)
   displacement.append((now-was)-(orig_now-orig_was))
  original_residual=.04*(1-fraction[0]) if event.affected&(1<<i) and .04*(1-fraction[0])>.005 else .04
  # Also account for the measured gate-ULP change in the remaining step.
  distance=math.sqrt(sum((o.geti(0x11906c+i*0xcc8+0x4d8+4*k)-o.geti(0x11906c+i*0xcc8+0x734+4*k))**2 for k in range(3)))
  quantization=.00005+.009*math.sqrt(sum(v*v for v in displacement))/residual+.009*distance*abs(1/residual-1/original_residual)
  for off,tol in [(0x500,quantization),(0xc7c,10),(0x4e8,.01),(8,.01)]:
   actual=struct.unpack_from('<f',after.raw,i*0xcc8+off)[0];original=o.getf(0x11906c+i*0xcc8+off);error=abs(actual-original);maximum[hex(off)]=max(maximum.get(hex(off),0),error)
   assert error<=tol,(case,i,hex(off),actual,original,tol,event.fraction,fraction[0],calls)

result=dict(passed=True,cases=600,hits=hits,original_retry_frames=retry,max_errors=maximum,reference_image_sha256=digest,scope=__doc__.strip());(a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))
