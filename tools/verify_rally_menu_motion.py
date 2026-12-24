#!/usr/bin/env python3
"""Original Rally menu layout/camera arithmetic oracle; no visual claim."""
import argparse,ctypes as C,hashlib,json,random,struct,subprocess
from pathlib import Path
from unicorn.x86_const import UC_X86_REG_EBX
from verify_rally_car import Original
class Group(C.Structure):_fields_=[('count',C.c_int),('eye',(C.c_int*3)*15),('target',(C.c_int*3)*15)]
class Layout(C.Structure):_fields_=[('group',Group*3)]
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--image',type=Path,required=True);p.add_argument('--s2-image',type=Path);p.add_argument('--data',type=Path,required=True);p.add_argument('--output',type=Path,default=Path('build/verification/rally-menu-motion'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
lib=a.output.resolve()/'motion.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-fno-fast-math','-Iport/src','port/src/screamerrally/sr_menu_scene.c','-o',str(lib)],check=True)
l=C.CDLL(str(lib));l.rally_menu_layout_read.argtypes=[C.c_void_p,C.c_size_t,C.POINTER(Layout)];l.rally_menu_eye_ease.argtypes=[C.POINTER(C.c_int),C.POINTER(C.c_int),C.c_float];l.rally_menu_look.argtypes=[C.POINTER(C.c_float),C.POINTER(C.c_int),C.POINTER(C.c_int)]
l.rally_menu_rotate.argtypes=[C.POINTER(C.c_int),C.POINTER(C.c_int),C.c_float]
l.rally_menu_lerp.argtypes=[C.POINTER(C.c_int),C.POINTER(C.c_int),C.POINTER(C.c_int),C.c_float]
layouts=[]
for n in range(1,5):
 b=(a.data/f'GEN/P_{n}.MCM').read_bytes();layout=Layout();assert l.rally_menu_layout_read(b,len(b),C.byref(layout));at=0
 for g in layout.group:
  count=struct.unpack_from('<i',b,at)[0];at+=4;assert g.count==count
  for array in [g.eye,g.target]:
   for i in range(count):assert list(array[i])==list(struct.unpack_from('<3i',b,at));at+=12
 assert at==len(b);layouts.append([g.count for g in layout.group])
image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
o=Original(image);rng=random.Random(161119);maximum=0
for case in range(4000):
 eye=(C.c_int*3)(*[rng.randrange(-10000,10000) for k in range(3)]);target=(C.c_int*3)(*[rng.randrange(-10000,10000) for k in range(3)]);out=(C.c_float*3)()
 for k in range(3):o.i(0x1a0000+k*4,target[k]);o.i(0x1b0000+k*4,eye[k])
 o.u.reg_write(UC_X86_REG_EBX,0x1b0000);o.run(0x2ae40,edx=0x1a0000)
 assert l.rally_menu_look(out,target,eye)
 for k in range(3):
  error=abs(out[k]-o.getf(o.CAR+k*4));maximum=max(maximum,error);assert error<.00001,(case,k,out[k],o.getf(o.CAR+k*4),list(eye),list(target))
 coefficient=C.c_float(rng.random()).value
 for k in range(3):o.i(o.CAR+k*4,eye[k])
 o.i(0x12584c,0x1d0000);o.f(0x1d0000+85*4,coefficient);o.u.reg_write(UC_X86_REG_EBX,85);o.run(0x2abfc,edx=0x1a0000)
 assert l.rally_menu_eye_ease(eye,target,coefficient)
 for k in range(3):assert eye[k]==o.geti(o.CAR+k*4),(case,'ease',k,eye[k],o.geti(o.CAR+k*4))
cross={}
if a.s2_image:
 s2_image=a.s2_image.read_bytes()
 assert hashlib.sha256(s2_image).hexdigest()=='cd437a8a46f150ff828561f12815482e652b8afb92524219d82ae6764904415b'
 s2=Original(s2_image)
 cross=dict(rotation_exact=0,maximum_rotation_delta=0,interpolation_exact=0)
for case in range(4000):
 point=(C.c_int*3)(*[rng.randrange(-10000,10000) for k in range(3)]);out=(C.c_int*3)();radians=C.c_float(rng.uniform(-20,20)).value
 o.u.mem_write(0x1a0000,bytes(point));o.f(o.STACK+4,radians);o.run(0x10280,edx=0x1a0000)
 assert l.rally_menu_rotate(out,point,radians)
 assert list(out)==[o.geti(o.CAR+k*4) for k in range(3)],(case,'rotation',list(out),[o.geti(o.CAR+k*4) for k in range(3)])
 if cross:
  s2.u.mem_write(0x1a0000,bytes(point));s2.f(s2.STACK+4,radians);s2.run(0x10388,edx=0x1a0000)
  delta=max(abs(out[k]-s2.geti(s2.CAR+k*4)) for k in range(3))
  assert delta<=1
  cross['rotation_exact']+=delta==0
  cross['maximum_rotation_delta']=max(cross['maximum_rotation_delta'],delta)
 end=(C.c_int*3)(*[rng.randrange(-10000,10000) for k in range(3)]);phase=C.c_float(rng.random()).value
 o.u.mem_write(0x1b0000,bytes(end));o.u.reg_write(UC_X86_REG_EBX,0x1a0000);o.f(o.STACK+4,phase);o.run(0x2add8,edx=0x1b0000)
 assert l.rally_menu_lerp(out,end,point,phase)
 assert list(out)==[o.geti(o.CAR+k*4) for k in range(3)],(case,'transition')
 if cross:
  s2.u.mem_write(0x1b0000,bytes(end));s2.u.reg_write(UC_X86_REG_EBX,0x1a0000);s2.f(s2.STACK+4,phase);s2.run(0x3380f,edx=0x1b0000)
  assert list(out)==[s2.geti(s2.CAR+k*4) for k in range(3)],(case,'S2 interpolation')
  cross['interpolation_exact']+=1
(a.output/'results.json').write_text(json.dumps(dict(passed=True,s2_comparison=cross,camera_cases=4000,rotation_transition_cases=4000,layout_counts=layouts,maximum_angle_error=maximum,reference_image_sha256=digest,scope='camera look/easing, rotation, transition interpolation and supplied MCM layout; not full page flow or rendered menu fidelity'),indent=2)+'\n');print('PASS menu camera/layout',maximum,layouts)
