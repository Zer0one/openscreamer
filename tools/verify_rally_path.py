#!/usr/bin/env python3
"""Original Rally spline sampling comparison. Developer x86 oracle only."""
import argparse,ctypes as C,hashlib,json,subprocess,struct
from pathlib import Path
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_ESP,UC_X86_REG_FPCW
from verify_rally_car import Original
class View(C.Structure):_fields_=[('bytes',C.c_void_p),('size',C.c_size_t),('count',C.c_int)]
a=argparse.ArgumentParser(description=__doc__);a.add_argument('--image',type=Path,required=True);a.add_argument('--data',type=Path,required=True);a.add_argument('--s2-image',type=Path);a.add_argument('--output',type=Path,default=Path('build/verification/rally-path'));a=a.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib=a.output.resolve()/'path.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src','port/src/screamerrally/sr_world_path.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.rally_path_read.argtypes=[C.c_void_p,C.c_size_t,C.POINTER(View)];l.rally_path_sample.argtypes=[C.POINTER(View),C.c_int,C.c_int,C.c_float,C.POINTER(C.c_float)]
s2=None
if a.s2_image:
 raw=a.s2_image.read_bytes();s2sha=hashlib.sha256(raw).hexdigest();assert s2sha=='cd437a8a46f150ff828561f12815482e652b8afb92524219d82ae6764904415b';s2=Original(raw)
maximum_s2=0
for_s2_entry=0x1099a
o=Original(image);count=0;maximum=0.;nonbit=0
for track in range(1,8):
 for kind in ['OPP','DIR','OST']:
  file=a.data/f'MAP{track}/MAP{track}{kind}.SPL'
  if not file.exists():
   assert kind=='OST',(track,kind)
   continue
  b=file.read_bytes();buf=C.create_string_buffer(b);v=View();assert l.rally_path_read(buf,len(b),C.byref(v)),(track,kind)
  o.i(0x1a0000,0x1b0000);o.u.mem_write(0x1b0000,b[8:]);state=0x1c0000
  if s2:s2.i(0x1a0000,0x1b0000);s2.u.mem_write(0x1b0000,b[8:])
  for node in range(v.count):
   for half in [0,1]:
    for share in [0.,.13,.5,.91,1.]:
     out=(C.c_float*3)();assert l.rally_path_sample(C.byref(v),node,half,share,out)
     o.u.mem_write(state,bytes(0x78));o.i(state+4,node);o.i(state+12,half);o.f(state+8,share);o.i(o.STACK,o.RET);o.u.reg_write(UC_X86_REG_ESP,o.STACK);o.u.reg_write(UC_X86_REG_EAX,0x1a0000);o.u.reg_write(UC_X86_REG_EDX,state);o.u.reg_write(UC_X86_REG_FPCW,0x127f);o.u.emu_start(0x10880,o.RET,count=10000)
     if s2:
      s2.u.mem_write(state,bytes(0x78));s2.i(state+4,node);s2.i(state+12,half);s2.f(state+8,share);s2.i(s2.STACK,s2.RET);s2.u.reg_write(UC_X86_REG_ESP,s2.STACK);s2.u.reg_write(UC_X86_REG_EAX,0x1a0000);s2.u.reg_write(UC_X86_REG_EDX,state);s2.u.reg_write(UC_X86_REG_FPCW,0x127f);s2.u.emu_start(for_s2_entry,s2.RET,count=10000)
      other=[s2.getf(state+0x60+4*k) for k in range(3)];err=max(abs(other[k]-o.getf(state+0x60+4*k)) for k in range(3));maximum_s2=max(maximum_s2,err);assert err<=.032,(track,kind,node,half,share,'S2/Rally',other)
     reference=[o.getf(state+0x60+4*k) for k in range(3)];error=max(abs(out[k]-reference[k]) for k in range(3));maximum=max(maximum,error);nonbit+=int(list(out)!=reference);assert error<=.032,(track,kind,node,half,share,list(out),reference);count+=1
print('PASS',count,'samples; maximum coordinate error',maximum)
(a.output/'results.json').write_text(json.dumps({'passed':True,'samples':count,'max_coordinate_error':maximum,'non_bit_matches':nonbit,'tolerance':.032,'reference_image_sha256':digest,'s2_original_samples':count if s2 else 0,'max_s2_rally_error':maximum_s2,'s2_image_sha256':s2sha if s2 else None,'scope':'supplied OPP/DIR/available OST splines, point sampling only; no tracking, AI or full race'},indent=2)+'\n')
