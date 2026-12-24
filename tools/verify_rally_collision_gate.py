#!/usr/bin/env python3
"""Original Rally swept point/gate geometry oracle, developer-only."""
import argparse,ctypes as C,hashlib,json,random,struct,subprocess
from pathlib import Path
from unicorn.x86_const import UC_X86_REG_EBX,UC_X86_REG_ECX
from verify_rally_car import Original
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--image',type=Path,required=True);p.add_argument('--s2-image',type=Path);p.add_argument('--output',type=Path,default=Path('build/verification/rally-collision-gate'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest();assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib=a.output.resolve()/'gate.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-fno-fast-math','-Iport/src','port/src/screamerrally/sr_sim_collision.c','port/src/screamerrally/sr_sim_car.c','-o',str(lib)],check=True)
l=C.CDLL(str(lib));l.rally_collision_gate.argtypes=[C.POINTER(C.c_float)]*6;l.rally_collision_gate.restype=C.c_float
o=Original(image);entry=0x1b0100;result=0x1b0000;addr=[o.CAR+16*k for k in range(6)]
def prepare_gate(machine, function):
 wrapper=b'\x68'+struct.pack('<I',addr[5])+b'\x68'+struct.pack('<I',addr[4])
 wrapper+=b'\xe8'+struct.pack('<i',function-(entry+len(wrapper)+5))
 wrapper+=b'\xd9\x1d'+struct.pack('<I',result)+b'\xc3'
 machine.u.mem_write(entry,wrapper)

def original_fraction(machine, points):
 for location,point in zip(addr,points):machine.u.mem_write(location,bytes(point))
 machine.u.reg_write(UC_X86_REG_EBX,addr[2])
 machine.u.reg_write(UC_X86_REG_ECX,addr[3])
 machine.run(entry,edx=addr[1],max_instructions=100000)
 return machine.getf(result)

prepare_gate(o,0x1e9f4)
cross={}
if a.s2_image:
 s2_bytes=a.s2_image.read_bytes()
 s2_sha=hashlib.sha256(s2_bytes).hexdigest()
 assert s2_sha=='cd437a8a46f150ff828561f12815482e652b8afb92524219d82ae6764904415b'
 s2=Original(s2_bytes)
 prepare_gate(s2,0x2348b)
 cross=dict(s2_sha256=s2_sha,classification_differences=0,max_fraction_difference=0,exact_matches=0)
# Actual MAP3 contact, update 198. The X centre lies between float values
# while the corner travels nearly parallel to the edge.
race_points=[(-41865.265625,18.399999618530273,40789.41015625),
             (-42364.54296875,18.,40890.62890625),
             (-42065.4296875,20.700000762939453,40204.39453125),
             (-42552.14453125,20.299999237060547,40314.73828125),
             (-41871.3125,17.899999618530273,40786.05859375),
             (-42361.9609375,20.299999237060547,40897.6953125)]
contact=[(C.c_float*3)(*xyz) for xyz in race_points]
race_fraction=original_fraction(o,contact)
assert race_fraction==l.rally_collision_gate(*contact)==0.9508218765258789
rng=random.Random(161117);maximum=0;hits=0
for case in range(12000):
 points=[(C.c_float*3)(*[rng.uniform(-2000,2000) for _ in range(3)]) for j in range(6)]
 if case%2:
  for k in range(3):
   centre=rng.uniform(-1000,1000);direction=rng.uniform(-500,500);across=rng.uniform(-500,500)
   points[0][k]=centre+rng.uniform(-100,100);points[1][k]=points[0][k]+rng.uniform(-1500,1500)
   points[2][k]=centre-across;points[3][k]=points[2][k]+direction;points[4][k]=centre+across;points[5][k]=points[4][k]+direction
 if case%7==0:
  for point in points:point[1]=0
 if case%11==0:points[1][:]=points[0][:]
 if case%13==0:points[3][:]=points[2][:];points[5][:]=points[4][:]
 expected=original_fraction(o,points)
 if a.s2_image:
  other=original_fraction(s2,points)
  cross['classification_differences']+=int((other==2)!=(expected==2))
  cross['exact_matches']+=int(other==expected)
  if other<2 and expected<2:
   cross['max_fraction_difference']=max(cross['max_fraction_difference'],abs(other-expected))
 actual=l.rally_collision_gate(*points);maximum=max(maximum,abs(expected-actual));hits+=expected<2
 assert actual==expected,(case,expected,actual,[list(v) for v in points])
(a.output/'results.json').write_text(json.dumps(dict(passed=True,cases=12000,hits=hits,maximum_error=maximum,map3_contact_fraction=race_fraction,reference_image_sha256=digest,cross_binary=cross,scope='swept gate only; not coupled solver/integration'),indent=2)+'\n');print('PASS 12000 swept gates',hits,'hits; maximum error',maximum)
