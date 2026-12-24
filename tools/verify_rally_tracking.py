#!/usr/bin/env python3
"""Original Rally path tracking oracle; lap/split services intercepted and tested separately.

The cursor starts on the right half and up to four halves away, so that the
original also steps along the course. Every value must match exactly."""
import argparse,ctypes as C,hashlib,json,subprocess,random,struct
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP,UC_X86_REG_EIP
from verify_rally_car import Original
class View(C.Structure):_fields_=[('bytes',C.c_void_p),('size',C.c_size_t),('count',C.c_int)]
class Cursor(C.Structure):_fields_=[('progress',C.c_float),('laps',C.c_int),('node',C.c_int),('half',C.c_int),('share',C.c_float),('lateral',C.c_float),('point',C.c_int*3),('lap_delta',C.c_int)]
a=argparse.ArgumentParser(description=__doc__);a.add_argument('--image',type=Path,required=True);a.add_argument('--data',type=Path,required=True);a.add_argument('--output',type=Path,default=Path('build/verification/rally-tracking'));a=a.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
image=a.image.read_bytes();assert hashlib.sha256(image).hexdigest()=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib=a.output.resolve()/'tracking.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src','port/src/screamerrally/sr_world_path.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.rally_path_read.argtypes=[C.c_void_p,C.c_size_t,C.POINTER(View)];l.rally_path_sample.argtypes=[C.POINTER(View),C.c_int,C.c_int,C.c_float,C.POINTER(C.c_float)];l.rally_path_track.argtypes=[C.POINTER(View),C.POINTER(Cursor),C.POINTER(C.c_float),C.c_float]
o=Original(image);rng=random.Random(301116);count=0;errors={'progress':0.,'share':0.,'lateral':0.,'point':0}
def skip(u,addr,size,_):
 sp=u.reg_read(UC_X86_REG_ESP);ret=struct.unpack('<I',u.mem_read(sp,4))[0];u.reg_write(UC_X86_REG_ESP,sp+4);u.reg_write(UC_X86_REG_EIP,ret)
for addr in [0x1c97c,0x1cb64]:o.u.hook_add(UC_HOOK_CODE,skip,begin=addr,end=addr)
for track in range(1,8):
 for kind in ['OPP','DIR']:
  b=(a.data/f'MAP{track}/MAP{track}{kind}.SPL').read_bytes();buf=C.create_string_buffer(b);v=View();assert l.rally_path_read(buf,len(b),C.byref(v));o.i(0x128a4c,0x1a0000);o.i(0x1a0000,0x1b0000);o.i(0x1a001c,v.count);o.u.mem_write(0x1b0000,b[8:])
  for node in range(v.count):
   for half in [0,1]:
    out=(C.c_float*3)();assert l.rally_path_sample(C.byref(v),node,half,.37,out)
    for offset,behind in [(-500,0),(0,0),(500,0),(0,.5),(0,1),(-500,1.5),(500,2),(0,-1),(-500,-1.5)]:
     p=(C.c_float*3)(int(out[0])+offset,int(out[2]),int(out[1])-offset);lap=rng.randrange(4);c=Cursor();c.progress=lap*v.count+max(0,min(v.count-.5,node+half*.5-behind));c.laps=lap;c.point[1]=3210
     o.u.mem_write(o.CAR,bytes(0xcc8));o.i(o.CAR+0xd8,c.point[1]);o.i(o.CAR+0x4a8,lap);o.f(o.CAR+0x4b8,c.progress)
     for k in range(3):o.i(o.CAR+0x4d8+4*k,int(p[k]))
     heading=C.c_float(.7);o.f(o.CAR+0x4c4,heading.value)
     # The third share of the first forward step is an uninitialised word of this frame.
     o.f(((o.STACK-24-0x25c)&~7)+0x174,0)
     assert l.rally_path_track(C.byref(v),C.byref(c),p,heading);o.run(0x146f8,max_instructions=1000000)
     assert c.node==o.geti(o.CAR+0xc8) and c.half==o.geti(o.CAR+0xd0),(track,node,half,offset,'node',c.node,o.geti(o.CAR+0xc8))
     for name,addr in [('progress',0x4b8),('share',0xcc),('lateral',0x4c0)]:
      err=abs(getattr(c,name)-o.getf(o.CAR+addr));errors[name]=max(errors[name],err);assert err==0,(track,node,half,offset,name,getattr(c,name),o.getf(o.CAR+addr))
     for k,addr in enumerate([0xd4,0xd8,0xdc]):
      err=abs(c.point[k]-o.geti(o.CAR+addr));errors['point']=max(errors['point'],err);assert err==0,(track,node,half,offset,'point',k,c.point[k],o.geti(o.CAR+addr))
     count+=1
 print('PASS track',track,flush=True)
(a.output/'results.json').write_text(json.dumps({'passed':True,'cases':count,'max_errors':errors,'excluded':['lap/split side effects','scene query fidelity']},indent=2)+'\n');print('PASS',count,errors)
