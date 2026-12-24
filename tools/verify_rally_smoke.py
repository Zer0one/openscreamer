#!/usr/bin/env python3
"""Compare Rally tyre smoke emission, slot reuse, camera changes and animation against DOS."""
import argparse
import ctypes as C
import hashlib
import json
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP
from verify_rally_car import Original
from verify_rally_collision_sweep import collision_profiles

Point = C.c_int * 3


class Puff(C.Structure):
    _fields_ = [('active', C.c_int), ('phase', C.c_int), ('stored', Point), ('position', Point)]


class Smoke(C.Structure):
    _fields_ = [('puff', Puff * 16), ('clock', C.c_float)]


class Input(C.Structure):
    _fields_ = [('flags', C.c_int*2), ('dispersion', C.c_int*2), ('world', Point*2),
                ('relative', Point*2), ('position', Point), ('speed', C.c_float),
                ('seed', C.c_uint), ('force', C.c_int), ('detail', C.c_int), ('carried', C.c_int)]


class Pose(C.Structure):
    _fields_ = [('position', Point),('angle',C.c_float*3)]


def compare_pose(dos, entry, lib, cases):
    rng = random.Random(0x157c4)
    for case in range(cases):
        current, previous, shown = Pose(), Pose(), Pose()
        fraction = C.c_float(rng.choice((0.,1.,.5,rng.random()))).value
        dos.f(dos.STACK+4,fraction)
        for k in range(3):
            current.position[k] = rng.randrange(-50000,50001)
            previous.position[k] = current.position[k] + rng.randrange(-500,501)
            current.angle[k] = rng.uniform(-5.,5.)
            previous.angle[k] = rng.uniform(-5.,5.)
        dos.u.mem_write(dos.CAR+0x4d8,bytes(current))
        dos.u.mem_write(dos.CAR+0x734,bytes(previous))
        dos.run(entry,entry+0x15a6c-0x157c4)
        buf=dos.geti(dos.CAR+0x990)
        assert buf==dos.CAR+(0x4d8 if fraction==1. else 0x994)
        lib.publish(C.byref(shown),C.byref(previous),C.byref(current),fraction)
        assert bytes(shown)==dos.u.mem_read(buf,24),(case,fraction,list(shown.position),list(shown.angle),
                                                      struct.unpack('<3i3f',dos.u.mem_read(buf,24)))


def compare(name, blob, addresses, lib, cases):
    pc = lambda address: addresses[address] if addresses else address
    dos = Original(blob)
    dos.CAR = 0x240000
    objects, camera, attached = 0x260000, 0x270000, 0x271000
    compare_pose(dos,pc(0x157c4),lib,cases)
    actors = pc(0x11f148)

    def ignore(uc, addr, size, data):
        if addr == pc(0x3f484):
            record = uc.reg_read(UC_X86_REG_EDX)
            dos.i(objects + dos.geti(record)*64 + 32, 0)
        sp = uc.reg_read(UC_X86_REG_ESP)
        uc.reg_write(UC_X86_REG_EIP, dos.geti(sp))
        uc.reg_write(UC_X86_REG_ESP, sp + (8 if addr == pc(0x3f484) else 4))

    for entry in (0x3f484,0x3f380,0x3f3ac):
        dos.u.hook_add(UC_HOOK_CODE,ignore,begin=pc(entry),end=pc(entry))
    dos.i(pc(0x119060),camera)
    dos.i(camera+0xadc,attached)
    rng = random.Random(1074)
    projected = emitted = switched = 0
    for case in range(cases):
        s, inputs = Smoke(), Input()
        entrant = case % 6
        followed = entrant if case % 7 else (entrant+1) % 6
        view = 3 if case % 2 else case % 7
        inputs.carried = view == 3 and entrant == followed
        dos.u.mem_write(dos.CAR, bytes(0xcc8))
        dos.i(dos.CAR, entrant)
        dos.i(dos.CAR+0x990, dos.CAR+0x4d8)
        dos.i(camera+0xae4,view)
        dos.i(attached,followed)
        s.clock = rng.choice([0,.04,.05,.08])
        elapsed = C.c_float(rng.uniform(.01,.09)).value
        heading = C.c_float(rng.uniform(-7,7)).value
        pitch = C.c_float(rng.uniform(-.8,.8)).value
        inputs.speed = rng.uniform(0,150)
        inputs.seed = rng.randrange(1000000)
        inputs.force = case % 3 == 0
        inputs.detail = case % 4
        dos.i(pc(0x132914),inputs.detail)
        dos.i(pc(0x400de),inputs.seed)
        dos.f(pc(0x135d14),elapsed)
        dos.f(dos.CAR+0x224,s.clock)
        dos.f(dos.CAR+0x500,inputs.speed)
        dos.f(dos.CAR+0x4e8,heading)
        dos.f(dos.CAR+0x4e4,pitch)
        for k in range(3):
            inputs.position[k] = rng.randrange(-20000,20000)
            dos.i(dos.CAR+0x4d8+4*k,inputs.position[k])
        for i in range(2):
            kind = i+3
            inputs.flags[i] = rng.randrange(8)
            inputs.dispersion[i] = rng.choice([0,15,31,63])
            dos.i(dos.CAR+0x5d0+i*0xe0,kind)
            dos.i(pc(0x11e528)+kind*36,inputs.flags[i])
            dos.i(pc(0x11e52c)+kind*36,inputs.dispersion[i])
            for k in range(3):
                inputs.world[i][k] = rng.randrange(-20000,20000)
                inputs.relative[i][k] = rng.randrange(-1000,1000)
                dos.i(dos.CAR+0x610+i*0xe0+4*k,inputs.world[i][k])
                dos.i(dos.CAR+0x61c+i*0xe0+4*k,inputs.relative[i][k])
        for i,puff in enumerate(s.puff):
            puff.active = rng.random() < .7
            puff.phase = rng.randrange(65536)
            record = dos.CAR+0x228+40*i
            dos.i(record,i)
            dos.i(record+8,puff.active)
            dos.i(actors+28*i,objects+64*i)
            dos.i(actors+28*i+8,1)
            dos.i(objects+64*i+32,puff.phase)
            for k in range(3):
                puff.stored[k] = rng.randrange(-10000,10000)
                dos.i(record+24+4*k,puff.stored[k])
        previous = sum(p.active for p in s.puff)
        dos.run(pc(0x1cd84),edx=inputs.force)
        assert lib.rally_smoke_emit(C.byref(s),C.byref(inputs),elapsed)
        assert s.clock == dos.getf(dos.CAR+0x224)
        emitted += sum(p.active for p in s.puff) - previous
        for i,puff in enumerate(s.puff):
            record = dos.CAR+0x228+40*i
            assert puff.active == dos.geti(record+8)
            assert list(puff.stored) == [dos.geti(record+24+4*k) for k in range(3)]
        if case % 3 == 1:
            view = 4 if view == 3 else 3
        if case % 5 == 2:
            followed = (followed+1) % 6
        carried = view == 3 and followed == entrant
        switched += carried != inputs.carried
        dos.i(camera+0xae4,view)
        dos.i(attached,followed)
        step = C.c_float(rng.uniform(.01,.09)).value
        dos.f(pc(0x135d10),step)
        dos.run(pc(0x1cf74))
        assert lib.rally_smoke_step(C.byref(s),step)
        for i,puff in enumerate(s.puff):
            obj = objects+64*i
            assert puff.active == dos.geti(dos.CAR+0x230+40*i)
            assert puff.phase == dos.geti(obj+32)
            if puff.active:
                point = Point()
                assert lib.rally_smoke_position(point,C.byref(puff),inputs.position,heading,pitch,carried)
                assert list(point) == [dos.geti(obj+8+4*k) for k in range(3)],(name,case,i)
                projected += 1
    assert emitted and switched and projected
    return dict(cases=cases,published_poses=cases,emitted=emitted,changed_coordinate_space=switched,positions=projected,
                emit=hex(pc(0x1cd84)),advance=hex(pc(0x1cf74)),sha256=hashlib.sha256(blob).hexdigest())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image',type=Path,required=True)
    parser.add_argument('--all-editions',action='store_true')
    parser.add_argument('--cases',type=int,default=2000)
    parser.add_argument('--output',type=Path,default=Path('build/verification/rally-smoke'))
    args = parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        path = Path(temp)/'smoke.dylib'
        bridge=Path(temp)/'publish.c'
        bridge.write_text('''#include "screamerrally/sr_sim_drive.h"
#include <string.h>
void publish(rally_vehicle_pose *out,const rally_vehicle_pose *before,const rally_vehicle_pose *after,float t){
 rally_drive d={0};
 memcpy(d.previous_angle,before->angle,sizeof before->angle);
 memcpy(d.body.previous_position,before->position,sizeof before->position);
 memcpy(d.body.position,after->position,sizeof after->position);
 memcpy(d.body.angle,after->angle,sizeof after->angle);
 rally_drive_publish_pose(&d,t);
 *out=d.using_display_pose?d.display_pose:*after;
}
''')
        subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src','port/src/screamerrally/sr_sim_car.c',
                        'port/src/screamerrally/sr_sim_drive.c',bridge,'-o',path],check=True)
        lib = C.CDLL(str(path))
        lib.publish.argtypes=[C.POINTER(Pose)]*3+[C.c_float]
        lib.rally_smoke_emit.argtypes = [C.POINTER(Smoke),C.POINTER(Input),C.c_float]
        lib.rally_smoke_step.argtypes = [C.POINTER(Smoke),C.c_float]
        lib.rally_smoke_position.argtypes = [C.POINTER(C.c_int),C.POINTER(Puff),C.POINTER(C.c_int),
                                             C.c_float,C.c_float,C.c_int]
        names = ['STARTH','START65L','START65H','rally-3dfx'] if args.all_editions else []
        entries = (0x157c4,0x1cd84,0x1cf74,0x3f40c,0x3f484,0x3f380,0x3f3ac)
        results = {}
        for name, blob, addresses in collision_profiles(args.image,names,entries):
            results[name] = compare(name,blob,addresses,lib,args.cases)
            print(name,results[name],flush=True)
    (args.output/'results.json').write_text(json.dumps(dict(passed=True,profiles=results),indent=2)+'\n')
