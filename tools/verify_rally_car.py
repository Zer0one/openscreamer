#!/usr/bin/env python3
"""Compare the hand-written Rally R2a service to original x86 routines in Unicorn.

Developer only: --image is tools/unle.py --fixups output for the documented
Italian START0/STARTL.EXE; --data is its privately decoded content directory.
No executable or assets are distributed. Requires unicorn in the test Python.
The original math library runs too. Engine execution stops before sound routing;
ground, suspension, collisions, rendering and gameplay are NOT tested here.
"""
import argparse
import ctypes as C
import hashlib
import json
import math
from pathlib import Path
import random
import re
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_ESP,
                              UC_X86_REG_FPCW, UC_X86_REG_FPSW, UC_X86_REG_FPTAG,
                              UC_X86_REG_EIP)

class Spec(C.Structure):
    _fields_ = [(n, C.c_float) for n in ("top_speed", "max_rpm")] + [
        ("automatic", C.c_int), ("gears", C.c_int)] + [
        (n, C.c_float) for n in ("max_steer", "acceleration", "grip")] + [
        ("wheel_grip", C.c_float*4), ("drive_share", C.c_float*4),
        ("alignment", C.c_float), ("brake_ratio", C.c_float)] + [
        (n, C.c_int) for n in ("spring", "ride_height", "extension", "camera_back", "camera_height")]

class Setup(C.Structure):
    _fields_ = [(n,C.c_int) for n in ("steering","gearing","tyre","front_spring","rear_spring","brake_balance")]
class Tuning(C.Structure):
    _fields_ = [("spec",Spec),("tyre",C.c_int),("engine_strength",C.c_float),
                ("spring_average",C.c_float),("spring",C.c_int*4),("extension",C.c_float*4)]
class State(C.Structure):
    _fields_ = [(n,C.c_float) for n in ("rpm","shift_time","wheel_speed","accelerator","front_brake","rear_brake")]+[("gear",C.c_int)]
class Feedback(C.Structure):
    _fields_ = [(n,C.c_float) for n in ("speed","slip_angle","wheel_grip","damage","throttle_gate")]+[("speed_penalty",C.c_int),("cpu_handicap",C.c_float)]
class Input(C.Structure):
    _fields_ = [("accelerator",C.c_float),("brake",C.c_float),("gear_up",C.c_int),("gear_down",C.c_int)]
class Steering(C.Structure):
    _fields_ = [("requested",C.c_float),("angle",C.c_float)]
class SteeringInput(C.Structure):
    _fields_ = [(n,C.c_float) for n in ("direction","travel","easing")]+[("kind",C.c_int),("crashed",C.c_int)]
class WheelPosition(C.Structure):
    _fields_=[(n,C.c_float) for n in ("x","height","y")]
class Ground(C.Structure):
    _fields_=[(n,C.c_int) for n in ("found","height","kind")]+[("normal",C.c_int*3)]
class Contact(C.Structure):
    _fields_=[(n,C.c_int) for n in ("touching","height","kind")]+[("normal",C.c_float*3)]
class Spring(C.Structure):
    _fields_=[(n,C.c_float) for n in ("vertical_speed","length","rest","travel","corner_height")]+[(n,C.c_int) for n in ("height","bump","touching")]
class Suspension(C.Structure):
    _fields_=[("wheel",Spring*4)]+[(n,C.c_int) for n in ("body_height","mean_length","mean_ground")]+[("grounded",C.c_float)]
class SuspensionInput(C.Structure):
    _fields_=[(n,C.c_float) for n in ("step","speed","top_speed","softness","slip")]+[("easing",C.c_float*200)]+[(n,C.c_int*4) for n in ("rough_phase","rough_mask","previous_contact","skid_height","spring_rate")]+[("suppress_upward",C.c_int)]

class Body(C.Structure):
 _fields_=[('position',C.c_int*3),('previous_position',C.c_int*3),('width',C.c_int),('length',C.c_int),('angle',C.c_float*3),('previous_heading',C.c_float)]+[(n,(C.c_float*3)*4) for n in ('corner','previous_corner','velocity','previous_velocity')]+[(n,C.c_int*4) for n in ('wheel_height','ground_height')]+[(n,C.c_float) for n in ('speed','direction','slope','turn_rate','slip','correction_time','ground_roll','ground_pitch')]

class Damage(C.Structure):
    _fields_=[("engine",C.c_float),("wheel",C.c_float*4),("body",C.c_float*4),("spring_rate",C.c_int*4),("look",C.c_uint)]

def f32(x): return C.c_float(x).value
def bits(x): return struct.pack("<f",x)

class Original:
    CAR, KEYS, SETUP, STACK, RET = 0x180000,0x190000,0x191000,0x3ef000,0x3ff000
    def __init__(self,image):
        self.u=Uc(UC_ARCH_X86,UC_MODE_32)
        self.u.mem_map(0,0x400000);self.u.mem_write(0,image)
    def i(self,a,x): self.u.mem_write(a,struct.pack("<i",x))
    def f(self,a,x): self.u.mem_write(a,bits(x))
    def getf(self,a): return struct.unpack("<f",self.u.mem_read(a,4))[0]
    def geti(self,a): return struct.unpack("<i",self.u.mem_read(a,4))[0]
    def run(self,entry,end=None,edx=0,max_instructions=100000):
        u=self.u
        u.reg_write(UC_X86_REG_EAX,self.CAR);u.reg_write(UC_X86_REG_EDX,edx)
        u.reg_write(UC_X86_REG_ESP,self.STACK);self.i(self.STACK,self.RET)
        u.reg_write(UC_X86_REG_FPCW,0x127f)  # original runtime: 53-bit, nearest
        u.reg_write(UC_X86_REG_FPSW,0);u.reg_write(UC_X86_REG_FPTAG,0xffff)
        stop=end or self.RET
        u.emu_start(entry,stop,count=max_instructions)
        if u.reg_read(UC_X86_REG_EIP)!=stop:raise AssertionError("original routine did not reach its boundary")
    def tune(self,spec,setup,track,preferred,digital):
        self.u.mem_write(self.CAR,bytes(0xcc8))
        self.u.mem_write(self.CAR+0x5c,bytes(spec))
        self.u.mem_write(self.SETUP,bytes(setup));self.i(self.CAR+0xb4,self.KEYS)
        self.i(self.KEYS+0x40,digital)
        self.i(0x13290c,track)
        for j,v in enumerate(preferred):self.i(0x1258b0+4*j,v)
        self.run(0x14388,edx=self.SETUP)
    def engine(self,tuning,s,f,inp,step,raw,started):
        self.u.mem_write(self.CAR,bytes(0xcc8));self.u.mem_write(self.KEYS,bytes(0xc0))
        self.u.mem_write(self.CAR+0x5c,bytes(tuning.spec))
        self.f(self.CAR+0x70,tuning.engine_strength)
        self.i(self.CAR+0xb4,0 if f.cpu_handicap else self.KEYS);self.i(self.CAR+0x4c,0x10 if f.speed_penalty else 0)
        self.f(self.CAR+0x48,f.cpu_handicap)
        self.i(self.CAR+0xc80,s.gear)
        for off,x in [(0xc7c,s.rpm),(0x140,s.shift_time),(0x4fc,s.wheel_speed),(0x1ec,s.accelerator),
                      (0x500,f.speed),(0x4d4,f.slip_angle),(0xc38,f.wheel_grip),(8,f.damage),(0x510,f.throttle_gate)]:
            self.f(self.CAR+off,x)
        self.i(self.KEYS+0xb8,1 if inp.gear_up else 0);self.i(self.KEYS+0x84,1)
        self.i(self.KEYS+0xbc,1 if inp.gear_down else 0);self.i(self.KEYS+0xa0,1)
        self.f(0x135d10,step);self.f(0x135d14,raw);self.i(0x1207d0,32 if started else 0)
        self.run(0x1c304,0x1c835)  # complete numeric engine, before sound/tunnel routing
        return [self.getf(self.CAR+x) for x in (0xc7c,0x140,0x4fc)]+[self.geti(self.CAR+0xc80)]
    def pedals(self,ratio,brake):
        self.f(self.CAR+0x9c,ratio);self.i(self.CAR+0xb4,self.KEYS)
        self.i(self.KEYS+0xac,brake);self.i(self.KEYS+0x30,1)
        self.run(0x16320)
        return [self.getf(self.CAR+x) for x in (0x1e4,0x1e8)]
    def steering(self,tuning,s,pedals,f,i,raw):
        self.u.mem_write(self.CAR,bytes(0xcc8));self.u.mem_write(self.KEYS,bytes(0xc0))
        self.u.mem_write(self.CAR+0x5c,bytes(tuning.spec))
        self.i(self.CAR+0xb4,self.KEYS);self.i(self.KEYS+0x40,i.kind)
        self.i(self.KEYS+0xb0,-raw);self.i(self.KEYS+0xb4,0)
        self.f(self.CAR+0x660,s.requested);self.f(self.CAR+0xbc,s.angle)
        self.f(self.CAR+0x1ec,pedals.accelerator)
        self.f(self.CAR+0x1e4,pedals.front_brake);self.f(self.CAR+0x1e8,pedals.rear_brake)
        self.f(self.CAR+0x500,f.speed);self.f(self.CAR+0x4d4,f.slip_angle)
        self.f(self.CAR+0x2c,tuning.spring_average);self.f(0x112b84,i.travel)
        self.i(self.CAR+0x4c,4 if i.crashed else 0)
        self.i(0x12584c,0x1a0000)
        for j in range(100):self.f(0x1a0000+4*j,i.easing)
        # Road tracking changes route/lap state; this test supplies its already
        # measured speed/slip feedback and tests only player steering. No AI.
        saved=bytes(self.u.mem_read(0x146f8,1));self.u.mem_write(0x146f8,b"\xc3")
        try:self.run(0x17f38)
        finally:self.u.mem_write(0x146f8,saved)
        return [self.getf(self.CAR+x) for x in (0x660,0xbc,0x1ec,0x1e4,0x1e8)]

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--image",type=Path,required=True)
    ap.add_argument("--data",type=Path,required=True)
    ap.add_argument("--output",type=Path,default=Path("build/verification/rally-car"))
    args=ap.parse_args();args.output.mkdir(parents=True,exist_ok=True)
    (args.output/"results.json").unlink(missing_ok=True)
    image=args.image.read_bytes()
    digest=hashlib.sha256(image).hexdigest()
    if digest!="87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67":
        ap.error("unsupported reference image; use the documented Italian START0/STARTL.EXE with LE fixups")
    root=Path(__file__).resolve().parents[1]
    lib=args.output.resolve()/("librally_car.dylib" if sys.platform=="darwin" else "librally_car.so")
    subprocess.run(["cc","-shared","-fPIC","-O2","-std=c11","-ffp-contract=off","-fno-fast-math",
                    "-I",str(root/"port/src"),str(root/"port/src/screamerrally/sr_sim_car.c"),"-o",str(lib),"-lm"],check=True)
    native=C.CDLL(str(lib));P=C.POINTER
    native.rally_car_specs_read.argtypes=[C.c_char_p,C.c_size_t,P(Spec)]
    native.rally_car_tune.argtypes=[P(Tuning),P(Spec),P(Setup),C.c_int,P(C.c_int),C.c_int]
    native.rally_engine_step.argtypes=[P(State),P(Tuning),P(Feedback),P(Input),C.c_float,C.c_float,C.c_int]
    native.rally_car_pedals.argtypes=[P(State),P(Tuning),P(Input)]
    native.rally_steering_step.argtypes=[P(Steering),P(State),P(Tuning),P(Feedback),P(SteeringInput)]
    native.rally_wheel_contacts.argtypes=[P(Contact),P(WheelPosition),P(Ground)]
    native.rally_damage_apply.argtypes=[P(Damage),C.c_int,C.c_int,C.c_float,C.c_float,C.c_float]
    native.rally_suspension_step.argtypes=[P(Suspension),P(Contact),P(SuspensionInput)]
    for name in ("rally_car_specs_read","rally_car_tune","rally_engine_step","rally_car_pedals","rally_steering_step"):
        getattr(native,name).restype=C.c_int
    text=(args.data/"GAME/CARS.DTR").read_bytes();specs=(Spec*20)()
    assert native.rally_car_specs_read(text,len(text),specs)==20
    # Independently decode each typed token and compare all 440 original words.
    section=text.decode("ascii").split("CAR_PARAMS",1)[1].split("END_LIST",1)[0]
    words=[]
    for line in section.splitlines():
        for token in line.split("*",1)[0].split():
            words.append(struct.pack("<i",int(token[1:])) if token[0]=="d" else bits(float(token[1:])))
    assert bytes(specs)==b"".join(words)
    ref=Original(image);rng=random.Random(0x52414c4c59)
    counts={"parameter_words":440,"setups":0,"engine_cases":0,"pedal_cases":0,"trajectory_frames":0,"steering_cases":0}
    counts["wheel_contact_cases"]=0
    # Replace only scene querying with prescribed terrain samples. All contact
    # inference, plane normalization and integer rounding execute original x86.
    samples=[];query=[0]
    def terrain(u,addr,size,user):
        g=samples[query[0]];query[0]+=1
        ref.i(0x3fe6c,g.height);ref.i(0x3fec0,g.kind)
        for j in range(3):ref.i(0x3fe74+4*j,g.normal[j])
        u.reg_write(UC_X86_REG_EAX,g.found)
    saved_query=bytes(ref.u.mem_read(0x21b00,1));ref.u.mem_write(0x21b00,b"\xc3")
    hook=ref.u.hook_add(UC_HOOK_CODE,terrain,begin=0x21b00,end=0x21b00)
    for mask in range(16):
        for case in range(100):
            positions=(WheelPosition*4)();grounds=(Ground*4)();contacts=(Contact*4)()
            ref.u.mem_write(ref.CAR,bytes(0xcc8))
            for j,(x,y) in enumerate(((-900,-1400),(-900,1400),(900,-1400),(900,1400))):
                positions[j]=WheelPosition(x+rng.uniform(-40,40),0,y+rng.uniform(-40,40))
                grounds[j]=Ground((mask>>j)&1,rng.randrange(-500,501),j+3,(C.c_int*3)(2,100,-3))
                contacts[j]=Contact(0,123,77,(C.c_float*3)(.1,.2,.3))
                ref.u.mem_write(ref.CAR+0x514+j*12,bytes(positions[j]))
                off=ref.CAR+j*0x70
                ref.i(off+0x5b8,123);ref.i(off+0x5d0,77)
                for k,v in enumerate(contacts[j].normal):ref.f(off+0x5d8+4*k,v)
            samples=list(grounds);query[0]=0
            ref.run(0x21d2c);assert query[0]==4
            assert native.rally_wheel_contacts(contacts,positions,grounds)
            for j,c in enumerate(contacts):
                off=ref.CAR+j*0x70
                expected=(ref.geti(off+0x57c),ref.geti(off+0x5b8),ref.geti(off+0x5d0))
                assert (c.touching,c.height,c.kind)==expected,(mask,case,j,(c.touching,c.height,c.kind),expected)
                assert bytes(c.normal)==bytes(ref.u.mem_read(off+0x5d8,12))
            counts["wheel_contact_cases"]+=1
    ref.u.hook_del(hook);ref.u.mem_write(0x21b00,saved_query)
    counts["suspension_cases"]=0
    for case in range(2000):
        s=Suspension();inp=SuspensionInput();contacts=(Contact*4)()
        ref.u.mem_write(ref.CAR,bytes(0xcc8));ref.i(ref.CAR,100)
        inp.step=rng.choice([0.,.01,.04,.1]);inp.speed=rng.uniform(0,180);inp.top_speed=150
        inp.softness=rng.choice([0.,1.,2.,4.]);inp.slip=rng.choice([0.,.009,.02,1.])
        inp.suppress_upward=case%2
        ref.i(ref.CAR+0x150,inp.suppress_upward)
        for off,v in [(0x500,inp.speed),(0x5c,inp.top_speed),(0x2c,inp.softness),(0x4d4,inp.slip)]:ref.f(ref.CAR+off,v)
        ref.f(0x135d10,inp.step);ref.i(0x12584c,0x1a0000)
        for j in range(100):inp.easing[j]=rng.uniform(.2,.95);ref.f(0x1a0000+4*j,inp.easing[j])
        for j in range(4):
            w=s.wheel[j];w.vertical_speed=rng.uniform(-1000,1000);w.length=rng.uniform(-10,60)
            w.rest=30;w.travel=30;w.height=rng.randrange(-20,200);w.corner_height=rng.uniform(-20,200);w.bump=17
            contacts[j]=Contact(case>>j&1,rng.randrange(-20,20),j,(C.c_float*3)(0,1,0))
            inp.rough_phase[j]=rng.randrange(256);inp.rough_mask[j]=rng.choice([0,3,7,15]);inp.previous_contact[j]=case%3
            inp.skid_height[j]=rng.randrange(16);inp.spring_rate[j]=rng.randrange(100)
            off=ref.CAR+0x574+j*0x70
            for k,v in [(0,w.vertical_speed),(0x14,w.length),(0x18,w.rest),(0x20,w.travel)]:ref.f(off+k,v)
            for k,v in [(8,contacts[j].touching),(0x28,inp.spring_rate[j]),(0x2c,inp.rough_phase[j]),(0x30,w.height),(0x44,contacts[j].height),(0x48,w.bump),(0x5c,j),(0x60,inp.skid_height[j])]:ref.i(off+k,v)
            ref.f(ref.CAR+0x518+12*j,w.corner_height);ref.i(ref.CAR+0x7d8+j*0x70,inp.previous_contact[j])
            ref.i(0x11e524+0x24*j,j);ref.i(0x112bb4+4*j,inp.rough_mask[j])
        ref.run(0x19ed4)
        assert native.rally_suspension_step(C.byref(s),contacts,C.byref(inp))
        for j,w in enumerate(s.wheel):
            off=ref.CAR+0x574+j*0x70
            for n,k in [("vertical_speed",0),("length",0x14)]:
                assert bits(getattr(w,n))==bits(ref.getf(off+k)),("suspension",case,j,n,getattr(w,n),ref.getf(off+k))
            for n,k in [("height",0x30),("bump",0x48),("touching",4)]:assert getattr(w,n)==ref.geti(off+k),(case,j,n,getattr(w,n),ref.geti(off+k))
            assert bits(w.corner_height)==bits(ref.getf(ref.CAR+0x518+12*j))
        for n,k in [("body_height",0x4dc),("mean_length",0x4f4),("mean_ground",0x4f8)]:assert getattr(s,n)==ref.geti(ref.CAR+k),(case,n,getattr(s,n),ref.geti(ref.CAR+k))
        assert bits(s.grounded)==bits(ref.getf(ref.CAR+0x510))
        counts["suspension_cases"]+=1
    largest=0.;different=0;comparisons=0
    def exact(label,x,y):
        if bits(x)!=bits(y):raise AssertionError(f"{label}: native {x!r}, original {y!r}")
    def compare_engine(t,s,f,i,step,raw,started,label):
        nonlocal largest,different,comparisons
        expected=ref.engine(t,s,f,i,step,raw,started)
        assert native.rally_engine_step(C.byref(s),C.byref(t),C.byref(f),C.byref(i),step,raw,started)
        assert s.gear==expected[3],(label,"gear",s.gear,expected[3])
        for n,y in zip(("rpm","shift_time","wheel_speed"),expected):
            x=getattr(s,n);comparisons+=1
            if bits(x)!=bits(y):
                different+=1
                # libm cos and the original Watcom cos may differ in the last
                # bit; fail on more than 2 float ULPs, report every non-bitmatch.
                def ordered(v):
                    b=struct.unpack("<I",bits(v))[0]
                    return 0x80000000-b if b&0x80000000 else 0x80000000+b
                ulp=abs(ordered(x)-ordered(y));largest=max(largest,ulp)
                if ulp>2:raise AssertionError((label,n,x,y,"ULPs",ulp))
        return expected
    counts["damage_cases"]=0
    from unicorn.x86_const import UC_X86_REG_EBX
    for case in range(2000):
        d=Damage();d.engine=rng.uniform(0,2);d.look=0
        for j in range(4):d.wheel[j]=rng.uniform(0,2);d.body[j]=rng.uniform(-2,1);d.spring_rate[j]=40
        side=case%4;wheel=(case//4)%4;share=f32(rng.choice([0.,.2,.5,.8,1.,3.,8.]));impact=f32(rng.choice([0,100,2000,5000,20000,100000]));multiplier=f32(rng.choice([1.,2.5,5.]))
        ref.u.mem_write(ref.CAR,bytes(0xcc8));ref.i(0x132a28,0);ref.i(0x132a6c,1);ref.i(0x132a64,0);ref.f(0x11e3fc,multiplier)
        ref.f(ref.CAR+8,d.engine)
        for j in range(4):ref.f(ref.CAR+0xc+4*j,d.wheel[j]);ref.f(ref.CAR+0x1c+4*j,d.body[j]);ref.i(ref.CAR+0x59c+0x70*j,d.spring_rate[j])
        ref.u.reg_write(UC_X86_REG_EBX,wheel);ref.f(ref.STACK+4,share);ref.f(ref.STACK+8,impact);ref.run(0x18408,edx=side)
        assert native.rally_damage_apply(C.byref(d),side,wheel,share,impact,multiplier)
        exact("engine damage",d.engine,ref.getf(ref.CAR+8));assert d.look==ref.geti(ref.CAR+0xb8)
        for j in range(4):
            exact("wheel damage",d.wheel[j],ref.getf(ref.CAR+0xc+4*j));exact("body damage",d.body[j],ref.getf(ref.CAR+0x1c+4*j))
            assert d.spring_rate[j]==ref.geti(ref.CAR+0x59c+0x70*j)
        counts["damage_cases"]+=1
    for model,spec in enumerate(specs):
        for track in range(7):
            data=(args.data/f"MAP{track+1}/MAP{track+1}DAT.DTR").read_text()
            td=data.split("TRACK_DATA",1)[1].split("END_LIST",1)[0]
            tokens=" ".join(line.split("*",1)[0] for line in td.splitlines()).split()
            preferred=(C.c_int*3)(*(int(v[1:]) for v in tokens[11:14]))
            for tyre in (-1,0,1,2):
                for digital in (0,1):
                    for choice in range(5):
                        setup=Setup(choice,choice,tyre,choice,4-choice,choice);t=Tuning()
                        assert native.rally_car_tune(C.byref(t),C.byref(spec),C.byref(setup),track,preferred,digital)
                        ref.tune(spec,setup,track,preferred,digital)
                        assert t.tyre==ref.geti(ref.CAR+0x50)
                        for name,off in [("top_speed",0x5c),("max_steer",0x6c),("grip",0x74),("brake_ratio",0x9c)]:
                            exact((model,track,tyre,digital,choice,name),getattr(t.spec,name),ref.getf(ref.CAR+off))
                        exact("engine strength",t.engine_strength,ref.getf(ref.CAR+0x70))
                        exact("spring average",t.spring_average,ref.getf(ref.CAR+0x2c))
                        for j in range(4):
                            exact("wheel grip",t.spec.wheel_grip[j],ref.getf(ref.CAR+0x78+j*4))
                            assert t.spring[j]==ref.geti(ref.CAR+0x59c+j*0x70)
                            exact("extension",t.extension[j],ref.getf(ref.CAR+0x594+j*0x70))
                        counts["setups"]+=1
        t=Tuning();preferred=(C.c_int*3)(3,2,1);setup=Setup(2,2,-1,2,2,2)
        assert native.rally_car_tune(C.byref(t),C.byref(spec),C.byref(setup),0,preferred,0)
        for automatic in (0,1):
            t.spec.automatic=automatic
            for case in range(160):
                s=State(f32(rng.uniform(0,spec.max_rpm*1.3)),rng.choice([0.,.2,.5]),
                        f32(rng.uniform(-15,180)),rng.choice([-.3,-.07,0.,.05,.5,1.]),0.,0.,rng.randrange(5))
                f=Feedback(rng.uniform(0,180),rng.uniform(-math.pi,math.pi),rng.choice([0.,.1,.89,1.,-1.]),
                           rng.choice([0.,1.,1.5,2.]),rng.choice([0.,.5,1.]),case%2,
                           (0.,.5,1.5,5.)[case%4] if automatic else 0.)
                i=Input(rng.choice([0.,.5,1.]),0.,int(case%3==0),int(case%3==1))
                compare_engine(t,s,f,i,rng.choice([0.,.01,.04,.1]),.04,case%9!=0,(model,automatic,case))
                counts["engine_cases"]+=1
        for balance in range(5):
            t.spec.brake_ratio=balance*.25
            for raw in (0,1,100,511,512,1023):
                normalized=f32(raw*f32(1/1023))
                i=Input(1.,normalized,0,0);s=State()
                expected=ref.pedals(t.spec.brake_ratio,raw)
                assert native.rally_car_pedals(C.byref(s),C.byref(t),C.byref(i))
                for x,y in zip((s.front_brake,s.rear_brake),expected):exact("brakes",x,y)
                counts["pedal_cases"]+=1
        for kind in range(3):
            for case in range(160):
                raw=rng.choice([-1024,-819,-512,-1,0,1,512,819,1024])
                steering=Steering(rng.uniform(-1,1),rng.uniform(-1,1))
                pedals=State();pedals.accelerator=rng.choice([0.,.5,1.]);pedals.front_brake=.2;pedals.rear_brake=.3
                feedback=Feedback(rng.uniform(0,180),rng.uniform(-math.pi,math.pi),1.,0.,1.,0)
                inp=SteeringInput(raw/1024,.8,rng.choice([0.,.3,.6,.95,1.]),kind,int(case%9==0))
                expected=ref.steering(t,steering,pedals,feedback,inp,raw)
                assert native.rally_steering_step(C.byref(steering),C.byref(pedals),C.byref(t),C.byref(feedback),C.byref(inp))
                for n,x,y in zip(("request","angle","accelerator","front brake","rear brake"),
                                  (steering.requested,steering.angle,pedals.accelerator,pedals.front_brake,pedals.rear_brake),expected):
                    exact(("steering",model,kind,case,n),x,y)
                counts["steering_cases"]+=1
        # Stateful engine bench: road speed/traction are prescribed feedback,
        # not a claim that the car is driving around a track.
        t.spec.automatic=1;s=State();t.spec.brake_ratio=.5
        for frame in range(250):
            i=Input(1. if frame<180 else 0.,0. if frame<180 else 1.,0,0)
            f=Feedback(min(frame*.6,120),.1*math.sin(frame*.03),.95,0.,1.,0)
            compare_engine(t,s,f,i,.04,.04,frame>=5,("trajectory",model,frame))
            assert native.rally_car_pedals(C.byref(s),C.byref(t),C.byref(i))
            counts["trajectory_frames"]+=1
    source_digest=hashlib.sha256((root/"port/src/screamerrally/sr_sim_car.c").read_bytes()+(root/"port/src/screamerrally/sr_sim_car.h").read_bytes()).hexdigest()
    result={"passed":True,"reference_image_sha256":digest,"native_source_sha256":source_digest,
            "reference_cpu":"original x86 in Unicorn, x87 precision 53",
            "counts":counts,"engine_float_comparisons":comparisons,"non_bit_matches":different,
            "maximum_float_ulp":largest,"physics_integrator_tested":False,
            "boundaries":{"setup":"0x14388 full player routine","engine":"0x1c304..0x1c835 before audio",
                          "gearbox":"0x1c298 full routine via engine calls","brake":"0x16320 full routine",
                          "steering":"0x17f38 player path, road tracking 0x146f8 bypassed; supplied easing coefficient",
                          "wheel_contacts":"0x21d2c full routine; scene query 0x21b00 supplied by fixture",
                          "suspension":"0x19ed4 numeric state; supplied terrain/roughness/easing; no landing audio"}}
    (args.output/"results.json").write_text(json.dumps(result,indent=2)+"\n")
    print(json.dumps(result,indent=2))

if __name__=="__main__": main()
