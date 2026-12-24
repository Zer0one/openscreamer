#!/usr/bin/env python3
"""Developer-only numerical wall test. Scene samples/effect services are fixtures."""
import ctypes as C,struct,random,json,argparse,hashlib,subprocess
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_ESP,UC_X86_REG_EIP
from capstone import Cs,CS_ARCH_X86,CS_MODE_32
from verify_rally_car import Original,Body
from verify_rally_collision_sweep import collision_profiles
from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_EDX
class Sample(C.Structure):_fields_=[(n,C.c_int) for n in ('outside','valid','x','y')]+[('angle',C.c_float)]
class Effect(C.Structure):_fields_=[('emitted',C.c_int),('point',C.c_float*3),('velocity',C.c_float*3),('impulse',C.c_float)]
class State(C.Structure):_fields_=[(n,C.c_int) for n in ('touching','move_x','move_y','wheel','spin','damage_side')]+[(n,C.c_float) for n in ('angle','spin_target','impact','damage_share')]+[('vertical_speed',C.c_float*4),('effect',Effect),('wheel_move_x',C.c_int*4),('wheel_move_z',C.c_int*4),('wheel_angle',C.c_float*4)]
class Input(C.Structure):_fields_=[(n,C.c_float) for n in ('speed','top_speed','slip','requested_steer','max_steer','road_heading','right_way')]+[('ai_driver',C.c_int)]
ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--image',type=Path,required=True);ap.add_argument('--output',type=Path,default=Path('build/verification/rally-walls'));ap.add_argument('--software-family',action='store_true');ap.add_argument('--include-3dfx',action='store_true');a=ap.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
root=Path(__file__).resolve().parents[1];lib=a.output.resolve()/'walls.dylib';subprocess.run(['cc','-I'+str(root/'port/src'),'-shared','-dynamiclib','-O2','-ffp-contract=off',str(root/'port/src/screamerrally/sr_sim_car.c'),'-o',str(lib)],check=True)
l=C.CDLL(str(lib));l.rally_wall_step.argtypes=[C.POINTER(State),C.POINTER(Body),C.POINTER(Sample),C.POINTER(Input)]
def verify(name,image,addresses):
 def mapped(pc):return addresses[pc] if addresses else pc
 r=Original(image);r.CAR=0x240000;rng=random.Random(222);md=Cs(CS_ARCH_X86,CS_MODE_32)
 ignored=[0x23378,0x18408,0xa8b64];pops={}
 for addr in ignored:
  pops[addr]=next((int(ins.op_str,0) if ins.op_str else 0 for ins in md.disasm(image[mapped(addr):mapped(addr)+4096],mapped(addr)) if ins.mnemonic=='ret'))
 queries=[0,0];walls=None
 original_damage=[];original_sparks=[];original_sounds=[]
 contacts=damaged=sounded=0
 def hook(u,pc,size,addr):
  eax=None
  if addr==0x21b00:
   j=queries[0];queries[0]+=1;eax=not walls[j].outside
  elif addr==0x22bfc:
   js=[j for j in range(4) if walls[j].outside];j=js[queries[1]];queries[1]+=1
   eax=walls[j].valid
   if eax:
    ptr=0x270000+32*j;r.f(ptr,walls[j].angle);r.i(ptr+4,walls[j].x);r.i(ptr+8,walls[j].y);r.i(mapped(0x11e500),ptr)
  elif addr==0x23378:
   pnt=u.reg_read(UC_X86_REG_EAX)
   vel=u.reg_read(UC_X86_REG_EDX);sp=u.reg_read(UC_X86_REG_ESP)
   original_sparks.append(([r.getf(pnt+k*4) for k in range(3)],[r.getf(vel+k*4) for k in range(3)],r.getf(sp+4)))
  elif addr==0x18408:
   sp=u.reg_read(UC_X86_REG_ESP)
   original_damage.append((u.reg_read(UC_X86_REG_EDX),u.reg_read(UC_X86_REG_EBX),r.getf(sp+4),r.getf(sp+8)))
  elif addr==0xa8b64:
   original_sounds.append(u.reg_read(UC_X86_REG_EDX))
  else:raise AssertionError(addr)
  sp=u.reg_read(UC_X86_REG_ESP);ret=struct.unpack('<I',u.mem_read(sp,4))[0]
  u.reg_write(UC_X86_REG_ESP,sp+4+pops.get(addr,0));u.reg_write(UC_X86_REG_EIP,ret)
  if eax is not None:u.reg_write(UC_X86_REG_EAX,int(eax))
 for entry in [0x21b00,0x22bfc,*ignored]:r.u.hook_add(UC_HOOK_CODE,hook,user_data=entry,begin=mapped(entry),end=mapped(entry))
 maxerr=0
 for case in range(2000):
  b=Body();b.width=1800;b.length=2800;s=State();walls=(Sample*4)();inp=Input(rng.uniform(0,150),150,rng.uniform(-2,2),rng.uniform(-1,1),1.,rng.uniform(-3,3),rng.choice([-1.,1.]))
  # A computer driver has no controls attached and follows its own rule below 30.
  inp.ai_driver=int(case%5==2)
  if case%7<3:inp.speed=rng.uniform(0,35)
  b.angle[1]=rng.uniform(-3,3);b.direction=b.angle[1]+rng.uniform(-1,1)
  r.u.mem_write(r.CAR,bytes(0xcc8));r.i(r.CAR,100);r.i(r.CAR+0xb4,0 if inp.ai_driver else 0x260000)
  r.f(r.CAR+0x4e8,b.angle[1]);r.f(r.CAR+0x508,b.direction)
  for off,v in [(0x500,inp.speed),(0x5c,inp.top_speed),(0x4d4,inp.slip),(0x660,inp.requested_steer),(0x6c,inp.max_steer),(0x4c4,inp.road_heading),(0x1f0,inp.right_way)]:r.f(r.CAR+off,v)
  mask=case%16
  for j,(x,z) in enumerate(((900,-1400),(900,1400),(-900,-1400),(-900,1400))):
   b.corner[j][:]=[x,0,z];b.velocity[j][:]=[rng.uniform(-14000,14000),rng.uniform(-1000,1000),rng.uniform(-14000,14000)]
   walls[j]=Sample((mask>>j)&1,1,rng.randrange(-1000,1000),rng.randrange(-1000,1000),rng.uniform(-3,3));s.vertical_speed[j]=rng.uniform(-500,500)
   for k in range(3):r.f(r.CAR+0x514+12*j+4*k,b.corner[j][k]);r.f(r.CAR+0x544+12*j+4*k,b.velocity[j][k])
   r.f(r.CAR+0x574+0x70*j,s.vertical_speed[j])
  # Seed a prior query and the per-wheel corrections. A miss keeps
  # both the global record and the correction on this outside wheel.
  last=(50,-20,.25)
  r.i(mapped(0x11e500),0x270080);r.i(0x270084,last[0]);r.i(0x270088,last[1]);r.f(0x270080,last[2])
  for j,w in enumerate(walls):
   off=r.CAR+0x164+j*0x20
   s.wheel_move_x[j]=j+9;s.wheel_move_z[j]=j-8;s.wheel_angle[j]=.5
   r.i(off+0x10,j+9);r.i(off+0x18,j-8);r.f(off+0x1c,.5)
   if w.outside:
    w.valid=int((case//16)&(1<<j)==0)
    if w.valid:last=(w.x,w.y,w.angle)
    else:w.x,w.y,w.angle=last
  mode=0x80 if case%3==1 else 0
  listener=100 if case%4!=1 else 0
  r.i(mapped(0x132a28),mode);r.i(mapped(0x1207f0),listener)
  queries[:]=[0,0];original_sparks.clear();original_damage.clear();original_sounds.clear()
  r.run(mapped(0x221e0))
  assert l.rally_wall_step(C.byref(s),C.byref(b),walls,C.byref(inp))

  if mask:
   for j in range(4):
    off=r.CAR+0x164+j*0x20
    assert (s.wheel_move_x[j],s.wheel_move_z[j],s.wheel_angle[j])==(r.geti(off+0x10),r.geti(off+0x18),r.getf(off+0x1c))
  assert bool(s.effect.emitted)==bool(original_sparks),(case,'spark trigger')
  assert bool(original_damage)==(s.damage_side>=0),(name,case,'damage call',original_damage,s.damage_side)
  if original_damage:
   [(side,wheel,share,impact)]=original_damage
   assert (side,wheel)==(s.damage_side,s.wheel),(name,case,'damaged part',side,wheel,s.damage_side,s.wheel)
   assert share==s.damage_share and impact==s.impact,(name,case,'impact',share,s.damage_share,impact,s.impact)
   damaged+=1
  expected_sample=14 if s.impact>10000 else 13 if s.impact>4000 else 12 if s.impact>500 else None
  audible=s.effect.emitted and listener==100 and mode==0 and expected_sample is not None
  assert original_sounds==([expected_sample] if audible else []),(name,case,'wall sample',s.impact,original_sounds)
  sounded+=len(original_sounds)
  if original_sparks:
   contacts+=1
   point,velocity,impulse=original_sparks[0];assert list(s.effect.point)==point and list(s.effect.velocity)==velocity and s.effect.impulse==impulse,(case,'spark payload',list(s.effect.point),point,list(s.effect.velocity),velocity,s.effect.impulse,impulse)
  for n,off in [('touching',0x150),('spin',0x58)]:assert getattr(s,n)==r.geti(r.CAR+off),(case,n,getattr(s,n),r.geti(r.CAR+off))
  for k,off in [(0,0x4d8),(2,0x4e0)]:assert b.position[k]==r.geti(r.CAR+off),(case,'position',b.position[k],r.geti(r.CAR+off))
  if s.touching or mask:
   for n,off in [('spin_target',0x54)]:
    err=abs(getattr(s,n)-r.getf(r.CAR+off));maxerr=max(maxerr,err);assert err==0,(case,n,getattr(s,n),r.getf(r.CAR+off))
 assert contacts and damaged and sounded
 print(name,'walls',contacts,'damage',damaged,'sounds',sounded,flush=True)
 return dict(cases=2000,contacts=contacts,damage_callbacks=damaged,sound_callbacks=sounded,maximum_spin_error=maxerr,
             reference_image_sha256=hashlib.sha256(image).hexdigest())

names=['STARTH','START65L','START65H'] if a.software_family else []
if a.include_3dfx:names.append('rally-3dfx')
rows={name:verify(name,blob,addresses) for name,blob,addresses in collision_profiles(a.image,names)}
(a.output/'results.json').write_text(json.dumps(dict(passed=True,profiles=rows,scene_query_tested=False),indent=2)+'\n')
