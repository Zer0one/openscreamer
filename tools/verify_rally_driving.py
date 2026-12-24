#!/usr/bin/env python3
# Original x86 runs independently across each complete 300-step trajectory.
import ctypes as C,struct,sys,random,json,argparse,subprocess,hashlib
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from verify_rally_car import Original
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import *
from capstone import Cs,CS_ARCH_X86,CS_MODE_32
ap=argparse.ArgumentParser(description='Continuous native/original Rally numerical comparison; controlled terrain, no menu or lap services.')
ap.add_argument('--image',type=Path,required=True);ap.add_argument('--data',type=Path,required=True);ap.add_argument('--output',type=Path,default=Path('build/verification/rally-integrated'))
a=ap.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
r=Original(image);md=Cs(CS_ARCH_X86,CS_MODE_32);root=Path(__file__).resolve().parents[1]
library=a.output.resolve()/'bridge.dylib'
subprocess.run(['cc','-I'+str(root/'port/src'),'-shared','-dynamiclib','-O2','-ffp-contract=off','-I'+str(root/'port/src'),str(root/'port/src/screamerrally/sr_sim_car.c'),str(root/'port/src/screamerrally/sr_sim_drive.c'),str(root/'port/tests/rally_reference_bridge.c'),'-o',str(library)],check=True)
l=C.CDLL(str(library));l.create.argtypes=[C.c_char_p,C.c_size_t,C.c_char_p,C.c_size_t,C.c_char_p,C.c_size_t,C.c_int];l.create.restype=C.c_void_p;l.tick.argtypes=[C.c_void_p,C.c_int,C.c_int,C.c_float];l.export_record.argtypes=[C.c_void_p,C.c_void_p];l.export_roads.argtypes=[C.c_void_p,C.c_void_p];l.release.argtypes=[C.c_void_p];l.rally_easing_coefficients.argtypes=[C.c_int,C.POINTER(C.c_float)]

data=a.data;c=(data/'GAME/CARS.DTR').read_bytes();t=(data/'MAP1/MAP1DAT.DTR').read_bytes();m=(data/'CARS101/AUTO1.3DX').read_bytes()
ignored=[0x1cd84,0x23378,0xa8b64,0xa8d00,0xa8f28,0xa8fa8,0x146f8]
pops={addr:next((int(i.op_str,0) if i.op_str else 0 for i in md.disasm(image[addr:addr+8192],addr) if i.mnemonic=='ret')) for addr in ignored}
wall=0
def hook(u,addr,size,_):
 if addr not in ignored and addr not in [0x21b00,0x22bfc]:return
 eax=None
 if addr==0x21b00:
  x=r.geti(0x11e4f4);eax=not wall or abs(x)<2500
  r.i(0x3fe6c,0);r.i(0x3fec0,3)
  for j,v in enumerate([0,16384,0]):r.i(0x3fe74+4*j,v)
 elif addr==0x22bfc:
  walls=u.reg_read(UC_X86_REG_EAX);x=r.geti(0x11e4f4);z=r.geti(0x11e4fc);eax=1
  if walls:
   ptr=0x1b0000;r.f(ptr,0 if x>0 else 3.14159274);r.i(ptr+4,2500 if x>0 else -2500);r.i(ptr+8,z);r.i(0x11e500,ptr)
  else:r.f(0x11e504,0)
 sp=u.reg_read(UC_X86_REG_ESP);ret=struct.unpack('<I',u.mem_read(sp,4))[0];u.reg_write(UC_X86_REG_ESP,sp+4+pops.get(addr,0));u.reg_write(UC_X86_REG_EIP,ret)
 if eax is not None:u.reg_write(UC_X86_REG_EAX,int(eax))
for addr in [*ignored,0x21b00,0x22bfc]:r.u.hook_add(UC_HOOK_CODE,hook,begin=addr,end=addr)
results=[]
for plan in ['straight','turn','brake','walls']:
 wall=int(plan=='walls');state=l.create(c,len(c),t,len(t),m,len(m),wall);assert state
 buf=C.create_string_buffer(0xcc8);roads=C.create_string_buffer(64*36);l.export_record(state,buf);l.export_roads(state,roads)
 r.u.mem_write(r.CAR,buf.raw);r.u.mem_write(0x11e514,roads.raw);r.i(0x1207d0,32);r.i(0x12584c,0x1a0000);r.f(0x112b84,.8);r.i(0x132a6c,1);r.i(0x132a64,2);r.f(0x11e3fc+8,1)
 r.run(0x25fca,0x2603c,max_instructions=3000000)
 for row in range(50):
  coefficients=(C.c_float*100)();assert l.rally_easing_coefficients(row,coefficients)
  assert bytes(coefficients)==bytes(r.u.mem_read(0x120a2c+row*400,400)),('easing',row)
 metrics={'plan':plan,'frames':300,'max_position_units':0,'max_speed_kmh':0.,'max_rpm':0.,'max_heading_rad':0.}
 r.u.mem_write(0x1a0000,bytes(r.u.mem_read(0x120a2c+25*400,800)))
 r.f(0x135d10,.04);r.f(0x135d14,.04)
 for j in range(300):
  accel=not(plan=='brake' and j>150);brake=int(not accel);steer=1. if plan in ['turn','walls'] and j>120 else 0.
  r.u.mem_write(r.KEYS,bytes(0xc0));r.i(r.KEYS+0x40,1);r.i(r.KEYS+0x14,1);r.i(r.KEYS+0x30,1);r.i(r.KEYS+0xa8,1023*accel);r.i(r.KEYS+0xac,1023*brake);r.i(r.KEYS+0xb0,1023 if steer>0 else 0)
  for addr in [0x19630,0x15748,0x19b68,0x15628]:r.run(addr)
  assert l.tick(state,accel,brake,steer),(plan,j,'native step rejected')
  l.export_record(state,buf)
  # First establish state agreement; diagnostic report pinpoints the earliest
  # differing numeric stage without disguising a failed full-frame comparison.
  for off in [0x4d8,0x4dc,0x4e0]:
   x=struct.unpack_from('<i',buf,off)[0];y=r.geti(r.CAR+off)
   metrics['max_position_units']=max(metrics['max_position_units'],abs(x-y))
   if abs(x-y)>5:raise AssertionError((plan,j,hex(off),x,y))
  for off in [0x500,0xc7c,0x4e8]:
   x=struct.unpack_from('<f',buf,off)[0];y=r.getf(r.CAR+off)
   metric={0x500:'max_speed_kmh',0xc7c:'max_rpm',0x4e8:'max_heading_rad'}[off];metrics[metric]=max(metrics[metric],abs(x-y))
   if abs(x-y)>(10 if off==0xc7c else .1):raise AssertionError((plan,j,hex(off),x,y))
 results.append(metrics);print(plan,'PASS 300 frames',metrics,flush=True)
 l.release(state)

result={'passed':True,'frames':1200,'easing_coefficients_bit_exact':5000,'plans':results,'reference_image_sha256':digest,'recorded_boundaries':'19630 tyres/angles;15748 walls/ground;19b68 integration;15628 controls','terrain':'flat and bounded fixture','excluded_services':['route/lap tracking','audio','particles','opponents'],'gameplay_tested':False}
(a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n')
