#!/usr/bin/env python3
# Original-code developer test; game image stays private. The tiny x86 wrapper
# supplies the Watcom stack angle and stores ST0, without replacing game math.
import sys,ctypes as C,struct,random,json,argparse,hashlib,subprocess
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from verify_rally_car import Original,f32,bits
class State(C.Structure):_fields_=[('position',C.c_float*3),('skid',C.c_int),('error',C.c_float)]
class Input(C.Structure):
 _fields_=[('step',C.c_float),('angle',C.c_float)]+[(n,C.c_float*3) for n in ('velocity','normal','position','previous')]+[(n,C.c_float) for n in ('wheel_speed','heading','front_brake','rear_brake','accelerator','side_slip','damage','wheel_grip','surface_grip','grip','drive_share','rpm','max_rpm','grounded','reverse_easing')]+[(n,C.c_int) for n in ('wheel','gear','automatic')]
ap=argparse.ArgumentParser(description='Developer-only Rally tyre comparison against original x86; no scene/gameplay validation.')
ap.add_argument('--image',type=Path,required=True);ap.add_argument('--output',type=Path,default=Path('build/verification/rally-tyres'))
args=ap.parse_args();args.output.mkdir(parents=True,exist_ok=True);(args.output/'results.json').unlink(missing_ok=True)
image=args.image.read_bytes();digest=hashlib.sha256(image).hexdigest()
assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67','Unsupported executable image'
root=Path(__file__).resolve().parents[1];library=args.output.resolve()/'tyre-native.dylib'
subprocess.run(['cc','-I'+str(root/'port/src'),'-shared','-dynamiclib','-O2','-ffp-contract=off',str(root/'port/src/screamerrally/sr_sim_car.c'),'-o',str(library)],check=True)
r=Original(image);rng=random.Random(87);max_position=0.;max_error=0.;different=0
l=C.CDLL(str(library));l.rally_tyre_step.argtypes=[C.POINTER(State),C.POINTER(Input)];l.rally_tyre_step.restype=C.c_int
entry=0x1b0100
r.u.mem_write(entry,b'\xff\x74\x24\x04\xe8'+struct.pack('<i',0x185a4-(entry+9))+b'\xd9\x1d'+struct.pack('<I',0x1b0000)+b'\xc3')
for case in range(8000):
 i=Input();i.step=rng.choice([0.,.01,.04,.1]);i.angle=rng.uniform(-3,3);i.max_rpm=9000;i.rpm=rng.uniform(0,9000)
 i.wheel=case%4;i.gear=case%5;i.automatic=case%2;i.wheel_speed=rng.uniform(0,160);i.heading=rng.uniform(-3,3)
 i.front_brake=rng.choice([0,.5,1]);i.rear_brake=rng.choice([0,.5,1]);i.accelerator=rng.choice([0,.5,1]);i.side_slip=rng.uniform(0,.5)
 i.damage=rng.uniform(0,2);i.wheel_grip=.95;i.surface_grip=1.1;i.grip=.9;i.drive_share=.5;i.grounded=rng.choice([0,.5,1]);i.reverse_easing=.7
 for k in range(3):i.normal[k]=[1,100,2][k];i.velocity[k]=rng.uniform(-2000,2000);i.previous[k]=rng.uniform(-1000,1000);i.position[k]=rng.uniform(-1000,1000)
 r.u.mem_write(r.CAR,bytes(0xcc8));w=r.CAR+0x574+i.wheel*0x70
 for off,v in [(0xc7c,i.rpm),(0x4fc,i.wheel_speed),(0x4e8,i.heading),(0x1e4,i.front_brake),(0x1e8,i.rear_brake),(0x1ec,i.accelerator),(0xc0,i.side_slip),(0xc+4*i.wheel,i.damage),(0x78+4*i.wheel,i.wheel_grip),(0x74,i.grip),(0x88+4*i.wheel,i.drive_share),(0x60,i.max_rpm),(0x510,i.grounded)]:r.f(r.CAR+off,v)
 r.i(r.CAR+0xc80,i.gear);r.i(r.CAR+100,i.automatic);r.f(0x135d10,i.step);r.f(0x11e518,i.surface_grip)
 r.i(0x12584c,0x1a0000);r.f(0x1a0000+40,i.reverse_easing)
 for k in range(3):r.f(w+0x64+4*k,i.normal[k]);r.f(r.CAR+0x544+12*i.wheel+4*k,i.velocity[k]);r.f(r.CAR+0x770+12*i.wheel+4*k,i.previous[k]);r.f(r.CAR+0x514+12*i.wheel+4*k,i.position[k])
 r.f(r.STACK+4,i.angle)

 r.run(entry,edx=i.wheel)
 s=State();assert l.rally_tyre_step(C.byref(s),C.byref(i))
 expected=[r.getf(r.CAR+0x514+12*i.wheel+4*k) for k in range(3)]
 values=list(s.position)
 max_position=max(max_position,*(abs(a-b) for a,b in zip(expected,values)))
 max_error=max(max_error,abs(s.error-r.getf(0x1b0000)))
 different+=int(any(bits(a)!=bits(b) for a,b in zip(expected,values)))
 assert all(abs(a-b)<=.002 for a,b in zip(expected,values)) and s.skid==r.geti(w+0x60) and abs(s.error-r.getf(0x1b0000))<=.01,('tyre',case,values,expected,s.error,r.getf(0x1b0000))
result={'passed':True,'cases':8000,'reference_image_sha256':digest,'native_source_sha256':hashlib.sha256((root/'port/src/screamerrally/sr_sim_car.c').read_bytes()).hexdigest(),'max_position_error':max_position,'max_slip_error':max_error,'position_cases_not_bit_identical':different,'position_tolerance':.002,'slip_error_tolerance':.01,'skid_exact':True,'gameplay_tested':False}
(args.output/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
