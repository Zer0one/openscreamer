#!/usr/bin/env python3
"""Developer-only native Rally lap/split rules against pinned original x86.

Camera selection and time-string formatting are intercepted. No race, original
path tracking, persistence, graphics, opponents or sound is validated here.
"""
import argparse,ctypes as C,hashlib,json,random,struct,subprocess
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP,UC_X86_REG_EIP,UC_X86_REG_EDX
from verify_rally_car import Original
class Car(C.Structure):
 _fields_=[(n,C.c_int) for n in ['laps','furthest_lap','split','furthest_split']]+[(n,C.c_float) for n in ['race_time','lap_time','best_lap']]+[('split_time',C.c_float*5),('best_split',C.c_float*5),('flags',C.c_uint),('finish_delay',C.c_float)]
class Rules(C.Structure):
 _fields_=[('mode',C.c_uint)]+[(n,C.c_int) for n in ['target_laps','entrants','keep_records']]+[(n,C.c_float) for n in ['lap_record','race_record']]+[('split_record',C.c_float*5)]
class Event(C.Structure):
 _fields_=[('events',C.c_uint),('slot',C.c_int),('gap',C.c_float),('gap_sign',C.c_int)]
def race_addresses(profile, digest):
    data_fields = {
        'player_slot':0x1207f8, 'entrants':0x132908, 'laps':0x132a60,
        'mode':0x132a28, 'records_disabled':0x132a29, 'lap_record':0x132a30,
        'race_record':0x132a2c, 'split_records':0x132a34,
        'camera_slots':0x119060, 'leaders':0x11e408, 'player_time':0x119cac}
    code = {'lap':0x1cb64, 'split':0x1c97c, 'format':0x2f538,
            'camera_1':0x127b0, 'camera_2':0x127c0, 'camera_3':0x12840}
    if profile == 'rally':
        assert digest == '87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
        return {**data_fields, **code}
    directory = Path(__file__).resolve().parents[1]/'build/verification/rally-f0'
    summary = json.loads((directory/'census-summary.json').read_text())
    assert summary['profiles'][profile]['image_sha256'] == digest
    pairs = json.loads((directory/('rally--'+profile+'.json')).read_text())
    correspondence = {}
    def record(left,right):
        left,right = int(left,16),int(right,16)
        previous = correspondence.setdefault(left,right)
        if previous != right:
            raise ValueError(f'Conflicting addresses for {left:#x}')
    for pair in pairs:
        if int(pair['left'],16) not in [code['lap'],code['split']]:
            continue
        record(pair['left'],pair['right'])
        for call in pair['calls']:
            record(call['left'],call['right'])
        for ref in pair['relocations']:
            record(ref['left']['target'],ref['right']['target'])
    return {key:correspondence[value] for key,value in {**data_fields,**code}.items()}


def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--profile',choices=['rally','STARTH','START65L','START65H','rally-3dfx'],default='rally');ap.add_argument('--image',type=Path,required=True);ap.add_argument('--output',type=Path,default=Path('build/verification/rally-race'));a=ap.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
 image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();addr_map=race_addresses(a.profile,digest)
 root=Path(__file__).resolve().parents[1];lib=a.output.resolve()/'race.dylib';subprocess.run(['cc','-I'+str(root/'port/src'),'-dynamiclib','-O2','-ffp-contract=off','-I'+str(root/'port/src'),str(root/'port/src/screamerrally/sr_sim_laps.c'),'-o',str(lib)],check=True)
 l=C.CDLL(str(lib));l.rally_race_lap.argtypes=[C.POINTER(Car),C.POINTER(Rules),C.c_int,C.c_int,C.c_int,C.POINTER(Event)];l.rally_race_split.argtypes=[C.POINTER(Car),C.POINTER(Rules),C.c_int,C.c_int,C.c_int,C.c_float,C.POINTER(C.c_int),C.POINTER(Event)]
 o=Original(image)
 camera_requests=None
 def skip(u,addr,size,_):
  if camera_requests is not None and addr!=addr_map['format']:
   camera_requests.append((addr,u.reg_read(UC_X86_REG_EDX)))
  sp=u.reg_read(UC_X86_REG_ESP);ret=struct.unpack('<I',u.mem_read(sp,4))[0];u.reg_write(UC_X86_REG_ESP,sp+4+(4 if addr==addr_map['format'] else 0));u.reg_write(UC_X86_REG_EIP,ret)
 for addr in [addr_map[k] for k in ('format','camera_1','camera_2','camera_3')]:o.u.hook_add(UC_HOOK_CODE,skip,begin=addr,end=addr)
 rng=random.Random(301115);counts={'laps':0,'splits':0}
 ints={'laps':0x4a8,'furthest_lap':0x4ac,'split':0x4b0,'furthest_split':0x4b4}
 floats={'race_time':0xc3c,'lap_time':0xc40,'best_lap':0xc44,'finish_delay':4}
 def seed(c,r,timed,place):
  o.u.mem_write(o.CAR,bytes(0xcc8));o.i(o.CAR,2);o.i(addr_map['player_slot'],0);o.i(o.CAR+0xb4,123 if timed else 0);o.i(o.CAR+0xc30,place);o.i(addr_map['entrants'],r.entrants);o.i(addr_map['laps'],r.target_laps);o.i(addr_map['mode'],r.mode);o.i(addr_map['records_disabled'],0 if r.keep_records else 1)
  for k,p in ints.items():o.i(o.CAR+p,getattr(c,k))
  for k,p in floats.items():o.f(o.CAR+p,getattr(c,k))
  o.i(o.CAR+0x4c,c.flags);o.f(addr_map['lap_record'],r.lap_record);o.f(addr_map['race_record'],r.race_record)
  for k in range(5):o.f(o.CAR+0xc48+4*k,c.split_time[k]);o.f(o.CAR+0xc5c+4*k,c.best_split[k]);o.f(addr_map['split_records']+4*k,r.split_record[k])
 def check(c,r,case):
  for k,p in ints.items():assert getattr(c,k)==o.geti(o.CAR+p),(case,k,getattr(c,k),o.geti(o.CAR+p))
  for k,p in floats.items():assert struct.pack('<f',getattr(c,k))==struct.pack('<f',o.getf(o.CAR+p)),(case,k,getattr(c,k),o.getf(o.CAR+p))
  assert c.flags==o.geti(o.CAR+0x4c)
  for native,addr in [(r.lap_record,addr_map['lap_record']),(r.race_record,addr_map['race_record'])]+[(c.split_time[k],o.CAR+0xc48+4*k) for k in range(5)]+[(c.best_split[k],o.CAR+0xc5c+4*k) for k in range(5)]+[(r.split_record[k],addr_map['split_records']+4*k) for k in range(5)]:assert native==o.getf(addr),(case,hex(addr),native,o.getf(addr))
 for kind in counts:
  for case in range(4000):
   c=Car();c.laps=rng.randrange(-1,5);c.furthest_lap=max(0,c.laps+rng.randrange(-1,3));c.split=rng.randrange(5,80);c.furthest_split=c.split+rng.randrange(-2,3)
   if kind=='splits' and case%8==0:c.split=-2;c.furthest_split=0
   c.race_time=rng.uniform(0,1000);c.lap_time=rng.uniform(0,180);c.best_lap=rng.choice([c.lap_time,180.,60.]);c.finish_delay=rng.random();c.flags=rng.randrange(256)
   for j in range(5):c.split_time[j]=rng.uniform(0,100);c.best_split[j]=rng.uniform(0,100)
   r=Rules();r.mode=rng.choice([0,8,64,128,136,72]);r.entrants=rng.randrange(2,9);r.target_laps=rng.randrange(1,5);r.keep_records=rng.randrange(2);r.lap_record=rng.choice([c.lap_time,40.,200.]);r.race_record=rng.choice([c.race_time,100.,1000.]);r.split_record[:]=[rng.choice([3599.999,80.,150.]) for _ in range(5)]
   place=rng.randrange(1,r.entrants+1);timed=rng.randrange(2);seed(c,r,timed,place);e=Event()
   if kind=='laps':
    by=rng.choice([-1,0,1]);assert l.rally_race_lap(C.byref(c),C.byref(r),by,timed,place,C.byref(e));o.run(addr_map['lap'],edx=by)
   else:
    by=rng.choice([-2,-1,0,1,2]);new=c.split+by;leader=C.c_int(rng.randrange(1000));o.i(addr_map['leaders']+4*new,leader.value);player=C.c_float(rng.uniform(0,180));o.f(addr_map['player_time'],player.value)
    assert l.rally_race_split(C.byref(c),C.byref(r),by,place,timed,player,C.byref(leader),C.byref(e));o.run(addr_map['split'],edx=by)
    assert leader.value==o.geti(addr_map['leaders']+4*new),(case,'leader')
   check(c,r,(kind,case));counts[kind]+=1
 # Stateful replay keeps original records alive across the whole sequence.
 # Clocks are prescribed equally on both sides: clock advancement is excluded.
 sequences=0
 for mode in [0,8,64,128]:
  c=Car();c.best_lap=3599.999;c.best_split[:]=[3599.999]*5
  r=Rules(mode,3,4,1,3599.999,3599.999,(C.c_float*5)(*([3599.999]*5)))
  seed(c,r,1,1);leader=C.c_int(0)
  for step in range(160):
   c.race_time=C.c_float(c.race_time+1.25).value;c.lap_time=C.c_float(c.lap_time+1.25).value
   o.f(o.CAR+0xc3c,C.c_float(o.getf(o.CAR+0xc3c)+1.25).value);o.f(o.CAR+0xc40,C.c_float(o.getf(o.CAR+0xc40)+1.25).value)
   if step%4==3:
    by=-1 if step in [15,47] else 1
    if mode==0 and step<12:by=-1
    index=c.split+by;o.i(addr_map['leaders']+4*index,leader.value);o.f(addr_map['player_time'],c.lap_time)
    assert l.rally_race_split(C.byref(c),C.byref(r),by,1,1,c.lap_time,C.byref(leader),C.byref(e));o.run(addr_map['split'],edx=by);check(c,r,('sequence split',mode,step));sequences+=1
   if step%20==19:
    by=-1 if step==39 else 1
    assert l.rally_race_lap(C.byref(c),C.byref(r),by,1,1,C.byref(e));o.run(addr_map['lap'],edx=by);check(c,r,('sequence lap',mode,step));sequences+=1
 # Cross the final line, reverse over it, cross again, then advance another lap.
 # Observe the original flags and camera calls separately for local and AI drivers.
 crossings=[]
 for mode in (1,2,4,8,64,128):
  for slot,timed in ((0,1),(1,int(mode==64)),(2,0)):
   c=Car();c.laps=c.furthest_lap=1;c.best_lap=100;c.race_time=80;c.lap_time=40
   r=Rules(mode,2,6,1,100.,200.,(C.c_float*5)(*([100.]*5)))
   seed(c,r,timed,slot+1)
   o.i(o.CAR,slot)
   for j in range(3):
    pointer=0x290000+j*0x1000
    o.i(addr_map['camera_slots']+4*j,pointer)
    o.i(pointer+0xae4,2)
   finishes=0
   for delta in (1,-1,1,1):
    before=o.geti(o.CAR+0x4c)
    camera_requests=[]
    o.run(addr_map['lap'],edx=delta)
    assert l.rally_race_lap(C.byref(c),C.byref(r),delta,timed,slot+1,C.byref(e))
    check(c,r,('finish',mode,slot,delta))
    finish=bool(o.geti(o.CAR+0x4c)&1 and not before&1)
    assert bool(e.events&8)==finish
    expected=[]
    if finish and timed:
     if mode==64:
      expected=[(addr_map['camera_2'],1),(addr_map['camera_3'],43)]
     elif slot==0:
      expected=[(addr_map['camera_1'],o.CAR),(addr_map['camera_2'],1),(addr_map['camera_3'],11)]
    assert camera_requests==expected,(mode,slot,delta,camera_requests)
    finishes+=finish
   assert finishes==int(mode not in (8,128))
   crossings.append(dict(mode=mode,slot=slot,finishes=finishes))
 result={'finish_recrossings':crossings,'passed':True,'profile':a.profile,'addresses':{k:hex(v) for k,v in addr_map.items()},'counts':counts,'stateful_transitions':sequences,'compared_state_bit_exact':True,'reference_image_sha256':digest,'source_sha256':hashlib.sha256((root/'port/src/screamerrally/sr_sim_laps.c').read_bytes()).hexdigest(),'excluded':['route tracking','race clock advancement','camera','time string formatting','record persistence','opponents','audio','rendering']}
 (a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
if __name__=='__main__':main()
