#!/usr/bin/env python3
"""Execute original 0x2dc44 letter/trophy animation; draw-context lookup intercepted."""
import argparse,ctypes as C,hashlib,json,random,struct,subprocess
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP,UC_X86_REG_EIP,UC_X86_REG_EAX,UC_X86_REG_EBX
from verify_rally_car import Original
class Token(C.Structure):
 _fields_=[(n,C.c_float*3) for n in ['position','target','angle','turn','velocity']]+[(n,C.c_float) for n in ['delay','phase']]+[(n,C.c_int) for n in ['selected','kind','flying']]
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--image',type=Path,required=True);p.add_argument('--output',type=Path,default=Path('build/verification/rally-menu-tokens'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
b=a.image.read_bytes();sha=hashlib.sha256(b).hexdigest();assert sha=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib=a.output.resolve()/'tokens.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src','port/src/screamerrally/sr_menu_scene.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.rally_menu_token_step.argtypes=[C.POINTER(Token),C.c_float,C.c_float]
o=Original(b)
def ignore(u,addr,size,_):
 sp=u.reg_read(UC_X86_REG_ESP);ret=o.geti(sp);u.reg_write(UC_X86_REG_ESP,sp+4);u.reg_write(UC_X86_REG_EIP,ret)
o.u.hook_add(UC_HOOK_CODE,ignore,begin=0x3f380,end=0x3f380);o.i(0x11f148,0x1b0000);o.i(0x12584c,0x1a0000)
r=random.Random(220044);maximum=0
for case in range(5000):
 t=Token();raw=bytearray(96)
 for j,name in enumerate(['position','target','angle','turn','velocity']):
  for k in range(3):getattr(t,name)[k]=r.uniform(-6000,6000);struct.pack_into('<f',raw,12+12*j+4*k,getattr(t,name)[k])
 t.delay=r.uniform(-.2,.1);t.phase=r.random();t.selected=r.randrange(2);t.kind=r.choice([-2,-1,0,1]);t.flying=r.randrange(2)
 for off,name,fmt in [(72,'delay','f'),(76,'phase','f'),(80,'selected','i'),(84,'kind','i'),(92,'flying','i')]:struct.pack_into('<'+fmt,raw,off,getattr(t,name))
 step=C.c_float(r.uniform(.005,.1)).value;ease=C.c_float(r.random()).value;o.u.mem_write(o.CAR,bytes(raw));o.f(0x135d10,step);o.f(0x1a0000+0x160,ease);o.run(0x2dc44);assert l.rally_menu_token_step(C.byref(t),step,ease)
 for j,name in enumerate(['position','target','angle','turn','velocity']):
  for k in range(3):
   original=o.getf(o.CAR+12+12*j+4*k);native=getattr(t,name)[k];error=abs(native-original);maximum=max(maximum,error);assert error<.002,(case,name,k,native,original)
 for off,name in [(72,'delay'),(76,'phase')]:assert abs(getattr(t,name)-o.getf(o.CAR+off))<1e-6
# Execute the original exit branch, including Watcom's RNG. Only the
# thread-local seed lookup is supplied; the RNG itself executes unchanged.
def seed_lookup(u,addr,size,_):
 u.reg_write(UC_X86_REG_EAX,0x1c0000);sp=u.reg_read(UC_X86_REG_ESP);ret=o.geti(sp);u.reg_write(UC_X86_REG_ESP,sp+4);u.reg_write(UC_X86_REG_EIP,ret)
o.u.hook_add(UC_HOOK_CODE,seed_lookup,begin=0xadcea,end=0xadcea)
l.rally_menu_keyboard_release.argtypes=[C.POINTER(Token),C.POINTER(C.c_uint)]
for case in range(1000):
 tokens=(Token*31)();seed=C.c_uint(r.getrandbits(32));o.i(0x1c0000,seed.value if seed.value<2**31 else seed.value-2**32)
 for i in range(28):tokens[i].target[0]=r.uniform(-500,500);o.f(0x1330fc+i*96+24,tokens[i].target[0])
 o.u.reg_write(UC_X86_REG_EBX,0);o.run(0x352f4,0x3538f);assert l.rally_menu_keyboard_release(tokens,C.byref(seed))
 for i in range(28):
  assert tokens[i].flying==o.geti(0x1330fc+i*96+92)
  for k in range(3):assert tokens[i].velocity[k]==o.getf(0x1330fc+i*96+60+k*4),(case,i,k)
 assert seed.value==o.geti(0x1c0000)&0xffffffff
result=dict(passed=True,cases=5000,release_cases=1000,max_float_error=maximum,reference_image_sha256=sha,scope=__doc__);(a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))
