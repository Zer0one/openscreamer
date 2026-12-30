#!/usr/bin/env python3
"""Replay actual live AI service inputs through original Rally 0x16434.
Original look-ahead distance and easing selection are checked; target/path-world
answers are prescribed from the live service and separately verified by path
oracles. This is a scoped policy comparison, not an original whole-race run.
"""
import argparse,ctypes as C,hashlib,json,struct,subprocess
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EIP,UC_X86_REG_ESP
from verify_rally_car import Original
class Input(C.Structure):_fields_=[('target',C.c_float*3)]+[(n,C.c_float) for n in ['route_heading','road_heading','clock','step','aggression','easing']]+[(n,C.c_int) for n in ['route_speed','arcade','started','id']]
class Output(C.Structure):_fields_=[(n,C.c_float) for n in ['steering','accelerator','handbrake','pace']]
class Vehicle(C.Structure):_fields_=[('position',C.c_int*3)]+[(n,C.c_int) for n in ['width','length','controlled']]+[(n,C.c_float) for n in ['speed','distance','lateral']]+[('flags',C.c_uint)]
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--image',type=Path,required=True);p.add_argument('--traces',type=Path,nargs='+',required=True);p.add_argument('--output',type=Path,default=Path('build/verification/rally-live-ai'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
b=a.image.read_bytes();sha=hashlib.sha256(b).hexdigest();assert sha=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib=a.output.resolve()/'live.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src','-Iport/tests','port/src/screamerrally/sr_sim_car.c','port/src/screamerrally/sr_sim_drive.c','port/tests/rally_live_ai_bridge.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.live_drive_size.restype=C.c_size_t;l.live_export.argtypes=[C.c_void_p,C.c_void_p,C.c_void_p]
o=Original(b);o.run(0x25fca,0x2603c,max_instructions=3000000);expected_pace=0.;pace_error=0.
def prescribed_target(u,addr,size,_):
 global pace_error
 sp=u.reg_read(UC_X86_REG_ESP);distance=o.getf(sp+4);pace_error=max(pace_error,abs(distance-expected_pace));assert abs(distance-expected_pace)<.003,('lookahead',distance,expected_pace)
 ret=o.geti(sp);u.reg_write(UC_X86_REG_ESP,sp+8);u.reg_write(UC_X86_REG_EIP,ret)
o.u.hook_add(UC_HOOK_CODE,prescribed_target,begin=0x25380,end=0x25380)
def prescribed_route(u,addr,size,_):
 sp=u.reg_read(UC_X86_REG_ESP);ret=o.geti(sp);u.reg_write(UC_X86_REG_ESP,sp+4);u.reg_write(UC_X86_REG_EIP,ret)
o.u.hook_add(UC_HOOK_CODE,prescribed_route,begin=0x146f8,end=0x146f8)
cases=0;maximum={n:0. for n in ['steering','accelerator','handbrake','easing','wheel_angle']};modes=set();counts=set();before_go=0;finished_cars=0;files=[]
for file in a.traces:
 raw=file.read_bytes();assert raw[:8]==b'RLYAI003';ds,ins,vs,outs=struct.unpack_from('<4I',raw,8);assert (ds,ins,vs,outs)==(l.live_drive_size(),C.sizeof(Input),C.sizeof(Vehicle),C.sizeof(Output)+12)
 size=4+ds+ins+12*vs+outs;assert (len(raw)-24)%size==0;records=(len(raw)-24)//size;assert records>0
 for at in range(24,len(raw),size):
  count=struct.unpack_from('<I',raw,at)[0];assert 1<=count<=6;counts.add(count);at+=4;car=raw[at:at+ds];at+=ds;i=Input.from_buffer_copy(raw[at:at+ins]);at+=ins;before=(Vehicle*6).from_buffer_copy(raw[at:at+6*vs]);at+=6*vs;after=(Vehicle*6).from_buffer_copy(raw[at:at+6*vs]);at+=6*vs;out=Output.from_buffer_copy(raw[at:at+C.sizeof(Output)]);wheel,finished,finish_delay=struct.unpack_from('<fIf',raw,at+C.sizeof(Output));at+=outs;finished_cars+=finished;expected_pace=out.pace;modes.add(i.arcade);before_go+=not i.started
  record=C.create_string_buffer(0xcc8);roads=C.create_string_buffer(64*36);l.live_export(car,record,roads);o.u.mem_write(0x11e514,roads.raw);o.CAR=0x11906c+0xcc8*i.id
  for j in range(count):
   base=0x11906c+j*0xcc8;c=before[j];o.u.mem_write(base,bytes(0xcc8))
   for k in range(3):o.i(base+0x4d8+4*k,c.position[k])
   for off,val in [(0,c.width),(0x4c8,c.width),(0x4d0,c.length),(0xb4,c.controlled),(0x4c,c.flags)]:o.i(base+off,val)
   for off,val in [(0x500,c.speed),(0x4bc,c.distance),(0x4c0,c.lateral)]:o.f(base+off,val)
  c=before[i.id];o.u.mem_write(o.CAR,record.raw);o.i(o.CAR,i.id);o.i(o.CAR+0xb4,c.controlled);o.i(o.CAR+0x4c,c.flags);o.f(o.CAR+0x4bc,c.distance);o.f(o.CAR+0x4c0,c.lateral);o.i(o.CAR+0xc4,0);o.i(o.CAR+0xc8,0);o.f(o.CAR+0x48,i.aggression);o.f(o.CAR+0x4c4,i.road_heading);o.f(o.CAR+0xf8,i.route_heading)
  for k,off in [(0,0xd4),(2,0xdc)]:o.i(o.CAR+off,int(i.target[k]))
  o.i(0x128a4c,0x1a0000);o.i(0x1a0000,0x1b0000);o.i(0x1b000c,i.route_speed);o.i(0x132908,count);o.i(0x132a28,i.arcade);o.i(0x1207d0,32 if i.started else 0);o.f(0x135d1c,i.clock);o.f(0x135d10,i.step)
  o.run(0x3e64c);row=o.geti(0x12584c);error=abs(i.easing-o.getf(row+40*4));maximum['easing']=max(maximum['easing'],error);assert error<1e-6,('live easing',i.easing,o.getf(row+160))
  # A car over the line (+0x4c bit 0) whose delay (+4) has run out has its pedals taken by 0x18174, and
  # the player's its steering eased as well, for which the routine looks at the controller (+0xb4).
  o.i(o.CAR+0x4c,c.flags|finished);o.f(o.CAR+4,finish_delay);o.i(o.CAR+0xb4,0x1c0000 if finished and c.controlled else 0);o.run(0x17f38,max_instructions=1000000)
  for j in range(count):assert after[j].flags|(finished if j==i.id else 0)==o.geti(0x11906c+j*0xcc8+0x4c),(file,cases,'flags',j,after[j].flags,o.geti(0x11906c+j*0xcc8+0x4c))
  for key,off in [('steering',0x660),('accelerator',0x1ec),('handbrake',0x1e8)]:
   original=o.getf(o.CAR+off);native=getattr(out,key);error=abs(native-original);maximum[key]=max(maximum[key],error);assert error<.0001,(file,cases,key,native,original)
  error=abs(wheel-o.getf(o.CAR+0xbc));maximum['wheel_angle']=max(maximum['wheel_angle'],error);assert error<.0001,(file,cases,'wheel_angle',wheel,o.getf(o.CAR+0xbc))
  cases+=1
 files.append(dict(path=str(file),records=records,sha256=hashlib.sha256(raw).hexdigest()));print('PASS live AI',file,records,flush=True)
result=dict(passed=True,cases=cases,arcade_flags=sorted(modes),entrant_counts=sorted(counts),before_go=before_go,finished=finished_cars,max_errors=maximum,max_lookahead_error=pace_error,traces=files,reference_image_sha256=sha,scope=__doc__);(a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps({k:v for k,v in result.items() if k!='traces'}))
