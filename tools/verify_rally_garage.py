#!/usr/bin/env python3
"""Original 0x31ff4 navigation branch (0x32b41..0x32b86), not rendering/timing.

Sound intercepted. Tests all reachable car/slot/action event combinations.
"""
import argparse,ctypes as C,hashlib,json,subprocess
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP,UC_X86_REG_EIP
from verify_rally_car import Original
class Garage(C.Structure):_fields_=[(n,C.c_int) for n in ['stage','car','slot','action']]
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--image',type=Path,required=True);p.add_argument('--output',type=Path,default=Path('build/verification/rally-garage'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
b=a.image.read_bytes();sha=hashlib.sha256(b).hexdigest();assert sha=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib=a.output.resolve()/'garage.dylib';subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','port/src/screamerrally/sr_menu_state.c','port/src/screamerrally/sr_save_choice.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.rally_garage_event.argtypes=[C.POINTER(Garage),C.c_int,C.c_int,C.c_int]
o=Original(b)
def ignore(u,addr,size,_):
 sp=u.reg_read(UC_X86_REG_ESP);ret=o.geti(sp);u.reg_write(UC_X86_REG_ESP,sp+12);u.reg_write(UC_X86_REG_EIP,ret)
o.u.hook_add(UC_HOOK_CODE,ignore,begin=0xa8b64,end=0xa8b64);cases=0
for mode in [1,2]:
 for fifth in [0,1]:
  for car in range(4+fifth):
   for slot in range(5):
    for stage in range(3):
     if car==4 and stage==1:continue
     if stage==2 and mode==1 and (not slot or car==4):continue
     for action in range(3 if mode==2 and slot and car<4 else 2):
      for event,key in enumerate([4,8,1,2,16,32]):
       for addr,value in [(0x12a388,0),(0x12a44c,car),(0x12a450,fifth),(0x13494c,stage),(0x134954,0 if mode==1 else 2),(0x1347d4,slot),(0x134958,0),(0x13490c,0),(0x13495c,0),(0x134378,key),(o.STACK+0x17c,0),(o.STACK+0x180,action)]:o.i(addr,value)
       o.run(0x32b41,0x32b86)
       expected=3 if o.geti(0x13490c)==0x333dc else 2 if o.geti(0x134958) else 1 if o.geti(0x13490c) else 0
       g=Garage(stage,car,slot,action);actual=l.rally_garage_event(C.byref(g),mode,fifth,event)
       original=[o.geti(v) for v in [0x13494c,0x12a44c,0x1347d4,o.STACK+0x180]]
       assert [g.stage,g.car,g.slot,g.action]==original and actual==expected,(mode,fifth,stage,car,slot,action,event,list(bytes(g)),original,actual,expected)
       cases+=1
result=dict(passed=True,cases=cases,reference_image_sha256=sha,scope=__doc__);(a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))
