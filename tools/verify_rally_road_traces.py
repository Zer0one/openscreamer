#!/usr/bin/env python3
"""Native/original physics replay using real scene-query answers from all Rally tracks.

The original x86 executes the physical stages independently. Scene queries are
replayed from native samples; this verifies physics integration, not the original
scene-query implementation, race flow, audio or opponents. All evidence is private.
"""
import argparse,ctypes as C,csv,hashlib,json,os,struct,subprocess
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EIP,UC_X86_REG_ESP
from capstone import Cs,CS_ARCH_X86,CS_MODE_32
from verify_rally_car import Original,f32
ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--image',type=Path,required=True);ap.add_argument('--data',type=Path,required=True);ap.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'));ap.add_argument('--output',type=Path,default=Path('build/verification/rally-road-traces'));ap.add_argument('--tracks',type=int,nargs='+',default=list(range(1,8)));a=ap.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
root=Path(__file__).resolve().parents[1];image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
library=a.output.resolve()/'bridge.dylib';subprocess.run(['cc','-I'+str(root/'port/src'),'-shared','-dynamiclib','-O2','-ffp-contract=off','-I'+str(root/'port/src'),str(root/'port/src/screamerrally/sr_sim_car.c'),str(root/'port/src/screamerrally/sr_sim_drive.c'),str(root/'port/tests/rally_reference_bridge.c'),'-o',str(library)],check=True)
l=C.CDLL(str(library));l.read_snapshot.argtypes=[C.c_char_p];l.read_snapshot.restype=C.c_void_p;l.export_record.argtypes=[C.c_void_p,C.c_void_p];l.export_roads.argtypes=[C.c_void_p,C.c_void_p];l.release.argtypes=[C.c_void_p]
# Runtime coordinates use 400000 units/km. Bound accumulated collision
# drift to 4 cm, heading to .001 rad and speed to .65 km/h over 12 s.
# Primitive tests retain their much tighter, separately reported limits.
results=[]
for track in a.tracks:
 folder=(a.output/f'track{track}').resolve();folder.mkdir(exist_ok=True)
 snapshot=folder/'initial.r2s';world=folder/'world.csv';trace=folder/'native.csv'
 env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_CAR='0',OS_COND='0',OS_DIFF='2',OS_RALLY_RUN='300',OS_RALLY_TRACE=str(trace),OS_RALLY_SNAPSHOT=str(snapshot),OS_RALLY_WORLDLOG=str(world))
 for key in ['OS_RALLY_STEER','OS_RALLY_BRAKE','OS_S2FLAT']:env.pop(key,None)
 command=[str(a.binary.resolve()),'-game','3','-data',str(a.data.resolve()),'-home',str(folder/'home'),'-res','high','-colors','65k',f'build/dec/MAP{track}',str(track),'--shot',str(folder/'scene.ppm'),'10','850','0']
 with (folder/'run.log').open('w') as log:subprocess.run(command,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=90,check=True)
 with trace.open() as f:native=list(csv.DictReader(f))
 samples={}
 with world.open() as f:
  for row in csv.reader(f):
   values=[float(v) for v in row];samples.setdefault(int(values[0]),[]).append(values)
 r=Original(image);state=l.read_snapshot(str(snapshot).encode());assert state,'snapshot ABI mismatch'
 buf=C.create_string_buffer(0xcc8);roads=C.create_string_buffer(64*36);l.export_record(state,buf);l.export_roads(state,roads);l.release(state)
 r.u.mem_write(r.CAR,buf.raw);r.u.mem_write(0x11e514,roads.raw);r.i(0x12584c,0x1a0000);r.f(0x112b84,.8);r.i(0x132a6c,1);r.i(0x132a64,2);r.f(0x11e3fc+8,1)
 r.run(0x25fca,0x2603c,max_instructions=3000000);r.u.mem_write(0x1a0000,bytes(r.u.mem_read(0x120a2c+25*400,800)));r.f(0x135d10,.04);r.f(0x135d14,.04)
 ignored=[0x1cd84,0x23378,0xa8b64,0xa8d00,0xa8f28,0xa8fa8,0x146f8];md=Cs(CS_ARCH_X86,CS_MODE_32)
 pops={addr:next((int(i.op_str,0) if i.op_str else 0 for i in md.disasm(image[addr:addr+8192],addr) if i.mnemonic=='ret')) for addr in ignored}
 frame=0;pool=[];used=set();max_query=0;query_count=0
 def hook(u,addr,size,_):
  nonlocal_dummy=None
  global max_query,query_count
  eax=None
  if addr in [0x21b00,0x22bfc]:
   typ=1 if addr==0x21b00 else 2;mode=u.reg_read(UC_X86_REG_EAX);x=r.geti(0x11e4f4);z=r.geti(0x11e4fc)
   candidates=[(abs(v[3]-x)+abs(v[4]-z),j,v) for j,v in enumerate(pool) if j not in used and int(v[1])==typ and int(v[2])==mode]
   assert candidates,('missing scene fixture',track,frame,typ,mode,x,z)
   distance,j,v=min(candidates,key=lambda row:row[0]);assert distance<=16,('scene-coordinate drift',track,frame,distance,x,z,v)
   used.add(j);max_query=max(max_query,distance);query_count+=1;eax=int(v[5])
   if typ==1:
    r.i(0x3fe6c,int(v[6]));r.i(0x3fec0,int(v[10]));
    for k in range(3):r.i(0x3fe74+4*k,int(v[7+k]))
   elif mode:
    ptr=0x1b0000;r.f(ptr,v[11]);r.i(ptr+4,int(v[12]));r.i(ptr+8,int(v[13]));r.i(0x11e500,ptr)
   else:r.f(0x11e504,v[11])
  elif addr not in ignored:return
  sp=u.reg_read(UC_X86_REG_ESP);ret=struct.unpack('<I',u.mem_read(sp,4))[0];u.reg_write(UC_X86_REG_ESP,sp+4+pops.get(addr,0));u.reg_write(UC_X86_REG_EIP,ret)
  if eax is not None:u.reg_write(UC_X86_REG_EAX,eax)
 for addr in [*ignored,0x21b00,0x22bfc]:r.u.hook_add(UC_HOOK_CODE,hook,begin=addr,end=addr)
 metrics={'track':track,'frames':300,'max_position_units':0,'max_speed_kmh':0.,'max_rpm':0.,'max_heading_rad':0.};clock=0.
 with (folder/'original.csv').open('w') as out:
  out.write('frame,x,height,z,heading,speed,rpm,gear\n')
  for frame,row in enumerate(native):
   clock=f32(clock+f32(.04));r.i(0x1207d0,32 if clock>3 else 0);pool=samples[frame];used=set()
   r.u.mem_write(r.KEYS,bytes(0xc0));r.i(r.KEYS+0x40,1);r.i(r.KEYS+0x14,1);r.i(r.KEYS+0x30,1);r.i(r.KEYS+0xa8,1023)
   for addr in [0x19630,0x15748,0x19b68,0x15628]:r.run(addr)
   assert len(used)==len(pool),('unconsumed scene samples',track,frame,len(used),len(pool))
   values=[frame+1,r.geti(r.CAR+0x4d8),r.geti(r.CAR+0x4dc),r.geti(r.CAR+0x4e0),r.getf(r.CAR+0x4e8),r.getf(r.CAR+0x500),r.getf(r.CAR+0xc7c),r.geti(r.CAR+0xc80)]
   out.write(','.join(str(v) for v in values)+'\n')
   for k,v in zip(['x','height','z'],values[1:4]):
    error=abs(int(row[k])-v);metrics['max_position_units']=max(metrics['max_position_units'],error);assert error<=16,(track,frame,k,row[k],v)
   for name,idx,tol,metric in [('heading',4,.001,'max_heading_rad'),('speed',5,.65,'max_speed_kmh'),('rpm',6,10,'max_rpm')]:
    error=abs(float(row[name])-values[idx]);metrics[metric]=max(metrics[metric],error);assert error<=tol,(track,frame,name,row[name],values[idx])
   assert int(row['gear'])==values[7],(track,frame,'gear')
 metrics['max_scene_query_manhattan_units']=max_query;metrics['scene_queries']=query_count;results.append(metrics);print('PASS',metrics,flush=True)
result={'passed':True,'limits':{'position_units':16,'scene_query_manhattan_units':16,'speed_kmh':.65,'rpm':10,'heading_rad':.001},'tracks':results,'frames':300*len(results),'reference_image_sha256':digest,'binary_sha256':hashlib.sha256(a.binary.read_bytes()).hexdigest(),'scene_queries':'recorded native scene service, replayed for original x86; not an original scene-query fidelity check','excluded_services':['lap/route progress','audio','particles','opponents']}
(a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n')
