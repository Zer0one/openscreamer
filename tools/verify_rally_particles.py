#!/usr/bin/env python3
"""Compare typed contact sparks with original Rally 0x23378/0x24c5c.

Private fixed image only; original RNG/math execute, draw-list calls are inert.
This checks simulation, not rendered particle visibility or collision triggers.
"""
import argparse
import ctypes as C
import hashlib
import json
from pathlib import Path
import random
import struct
import subprocess
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP
from verify_rally_car import Original
from verify_rally_random_stream import generator_layout
from verify_rally_collision_sweep import collision_profiles

class Spark(C.Structure):
    _fields_ = [('position', C.c_float*3), ('angle', C.c_float*3),
                ('velocity', C.c_float*3), ('life', C.c_float), ('active', C.c_int)]

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--image', type=Path, required=True)
p.add_argument('--output', type=Path, default=Path('build/verification/rally-particles'))
p.add_argument('--software-family', action='store_true')
p.add_argument('--include-3dfx', action='store_true')
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=True)
(a.output/'results.json').unlink(missing_ok=True)
image = a.image.read_bytes()
digest = hashlib.sha256(image).hexdigest()
assert digest == '87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib = a.output.resolve()/'particles.dylib'
subprocess.run(['cc', '-dynamiclib', '-O2', '-ffp-contract=off', '-Iport/src',
                'port/src/screamerrally/sr_sim_sparks.c', '-o', str(lib)], check=True)
l = C.CDLL(str(lib))
l.rally_sparks_emit_state.argtypes = [C.POINTER(Spark), C.POINTER(C.c_float),
    C.POINTER(C.c_float), C.c_float, C.c_int, C.c_uint32, C.POINTER(C.c_uint32)]
l.rally_sparks_step.argtypes = [C.POINTER(Spark), C.c_float, C.c_float]
l.rally_spark_pose.argtypes = [C.POINTER(Spark), C.POINTER(C.c_int), C.POINTER(C.c_int)]

def verify(name, image, addresses):
    def mapped(pc):
        return addresses[pc] if addresses else pc
    o = Original(image)
    o.CAR, o.KEYS = 0x240000, 0x250000
    bank = mapped(0x1274d0)
    draw_objects = 0x270000
    _,_,_,seed_slot=generator_layout(image)
    integer_pose_checks = 0
    integer_error = 0

    def external(u, addr, size, _):
        sp = u.reg_read(UC_X86_REG_ESP)
        ret = struct.unpack('<I', u.mem_read(sp, 4))[0]
        u.reg_write(UC_X86_REG_ESP, sp+4)
        u.reg_write(UC_X86_REG_EIP, ret)

    for entry in (0x3f380, 0x3f3ac):
        o.u.hook_add(UC_HOOK_CODE, external, begin=mapped(entry), end=mapped(entry))
    maximum = dict(position=0., angle=0., velocity=0., life=0.)
    rng = random.Random(2337824)
    updates = 0

    def compare(typed, case):
        records = bytes(o.u.mem_read(bank, 60*0x3c))
        for i, s in enumerate(typed):
            raw = records[i*0x3c:(i+1)*0x3c]
            assert s.active == struct.unpack_from('<i', raw, 0x34)[0], (case, i, 'active')
            for name, off, values in [('position', 0, s.position), ('angle', 12, s.angle),
                                      ('velocity', 24, s.velocity), ('life', 36, [s.life])]:
                for j, actual in enumerate(values):
                    expected = struct.unpack_from('<f', raw, off+j*4)[0]
                    err = abs(actual-expected)
                    maximum[name] = max(maximum[name], err)
                    assert err <= 0.002, (case, i, name, j, actual, expected, err)

    for case in range(600):
        typed = (Spark*60)()
        o.u.mem_write(bank, bytes(60*0x3c))
        for i in range(60):
            o.i(bank+i*0x3c+0x28, i)
            o.i(mapped(0x11f148)+i*0x1c, draw_objects+i*64)
        for group in (0, 1):
            point = (C.c_float*3)(*(rng.uniform(-100000, 100000) for _ in range(3)))
            velocity = (C.c_float*3)(*(rng.uniform(-10000, 10000) for _ in range(3)))
            impulse = C.c_float(rng.choice([0, 1, 100, 222.2222, 10000, 1e6])
                               if case < 20 else rng.uniform(0, 18000)).value
            seed = rng.randrange(0x7fffffff)
            o.u.mem_write(o.CAR, bytes(point))
            o.u.mem_write(o.KEYS, bytes(velocity))
            o.i(mapped(0x400de), seed)
            o.f(o.STACK+4, impulse)
            o.i(o.STACK+8, group)
            o.run(mapped(0x23378), edx=o.KEYS, max_instructions=100000)
            next_state=C.c_uint32()
            assert l.rally_sparks_emit_state(typed, point, velocity, impulse, group, seed,C.byref(next_state))
            assert next_state.value==(o.geti(seed_slot)&0xffffffff)
            compare(typed, (case, 'spawn', group))
        for step_number in range(8):
            step = C.c_float(rng.choice([0, 1/120, 1/60, .02, .05])).value
            elapsed = C.c_float(rng.choice([0, 1/60, .5, 1])).value
            o.f(mapped(0x135d10), step)
            o.f(mapped(0x135d14), elapsed)
            o.run(mapped(0x24c5c), max_instructions=100000)
            assert l.rally_sparks_step(typed, step, elapsed)
            compare(typed, (case, step_number))
            objects = bytes(o.u.mem_read(draw_objects, 60*64))
            records = bytes(o.u.mem_read(bank, 60*0x3c))
            for i, spark in enumerate(typed):
                if not spark.active:
                    continue
                expected = struct.unpack_from('<6i', objects, i*64+8)
                position, angle = (C.c_int*3)(), (C.c_int*3)()
                # Compare submission with identical inputs to isolate conversion
                # from the already bounded floating-point integration error.
                same = Spark()
                same.position[:] = struct.unpack_from('<3f', records, i*0x3c)
                same.angle[:] = struct.unpack_from('<3f', records, i*0x3c+12)
                l.rally_spark_pose(C.byref(same), position, angle)
                assert (*position, *angle) == expected, (case, i, expected, list(position), list(angle))
                l.rally_spark_pose(C.byref(spark), position, angle)
                for j in range(3):
                    error = abs(position[j]-expected[j])
                    angular_error = abs((angle[j]-expected[j+3]+1024)%2048-1024)
                    integer_error = max(integer_error, error, angular_error)
                    assert max(error, angular_error)<=1
                integer_pose_checks += 1
            updates += 1
    print(name, integer_pose_checks, 'active poses', flush=True)
    return dict(emit_cases=1200, update_cases=updates, max_errors=maximum,
                active_poses=integer_pose_checks, max_pose_error=integer_error,
                reference_image_sha256=hashlib.sha256(image).hexdigest())

names = ['STARTH','START65L','START65H'] if a.software_family else []
if a.include_3dfx:
    names.append('rally-3dfx')
entries = (0x23378, 0x24c5c, 0x3f380, 0x3f3ac)
rows = {name: verify(name, blob, addresses)
        for name, blob, addresses in collision_profiles(a.image, names, entries)}
(a.output/'results.json').write_text(json.dumps(dict(passed=True, profiles=rows), indent=2)+'\n')
