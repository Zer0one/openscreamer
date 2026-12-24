#!/usr/bin/env python3
"""All supplied PTH/DTR ambient anchors and original @ activation branch.

Initializer 0x28ce4 and dispatcher 0x24e38 execute; sound calls intercepted.
The original single-character PTH selector can assign several headers to the same slot.
No moving-mesh entries occur in these seven catalogues.
"""
import argparse,ctypes as C,hashlib,json,random,struct,subprocess,re
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP,UC_X86_REG_EIP
from verify_rally_car import Original
class Source(C.Structure):_fields_=[('position',C.c_int*3)]+[(n,C.c_int) for n in ['sample','lap','active']]
class Ambient(C.Structure):_fields_=[('count',C.c_int),('source',Source*40)]
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--image',type=Path,required=True);p.add_argument('--data',type=Path,required=True);p.add_argument('--output',type=Path,default=Path('build/verification/rally-ambient'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
b=a.image.read_bytes();sha=hashlib.sha256(b).hexdigest();assert sha=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib=a.output.resolve()/'ambient.dylib';subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','port/src/screamerrally/sr_sim_car.c','port/src/screamerrally/sr_sound_ambient.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.rally_ambient_read.argtypes=[C.POINTER(Ambient),C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t];l.rally_ambient_step.argtypes=[C.POINTER(Ambient),C.POINTER(C.c_int),C.c_int,C.c_int]
o=Original(b)
def ignore(u,addr,size,_):
 sp=u.reg_read(UC_X86_REG_ESP);ret=o.geti(sp);u.reg_write(UC_X86_REG_ESP,sp+4+(8 if addr==0xa8b64 else 0));u.reg_write(UC_X86_REG_EIP,ret)
for addr in [0xa8b64,0xa8fa8,0xa9278]:o.u.hook_add(UC_HOOK_CODE,ignore,begin=addr,end=addr)
o.i(0x132914,2);o.i(0x119060,0x11906c);o.i(0x1207f0,0);r=random.Random(24_038);cases=[]
for track in range(1,8):
 dtr=(a.data/f'MAP{track}/MAP{track}DAT.DTR').read_bytes();pth=(a.data/f'MAP{track}/MAP{track}.PTH').read_bytes();s=Ambient();assert l.rally_ambient_read(C.byref(s),dtr,len(dtr),pth,len(pth)),track
 rows=[v.split() for v in dtr.decode().split('ANIMATIONS',1)[1].split('END_LIST',1)[0].splitlines() if v.strip() and not v.lstrip().startswith('*')];assert len(rows)==s.count
 anchors={};at=4
 o.u.mem_write(0x118d18,bytes(40*12))
 # Real DOSBox-X read at a null channel plus 12; converts to integer zero.
 o.u.mem_write(12,bytes.fromhex('0e007000'))
 for i in range(struct.unpack_from('<I',pth)[0]):
  head=pth[at:at+100];at+=100;name=head[8:].split(b'\0')[0].decode();id=int(name[3])-1;anchors[id]=[]
  for channel in range(3):
   n=struct.unpack_from('<I',pth,at+28)[0];at+=48;value=struct.unpack_from('<f',pth,at+12)[0];anchors[id].append(int(value));ptr=0x1a0000+id*256+channel*64;o.i(0x118d18+id*12+channel*4,ptr);o.f(ptr+12,value);at+=44*n
 o.u.mem_write(0x128458,bytes(40*0x4c));o.i(0x128454,s.count);o.i(0x128450,s.count)
 for i,row in enumerate(rows):
  base=0x128458+i*0x4c;o.u.mem_write(base,b'@folla\0');id=int(row[5][1:]);o.i(base+0x1c,id);o.i(base+0x20,int(row[6][1:]));o.i(base+0x24,int(row[7][1:],16));coords=anchors.get(id,(0,0,0));expected=[coords[0],coords[2],coords[1]];assert list(s.source[i].position)==expected and s.source[i].sample==int(row[7][1:],16)
 o.run(0x28ce4,edx=0)
 for i in range(s.count):assert list(s.source[i].position)==[o.geti(0x128458+i*76+0x30+k*4) for k in range(3)]
 for fixture in range(1000):
  ref=s.source[fixture%s.count];position=(C.c_int*3)(ref.position[0]+r.randrange(-80000,80000),0,ref.position[2]+r.randrange(-80000,80000));lap=r.randrange(-1,5)
  for k in range(3):o.i(0x119544+k*4,position[k])
  o.i(0x119514,lap);o.run(0x24e38);assert l.rally_ambient_step(C.byref(s),position,lap,2)
  for i in range(s.count):assert s.source[i].active==o.geti(0x128458+i*76+0x48),(track,fixture,i)
 cases.append(dict(track=track,sources=s.count,fixtures=1000))
result=dict(passed=True,cases=cases,total_activation_fixtures=7000,reference_image_sha256=sha,scope=__doc__);(a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))
