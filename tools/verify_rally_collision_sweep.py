#!/usr/bin/env python3
"""Compare complete Rally software collision sweeps with the native solver.

The original sound and particle calls are recorded at their service boundaries.
Requires a relocated local image, decoded car data and the F0 correspondence
tables for additional profiles. Run from the checkout root.
"""
import argparse
from collections import Counter
import ctypes as C
import hashlib
import json
from pathlib import Path
import random
import struct
import subprocess

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EBX, UC_X86_REG_EBP, UC_X86_REG_EDX,
                               UC_X86_REG_EIP, UC_X86_REG_ESI, UC_X86_REG_ESP)

from verify_rally_car import Damage, Original


class Event(C.Structure):
    _fields_ = [('fraction', C.c_float), ('edge_share', C.c_float),
                ('point', C.c_float*3), ('velocity', C.c_float*3), ('impulse', C.c_float),
                ('a', C.c_int), ('b', C.c_int), ('corner', C.c_int), ('edge', C.c_int),
                ('affected', C.c_uint), ('sample', C.c_int)]


def collision_profiles(base_image, names, entries=(0x18408, 0x1f484, 0x221e0, 0x23378, 0xa8b64, 0x21b00, 0x22bfc)):
    baseline = base_image.read_bytes()
    assert hashlib.sha256(baseline).hexdigest() == '87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
    yield 'STARTL', baseline, {}
    if names:
        from rally_f0_replays import indexed, profiles, read
        source = indexed('rally')
        for name in names:
            image = Path(profiles[name]['image']).read_bytes()
            assert hashlib.sha256(image).hexdigest() == profiles[name]['image_sha256']
            matches = read('callback-closure/rally--' + name + '-bodies')['matches']
            target = indexed(name)
            addresses = {}
            for entry in entries:
                match = matches[hex(entry)]
                assert match['external_control_operands'] == match['independently_paired_callees']
                pc = int(match['target'], 16)
                addresses[entry] = pc
                left, right = source[entry], target[pc]
                assert left['candidate_sha256'] == right['candidate_sha256']
                for a, b in zip(left['relocated_operands'], right['relocated_operands'], strict=True):
                    assert a['at'] == b['at']
                    old, new = int(a['target'], 16), int(b['target'], 16)
                    assert addresses.setdefault(old, new) == new
            yield name, image, addresses


def damage_boundaries(ref, mapped, native):
    cases = 0
    for side in range(4):
        wheel = (side+1) % 4
        for start, share, impact in ((1, 1, 1999), (1, 1, 2000), (1, 1, 2001),
                                     (.5, 0, 9999), (.5, 0, 10000), (.5, 0, 10001),
                                     (-250000, 7, 10000), (-250000, 1, 2147483648),
                                     (0, .5, 25000000), (0, 1, 2147483648)):
            for mode, enabled in ((0, 1), (0x80, 1), (0, 0)):
                d = Damage()
                d.look = 1
                d.body[side] = start
                d.spring_rate[:] = [40]*4
                ref.u.mem_write(ref.CAR, bytes(0xcc8))
                ref.f(ref.CAR+0x1c+4*side, start)
                ref.i(ref.CAR+0xb8, d.look)
                for j in range(4):
                    ref.i(ref.CAR+0x59c+0x70*j, 40)
                ref.i(mapped(0x132a28), mode)
                ref.i(mapped(0x132a6c), enabled)
                ref.i(mapped(0x132a64), 0)
                ref.f(mapped(0x11e3fc), 1)
                ref.u.reg_write(UC_X86_REG_EBX, wheel)
                ref.f(ref.STACK+4, share)
                ref.f(ref.STACK+8, impact)
                ref.run(mapped(0x18408), edx=side)
                if enabled and not mode:
                    assert native.rally_damage_apply(C.byref(d), side, wheel, share, impact, 1)
                assert d.look == ref.geti(ref.CAR+0xb8) and d.engine == ref.getf(ref.CAR+8)
                for j in range(4):
                    assert d.wheel[j] == ref.getf(ref.CAR+0xc+4*j)
                    assert d.body[j] == ref.getf(ref.CAR+0x1c+4*j)
                    assert d.spring_rate[j] == ref.geti(ref.CAR+0x59c+0x70*j)
                cases += 1
    return cases


def audio_boundaries(ref, mapped, sounds):
    bp = 0x260000
    ref.u.reg_write(UC_X86_REG_EBP, bp)
    ref.u.reg_write(UC_X86_REG_ESI, ref.CAR)
    ref.i(ref.CAR, 0)
    ref.i(bp-0xda, 0)
    ref.i(bp-0x15e, 1)
    count = 0
    for wall in (False, True):
        owner, start, stop = (0x221e0, 0x22b67, 0x22bde) if wall else (0x1f484, 0x21078, 0x21142)
        delta = mapped(owner)-owner
        thresholds = ((500, None), (500.25, 12), (4000, 12), (4000.25, 13),
                      (10000, 13), (10000.25, 14)) if wall else (
                          (0, 15), (5000.75, 15), (5001, 16), (10000.75, 16), (10001, 17),
                          (25000000, 17), (2147483648, 15), (4294967296, 15))
        for speed, sample in thresholds:
            for listener in (0, 1, 2):
                for mode in (0, 0x80):
                    for retry in (0, 1):
                        ref.i(mapped(0x1207f0), listener)
                        ref.i(mapped(0x132a28), mode)
                        ref.i(mapped(0x11e4d0), retry)
                        ref.f(bp+0x72, speed)
                        for off, value in ((0x3ee, speed), (0x3f2, 0), (0x3ea, 0)):
                            ref.f(bp-off, value)
                        sounds.clear()
                        ref.run(start+delta, stop+delta)
                        audible = not mode and (listener == 0 if wall else listener < 2 and not retry)
                        assert sounds == ([sample] if audible and sample is not None else [])
                        count += 1
    return count


def verify(name, image, addresses, native, state):
    def mapped(pc):
        return addresses[pc] if addresses else pc

    ref = Original(image)
    ref.CAR = 0x240000
    sounds, sparks = [], []

    def callback(u, addr, size, user):
        if addr == mapped(0xa8b64):
            sounds.append(u.reg_read(UC_X86_REG_EDX))
        else:
            sparks.append(addr)
        sp = u.reg_read(UC_X86_REG_ESP)
        u.reg_write(UC_X86_REG_EIP, ref.geti(sp))
        u.reg_write(UC_X86_REG_ESP, sp+12)

    for addr in (mapped(0x23378), mapped(0xa8b64)):
        ref.u.hook_add(UC_HOOK_CODE, callback, begin=addr, end=addr)
    damage_cases = damage_boundaries(ref, mapped, native)
    audio_cases = audio_boundaries(ref, mapped, sounds)
    entry, result = 0x270100, 0x270000
    ref.u.mem_write(entry, b'\xe8'+struct.pack('<i', mapped(0x1f484)-(entry+5))
                    + b'\xd9\x1d'+struct.pack('<I', result)+b'\xc3')
    ref.i(mapped(0x132a64), 0)
    ref.f(mapped(0x11e3fc), 1)
    maximum, totals = {}, Counter()
    rng = random.Random(123116)
    for case in range(2000):
        count = rng.randrange(2, 5)
        values = (C.c_float*(count*8))()
        for n in range(count):
            x, z, yaw = rng.uniform(-1000, 1000), rng.uniform(-1000, 1000), rng.uniform(-3.14, 3.14)
            values[n*8:n*8+8] = [x+rng.uniform(-800, 800), z+rng.uniform(-800, 800), x, z,
                                  yaw+rng.uniform(-.2, .2), yaw, rng.uniform(1, 80), 0]
        attract, enabled, retry, listener = case % 3 == 1, case % 5 != 1, case % 4 == 0, case % count
        before, after = C.create_string_buffer(count*0xcc8), C.create_string_buffer(count*0xcc8)
        event = Event()
        assert native.sweep_fixture(state, values, count, before, after, C.byref(event), enabled and not attract)
        base = mapped(0x11906c)
        ref.u.mem_write(base, before.raw[:count*0xcc8])
        for n in range(count):
            ref.i(base+n*0xcc8, n)
        for addr, value in ((0x132908, count), (0x132a28, 0x80 if attract else 0),
                            (0x132a6c, enabled), (0x11e4d0, retry), (0x1207f0, listener)):
            ref.i(mapped(addr), value)
        sounds.clear()
        sparks.clear()
        ref.run(entry, max_instructions=2000000)
        expected = ref.getf(result)
        assert event.fraction == expected, (name, case, event.fraction, expected)
        assert len(sparks) == int(event.fraction < 2)
        audible = event.affected & (1 << listener) and not attract and not retry
        assert sounds == ([event.sample] if audible else []), (name, case, event.sample, sounds)
        totals['hits'] += len(sparks)
        totals['attract_hits'] += len(sparks) if attract else 0
        for sample in sounds:
            totals[f'sample_{sample}'] += 1
        for n in range(count):
            record = n*0xcc8
            rounded = [0x4d8, 0x4dc, 0x4e0]+[0x5a4+w*0x70 for w in range(4)]
            exact = [0xb8]+[0x59c+w*0x70 for w in range(4)]
            for off in rounded+exact:
                actual = struct.unpack_from('<i', after, record+off)[0]
                assert actual == ref.geti(base+record+off), (name, case, n, hex(off))
            for off in [8, 12, 16, 20, 24, 28, 32, 36, 40, 0x4e4, 0x4e8, 0x4ec]+[0x514+4*k for k in range(24)]+[0x588+w*0x70 for w in range(4)]:
                actual = struct.unpack_from('<f', after, record+off)[0]
                err = abs(actual-ref.getf(base+record+off))
                maximum[hex(off)] = max(maximum.get(hex(off), 0), err)
                assert err == 0, (name, case, n, hex(off), err)
    assert all(totals[k] for k in ('attract_hits', 'sample_15', 'sample_16', 'sample_17'))
    print(name, dict(totals), flush=True)
    return dict(cases=2000, damage_boundaries=damage_cases, original_audio_branches=audio_cases,
                **totals, max_errors=maximum, reference_image_sha256=hashlib.sha256(image).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', required=True, type=Path)
    parser.add_argument('--data', required=True, type=Path)
    parser.add_argument('--output', type=Path, default=Path('build/verification/rally-collision-sweep'))
    parser.add_argument('--software-family', action='store_true')
    parser.add_argument('--include-3dfx', action='store_true', help='exercise the shared simulation in STRT3FX')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    results = args.output/'results.json'
    results.unlink(missing_ok=True)
    lib = args.output.resolve()/'collision.dylib'
    subprocess.run(['cc', '-dynamiclib', '-O2', '-ffp-contract=off', '-Iport/src', '-Iport/tests',
                    'port/src/screamerrally/sr_sim_car.c', 'port/src/screamerrally/sr_sim_drive.c', 'port/src/screamerrally/sr_sim_collision.c',
                    'port/tests/rally_collision_bridge.c', '-o', str(lib)], check=True)
    native = C.CDLL(str(lib))
    native.create.restype = C.c_void_p
    native.create.argtypes = [C.c_void_p, C.c_size_t]*3+[C.c_int]
    native.rally_damage_apply.argtypes = [C.POINTER(Damage), C.c_int, C.c_int]+[C.c_float]*3
    native.sweep_fixture.argtypes = [C.c_void_p, C.POINTER(C.c_float), C.c_int, C.c_void_p,
                                     C.c_void_p, C.POINTER(Event), C.c_int]
    assets = []
    for path in ('GAME/CARS.DTR', 'MAP1/MAP1DAT.DTR', 'CARS101/AUTO1.3DX'):
        data = (args.data/path).read_bytes()
        assets.extend((data, len(data)))
    state = native.create(*assets, 0)
    assert state
    names = ['STARTH', 'START65L', 'START65H'] if args.software_family else []
    if args.include_3dfx:
        names.append('rally-3dfx')
    rows = {name: verify(name, image, addresses, native, state)
            for name, image, addresses in collision_profiles(args.image, names)}
    results.write_text(json.dumps(dict(passed=True, profiles=rows), indent=2)+'\n')


if __name__ == '__main__':
    main()
