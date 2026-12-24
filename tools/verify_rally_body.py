#!/usr/bin/env python3
"""Developer-only body geometry/motion comparison against pinned original Rally x86."""
import ctypes as C,struct,random,json,argparse,hashlib,subprocess
from pathlib import Path
from verify_rally_car import Body,Original,bits
ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--image',type=Path,required=True);ap.add_argument('--s2-image',type=Path);ap.add_argument('--output',type=Path,default=Path('build/verification/rally-body'));a=ap.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
root=Path(__file__).resolve().parents[1];lib=a.output.resolve()/'body.dylib';subprocess.run(['cc','-I'+str(root/'port/src'),'-shared','-dynamiclib','-O2','-ffp-contract=off',str(root/'port/src/screamerrally/sr_sim_car.c'),'-o',str(lib)],check=True)
l=C.CDLL(str(lib));l.rally_body_corners.argtypes=[C.POINTER(Body)];l.rally_body_angles.argtypes=[C.POINTER(Body),C.c_float];l.rally_body_motion.argtypes=[C.POINTER(Body),C.c_float]
s2=None
if a.s2_image:
 raw=a.s2_image.read_bytes();s2sha=hashlib.sha256(raw).hexdigest();assert s2sha=='cd437a8a46f150ff828561f12815482e652b8afb92524219d82ae6764904415b';s2=Original(raw)
maximum_s2={};s2_differences={}
r=Original(image);rng=random.Random(992);maximum=0.;diff=0
for stage,entry in [('corners',0x1b094),('angles',0x1a624),('motion',0x1b6c0)]:
 for case in range(1000):
  b=Body();b.width=1800;b.length=2800;b.correction_time=0 if case%2 else .2
  for k in range(3):b.position[k]=rng.randrange(-5000,5000);b.previous_position[k]=b.position[k]+rng.randrange(-100,100);b.angle[k]=rng.uniform(-.4,.4) if k!=1 else rng.uniform(-3,3)
  b.previous_heading=b.angle[1]+.01
  for j,(x,z) in enumerate([(-900,-1400),(-900,1400),(900,-1400),(900,1400)]):
   b.corner[j][:]=[b.position[0]+x,b.position[1]+rng.randrange(-20,20),b.position[2]+z]
   b.previous_corner[j][:]=[v+rng.uniform(-20,20) for v in b.corner[j]]
   b.previous_velocity[j][:]=[rng.uniform(-2000,2000) for k in range(3)]
   b.wheel_height[j]=rng.randrange(-20,20);b.ground_height[j]=rng.randrange(-20,20)
  r.u.mem_write(r.CAR,bytes(0xcc8));dt=rng.choice([0.,.01,.04,.1]);ease=.8
  for k,off in enumerate([0x4d8,0x4dc,0x4e0]):r.i(r.CAR+off,b.position[k]);r.i(r.CAR+0x734+4*k,b.previous_position[k]);r.f(r.CAR+0x4e4+4*k,b.angle[k])
  r.i(r.CAR+0x4c8,b.width);r.i(r.CAR+0x4d0,b.length);r.f(r.CAR+0x744,b.previous_heading);r.f(r.CAR+0x34,b.correction_time);r.f(0x135d10,dt)
  r.i(0x12584c,0x1a0000)
  for j in range(100):r.f(0x1a0000+4*j,ease)
  for j in range(4):
   for name,off in [('corner',0x514),('previous_corner',0x770),('velocity',0x544),('previous_velocity',0x7a0)]:
    for k in range(3):r.f(r.CAR+off+12*j+4*k,getattr(b,name)[j][k])
   r.i(r.CAR+0x5a4+0x70*j,b.wheel_height[j]);r.i(r.CAR+0x5b8+0x70*j,b.ground_height[j])
  if s2:
   s2.u.mem_write(s2.CAR,bytes(r.u.mem_read(r.CAR,0xcc8)));s2.f(0x133350,dt);s2.i(0x1240c0,0x1a0000)
   for j in range(100):s2.f(0x1a0000+4*j,ease)
   s2.run({'corners':0x1d9fc,'angles':0x1c7f8,'motion':0x1e529}[stage])
  r.run(entry)
  if stage=='corners':l.rally_body_corners(C.byref(b))
  elif stage=='angles':l.rally_body_angles(C.byref(b),ease)
  else:l.rally_body_motion(C.byref(b),dt)
  pairs=[]
  if stage in ('corners','motion','angles'):
   for j in range(4):
    for k in range(3):pairs.append((f'corner{j}/{k}',b.corner[j][k],r.getf(r.CAR+0x514+j*12+k*4)))
  if stage=='angles':
   for k in range(3):pairs.append((f'angle{k}',b.angle[k],r.getf(r.CAR+0x4e4+4*k)))
   for name,off in [('ground_roll',0xc14),('ground_pitch',0xc0c)]:pairs.append((name,getattr(b,name),r.getf(r.CAR+off)))
  if stage=='motion':
   for name,off in [('speed',0x500),('direction',0x508),('slope',0x50c),('turn_rate',0x44),('slip',0x4d4)]:pairs.append((name,getattr(b,name),r.getf(r.CAR+off)))
   for j in range(4):
    for k in range(3):pairs.append((f'velocity{j}/{k}',b.velocity[j][k],r.getf(r.CAR+0x544+j*12+k*4)))
  if s2:
   offsets=([0x4e4,0x4e8,0x4ec,0xc0c,0xc14] if stage=='angles' else [0x500,0x508,0x50c,0x44,0x4d4] if stage=='motion' else list(range(0x514,0x544,4)))
   for off in offsets:
    error=abs(r.getf(r.CAR+off)-s2.getf(s2.CAR+off));maximum_s2[stage]=max(maximum_s2.get(stage,0),error)
    if error>=.002 and stage not in s2_differences:s2_differences[stage]=dict(case=case,field=hex(off),rally=r.getf(r.CAR+off),s2=s2.getf(s2.CAR+off),step=dt)
  for name,x,y in pairs:
   error=abs(x-y);maximum=max(maximum,error);diff+=bits(x)!=bits(y)
   assert error<=.002,(stage,case,name,x,y,error)
 print(stage,'PASS 1000')
result={'passed':True,'cases':3000,'maximum_absolute_error':maximum,'non_bit_matches':diff,'tolerance':.002,'reference_image_sha256':digest,'gameplay_tested':False,'s2_original_cases':3000 if s2 else 0,'max_s2_rally_error':maximum_s2,'s2_equivalence':{stage:dict(equivalent_in_fixtures=stage not in s2_differences,first_difference=s2_differences.get(stage)) for stage in maximum_s2},'s2_image_sha256':s2sha if s2 else None}
(a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(result)
