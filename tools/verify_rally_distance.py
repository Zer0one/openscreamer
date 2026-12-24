#!/usr/bin/env python3
"""Compare Rally's 100-unit path measurement and tracked race distance.
Developer-only x86 oracle; no executable or derived track data is redistributed.
"""
import argparse
import ctypes as C
import hashlib
import json
import random
import struct
import subprocess
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_FPCW
from verify_rally_car import Original

class View(C.Structure):
    _fields_ = [('bytes', C.c_void_p), ('size', C.c_size_t), ('count', C.c_int)]
class Cursor(C.Structure):
    _fields_ = [('progress', C.c_float), ('laps', C.c_int), ('node', C.c_int), ('half', C.c_int), ('share', C.c_float), ('lateral', C.c_float), ('point', C.c_int * 3), ('lap_delta', C.c_int)]
class Metrics(C.Structure):
    _fields_ = [('count', C.c_int), ('cumulative', C.c_int * 4096)]

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--image', type=Path, required=True)
p.add_argument('--data', type=Path, required=True)
p.add_argument('--output', type=Path, default=Path('build/verification/rally-distance'))
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=True)
(a.output / 'results.json').unlink(missing_ok=True)
image = a.image.read_bytes()
digest = hashlib.sha256(image).hexdigest()
assert digest == '87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
lib = a.output.resolve() / 'distance.dylib'
subprocess.run(['cc', '-dynamiclib', '-O2', '-ffp-contract=off', '-fno-fast-math', '-Iport/src', 'port/src/screamerrally/sr_world_path.c', '-o', str(lib)], check=True)
l = C.CDLL(str(lib))
l.rally_path_read.argtypes = [C.c_void_p, C.c_size_t, C.POINTER(View)]
l.rally_path_measure.argtypes = [C.POINTER(View), C.POINTER(Metrics)]
l.rally_path_distance.argtypes = [C.POINTER(Metrics), C.POINTER(Cursor), C.POINTER(C.c_float)]
l.rally_path_track.argtypes = [C.POINTER(View), C.POINTER(Cursor), C.POINTER(C.c_float), C.c_float]
l.rally_path_sample.argtypes = [C.POINTER(View), C.c_int, C.c_int, C.c_float, C.POINTER(C.c_float)]
o = Original(image)
path, nodes, state = 0x1a0000, 0x1b0000, 0x1c0000

def call(entry, distance=None):
    o.i(o.STACK, o.RET)
    if distance is not None:
        o.f(o.STACK + 4, distance)
    o.u.reg_write(UC_X86_REG_ESP, o.STACK)
    o.u.reg_write(UC_X86_REG_EAX, path)
    o.u.reg_write(UC_X86_REG_EDX, state)
    o.u.reg_write(UC_X86_REG_FPCW, 0x127f)
    o.u.emu_start(entry, o.RET, count=100000)
    assert o.u.reg_read(UC_X86_REG_EIP) == o.RET

def skip(u, addr, size, data):
    sp = u.reg_read(UC_X86_REG_ESP)
    ret = struct.unpack('<I', u.mem_read(sp, 4))[0]
    u.reg_write(UC_X86_REG_ESP, sp + 4)
    u.reg_write(UC_X86_REG_EIP, ret)
for addr in [0x1c97c, 0x1cb64]:
    o.u.hook_add(UC_HOOK_CODE, skip, begin=addr, end=addr)

rng = random.Random(161116)
results = []
maximum = 0
for track in range(1, 8):
    b = (a.data / f'MAP{track}/MAP{track}OPP.SPL').read_bytes()
    buf = C.create_string_buffer(b)
    v, m = View(), Metrics()
    assert l.rally_path_read(buf, len(b), C.byref(v))
    assert l.rally_path_measure(C.byref(v), C.byref(m))
    o.i(0x128a4c, path)
    o.i(path, nodes)
    o.i(path + 0x1c, v.count)
    o.u.mem_write(nodes, b[8:])
    o.u.mem_write(state, bytes(0x78))
    call(0x10880)
    seen = set()
    for step in range(1000000):
        previous = o.geti(state + 4)
        call(0x25380, 100.)
        current = o.geti(state + 4)
        if previous != current:
            expected = (step + 1) * 100
            assert m.cumulative[previous] == expected, (track, previous, m.cumulative[previous], expected)
            o.i(nodes + previous * 56 + 52, expected)
            seen.add(previous)
        if previous != 0 and current == 0:
            break
    else:
        raise AssertionError('original path did not wrap')
    assert len(seen) == v.count
    for case in range(200):
        node = rng.randrange(v.count)
        half = rng.randrange(2)
        q = (C.c_float * 3)()
        assert l.rally_path_sample(C.byref(v), node, half, .37, q)
        pos = (C.c_float * 3)(int(q[0]) + rng.randrange(-500, 501), int(q[2]), int(q[1]) + rng.randrange(-500, 501))
        c = Cursor()
        c.laps = rng.randrange(-1, 5)
        c.progress = c.laps * v.count + node + half * .5
        heading = C.c_float(.7)
        o.u.mem_write(o.CAR, bytes(0xcc8))
        o.i(o.CAR + 0x4a8, c.laps)
        o.f(o.CAR + 0x4b8, c.progress)
        o.f(o.CAR + 0x4c4, heading.value)
        for k in range(3):
            o.i(o.CAR + 0x4d8 + k * 4, int(pos[k]))
        assert l.rally_path_track(C.byref(v), C.byref(c), pos, heading)
        o.run(0x146f8, max_instructions=1000000)
        distance = C.c_float()
        assert l.rally_path_distance(C.byref(m), C.byref(c), C.byref(distance))
        error = abs(distance.value - o.getf(o.CAR + 0x4bc))
        maximum = max(maximum, error)
        assert error <= .5, (track, case, 'distance', distance.value, o.getf(o.CAR + 0x4bc), error)
    results.append(dict(track=track, nodes=v.count, traversal_steps=step + 1, total_distance=m.cumulative[v.count - 1], tracked_cases=200))
    print('PASS distance track', track, 'nodes', v.count, 'steps', step + 1, flush=True)
(a.output / 'results.json').write_text(json.dumps(dict(passed=True, reference_image_sha256=digest, tracks=results, maximum_distance_error=maximum, scope='original path sampler/lookahead traversal plus tracking distance; lap/split side effects intercepted; not live integration'), indent=2) + '\n')
print('PASS original path distance; maximum error', maximum)
