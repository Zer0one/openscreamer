#!/usr/bin/env python3
"""Original Rally spline sampling comparison. Developer x86 oracle only."""
import argparse,ctypes as C,hashlib,json,subprocess,struct
from pathlib import Path
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_ESP,UC_X86_REG_FPCW
from verify_rally_car import Original
class View(C.Structure):_fields_=[('bytes',C.c_void_p),('size',C.c_size_t),('count',C.c_int)]
a=argparse.ArgumentParser(description=__doc__);a.add_argument('--image',type=Path,required=True);a.add_argument('--data',type=Path,required=True);a.add_argument('--output',type=Path,default=Path('build/verification/rally-path-advance'));a=a.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib=a.output.resolve()/'path.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src','port/src/screamerrally/sr_world_path.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.rally_path_read.argtypes=[C.c_void_p,C.c_size_t,C.POINTER(View)];l.rally_path_sample.argtypes=[C.POINTER(View),C.c_int,C.c_int,C.c_float,C.POINTER(C.c_float)]
class Cursor(C.Structure):_fields_=[('progress',C.c_float),('laps',C.c_int),('node',C.c_int),('half',C.c_int),('share',C.c_float),('lateral',C.c_float),('point',C.c_int*3),('lap_delta',C.c_int)]
l.rally_path_forward.argtypes=[C.POINTER(View),C.POINTER(Cursor),C.c_float]
l.rally_path_heading.argtypes=[C.POINTER(View),C.POINTER(Cursor),C.POINTER(C.c_float)]
max_heading=0
o=Original(image);count=0;maximum=0.;points=0
for track in range(1,8):
 b=(a.data/f'MAP{track}/MAP{track}OPP.SPL').read_bytes();buf=C.create_string_buffer(b);v=View();assert l.rally_path_read(buf,len(b),C.byref(v));o.i(0x1a0000,0x1b0000);o.i(0x1a001c,v.count);o.u.mem_write(0x1b0000,b[8:]);state=0x1c0000
 for node in range(v.count):
  for half in [0,1]:
   for distance in [100.,5000.,22100.]:
    share=C.c_float(.37).value;p=(C.c_float*3)();assert l.rally_path_sample(C.byref(v),node,half,share,p)
    c=Cursor();c.node=node;c.half=half;c.share=share;c.point[:]=[int(p[0]),int(p[2]),int(p[1])];assert l.rally_path_forward(C.byref(v),C.byref(c),distance)
    o.u.mem_write(state,bytes(0x78));o.i(state+4,node);o.i(state+12,half);o.f(state+8,share)
    for k,off in [(0,0x10),(2,0x14),(1,0x18)]:o.i(state+off,int(p[k]))
    def run(addr,argument=None):
     o.i(o.STACK,o.RET)
     if argument is not None:o.f(o.STACK+4,argument)
     o.u.reg_write(UC_X86_REG_ESP,o.STACK);o.u.reg_write(UC_X86_REG_EAX,0x1a0000);o.u.reg_write(UC_X86_REG_EDX,state);o.u.reg_write(UC_X86_REG_FPCW,0x127f);o.u.emu_start(addr,o.RET,count=100000)
    run(0x10880);run(0x25380,distance)
    assert c.node==o.geti(state+4) and c.half==o.geti(state+12),(track,node,half,distance,'node',c.node,o.geti(state+4))
    err=abs(c.share-o.getf(state+8));maximum=max(maximum,err);assert err<.00002,(track,node,half,distance,'share',c.share,o.getf(state+8))
    for k,off in enumerate([0x10,0x14,0x18]):
     err=abs(c.point[k]-o.geti(state+off));points=max(points,err);assert err<=1,(track,node,half,distance,'point',k,c.point[k],o.geti(state+off))
    heading=C.c_float();assert l.rally_path_heading(C.byref(v),C.byref(c),C.byref(heading))
    reference=o.getf(state+0x34);error=abs(heading.value-reference);error=min(error,abs(error-6.28318548));max_heading=max(max_heading,error)
    assert error<.005,(track,node,half,distance,'heading',heading.value,reference,error)
    count+=1
 print('PASS advance track',track,flush=True)
(a.output/'advance.json').write_text(json.dumps({'passed':True,'cases':count,'max_share_error':maximum,'max_point_error':points,'max_heading_error':max_heading,'reference_image_sha256':digest},indent=2)+'\n');print('PASS',count,maximum,points)
