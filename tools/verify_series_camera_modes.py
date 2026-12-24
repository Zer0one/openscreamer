#!/usr/bin/env python3
"""Compare original S2/Rally camera helpers with identical explicit state.

Executes original math without hooks. The camera record, body, lean, offsets,
trackside row, timestep and easing table are prescribed. This does not establish
input-dispatch, scene submission, mirror composition or complete race parity.
World coordinates vary widely; camera-to-car distances stay within the original
signed-32-bit squared-distance domain used by S2's look-at routine.
"""
import argparse
import hashlib
import json
from pathlib import Path
import random
import struct
import ctypes as C
import subprocess

from verify_rally_car import Original
from unicorn.x86_const import UC_X86_REG_EIP

PAIRS = [
    ('trackside_fixed', 0x13514, 0x131ec, 1),
    ('trackside_travel', 0x135b6, 0x13248, 1),
    ('trackside_between', 0x13768, 0x1337c, 1),
    ('trackside_orbit', 0x138e8, 0x13474, 1),
    ('trackside_offset', 0x13a8e, 0x135ac, 1),
    ('in_car', 0x13bab, 0x13690, 2),
    ('attached', 0x14200, 0x13bcc, 4),
    ('mirror', 0x13e1a, 0x13928, 5),
]
PINS = {'s2': 'cd437a8a46f150ff828561f12815482e652b8afb92524219d82ae6764904415b',
        'rally': '87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'}

class CameraInput(C.Structure):
    _fields_ = [('position',C.c_int*3),('height_offset',C.c_int),('lateral_offset',C.c_int),
                ('along',C.c_int),('up',C.c_int),('angle',C.c_float*3),('lean',C.c_float*3)]

class CameraPose(C.Structure):
    _fields_ = [('position',C.c_int*3),('angle',C.c_float*3)]


def native_library(directory):
    directory.mkdir(parents=True,exist_ok=True)
    source=directory/'camera-wrapper.c'
    source.write_text('''#include "screamerrally/sr_race_camera.h"
void camera_update(rally_camera_pose *p,const rally_camera_input *i,const float *e,int mode,int changed,int held) {
 if(mode==4)rally_camera_attached(p,i,e,changed,held);
 else rally_camera_in_car(p,i,mode==5);
}
''')
    library=directory.resolve()/'camera.dylib'
    subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src',str(source),'-o',str(library)],check=True)
    f=C.CDLL(str(library)).camera_update
    f.argtypes=[C.POINTER(CameraPose),C.POINTER(CameraInput),C.POINTER(C.c_float),C.c_int,C.c_int,C.c_int]
    return f


def fixtures(count):
    rng = random.Random(0x12874)
    for case in range(count):
        camera, car, body = bytearray(0xb00), bytearray(0xcc8), bytearray(0x80)
        def integers(buffer, offset, values):
            struct.pack_into('<' + 'i' * len(values), buffer, offset, *values)
        def floats(buffer, offset, values):
            struct.pack_into('<' + 'f' * len(values), buffer, offset, *values)
        integers(body, 0, [rng.randrange(-300000, 300000), rng.randrange(-1000, 12000), rng.randrange(-300000, 300000)])
        floats(body, 12, [rng.uniform(-.7, .7), rng.uniform(-7, 7), rng.uniform(-.7, .7)])
        integers(body, 0x1c, [rng.randrange(-60, 100)])
        floats(body, 0x28, [rng.uniform(-80, 250)])
        floats(car, 0xc18, [rng.uniform(-.3, .3), rng.uniform(-.3, .3), rng.uniform(-.3, .3)])
        if case < 16:
            # Include every sign combination: numerical equality hides -0.0.
            floats(body, 12, [-0.0 if case & 1 else 0.0, 0.0, -0.0 if case & 2 else 0.0])
            floats(car, 0xc18, [-0.0 if case & 4 else 0.0, 0.0, -0.0 if case & 8 else 0.0])
        integers(car, 0x218, [rng.randrange(-180, 180)])
        integers(car, 0xc00, [rng.randrange(-500, 500)])
        integers(car, 0xac, [rng.choice([-10, -500, 0, 400]), rng.randrange(300, 800)])
        integers(car, 0x990, [0x270000])
        integers(camera, 0xadc, [0x260000])
        integers(camera, 0x24, [0, -1 if case % 3 == 0 else 0, -1 if case % 2 == 0 else 4, case % 5 == 0])
        floats(camera, 0x38, [rng.uniform(0, 1.05), rng.uniform(0, 1.05)])
        position = struct.unpack_from('<3i', body)
        integers(camera, 0x48, [position[i] + rng.randrange(-5000, 5000) for i in range(3)])
        floats(camera, 0x54, [rng.uniform(-1, 1), rng.uniform(-7, 7), rng.uniform(-1, 1)])
        integers(camera, 0x60, [position[i] + rng.randrange(-6000, 6000) for i in range(3)])
        floats(camera, 0x6c, [rng.uniform(-1, 1), rng.uniform(-7, 7), rng.uniform(-1, 1)])
        floats(camera, 0x7c, [0 if case % 7 == 0 else rng.uniform(-1, 2)])
        yield camera, car, body, struct.pack('<100f', *[rng.uniform(.05, .99) for _ in range(100)]), rng.choice([.02, .04, .1])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--s2-image', type=Path, required=True)
    parser.add_argument('--rally-image', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--cases', type=int, default=1000)
    parser.add_argument('--native', action='store_true')
    args = parser.parse_args()
    if args.cases <= 0:
        raise ValueError('cases must be positive')
    originals = []
    for name, path in [('s2', args.s2_image), ('rally', args.rally_image)]:
        data = path.read_bytes()
        if hashlib.sha256(data).hexdigest() != PINS[name]:
            raise ValueError(f'{name}: reference image mismatch')
        originals.append(Original(data))
    rows = list(fixtures(args.cases))
    native=native_library(args.output.parent) if args.native else None
    report = dict(scope=__doc__, image_sha256=PINS, helpers={})
    for name, s2_entry, rally_entry, view in PAIRS:
        exact, maximum, examples = 0, [0] * 9, []
        native_exact,native_max,native_bit_exact=0,[0]*6,0
        for case, (camera, car, body, easing, step) in enumerate(rows):
            outputs = []
            for original, entry, table, clock in zip(originals, [s2_entry, rally_entry], [0x1240c0, 0x12584c], [0x133350, 0x135d10]):
                original.u.mem_write(original.CAR, bytes(camera))
                original.u.mem_write(0x260000, bytes(car))
                original.u.mem_write(0x270000, bytes(body))
                original.u.mem_write(0x280000, easing)
                original.i(table, 0x280000)
                original.f(clock, step)
                original.i(original.CAR + 0xae4, view)
                try:
                    original.run(entry)
                except Exception as error:
                    raise RuntimeError(f'{name} case {case} entry {entry:#x} at {original.u.reg_read(UC_X86_REG_EIP):#x}') from error
                if bytes(original.u.mem_read(0x260000, len(car))) != bytes(car) or bytes(original.u.mem_read(0x270000, len(body))) != bytes(body):
                    raise AssertionError(f'{name}: unexpected mutation of supplied vehicle state')
                outputs.append(list(struct.unpack('<3i3f', original.u.mem_read(original.CAR + 0x48, 24))) +
                               [original.geti(original.CAR + 0x1c), original.getf(original.CAR + 0x38), original.getf(original.CAR + 0x3c)])
            differences = [abs(a - b) for a, b in zip(*outputs)]
            maximum = list(map(max, maximum, differences))
            exact += not any(differences)
            if any(differences) and len(examples) < 4:
                examples.append(dict(case=case, s2=outputs[0], rally=outputs[1]))
            if native and view in (2,4,5):
                def unpack(fmt,buf,off):return struct.unpack_from('<'+fmt,buf,off)
                inp=CameraInput((C.c_int*3)(*unpack('3i',body,0)),unpack('i',body,0x1c)[0]+unpack('i',car,0x218)[0],
                                unpack('i',car,0xc00)[0],*unpack('2i',car,0xac),
                                (C.c_float*3)(*unpack('3f',body,12)),(C.c_float*3)(*unpack('3f',car,0xc18)))
                pose=CameraPose((C.c_int*3)(*unpack('3i',camera,0x48)),(C.c_float*3)(*unpack('3f',camera,0x54)))
                native(C.byref(pose),C.byref(inp),(C.c_float*100).from_buffer_copy(easing),view,
                       unpack('i',camera,0x2c)[0]!=view,unpack('i',camera,0x30)[0])
                got=list(pose.position)+list(pose.angle)
                error=[abs(a-b) for a,b in zip(got,outputs[1])]
                native_max=list(map(max,native_max,error));native_exact+=not any(error)
                same_bytes=bytes(pose)==bytes(originals[1].u.mem_read(originals[1].CAR+0x48,24))
                native_bit_exact+=same_bytes
                if view in (2,5) and not same_bytes:
                    raise AssertionError((name,case,'native pose differs at the bit level'))
                if any(error[:3]) or max(error[3:])>1e-6:
                    raise AssertionError((name,case,'native',got,'original',outputs[1],error))
        report['helpers'][name] = dict(s2_entry=hex(s2_entry), rally_entry=hex(rally_entry),
                                      cases=len(rows), exact=exact, max_difference=maximum, examples=examples,
                                      fields=['x','height','z','pitch','heading','roll','viewport_rows','phase1','phase2'],
                                      vehicle_state_preserved=True)
        print(name, exact, '/', len(rows), maximum, flush=True)
        if native and view in (2,4,5):
            report['helpers'][name]['native']=dict(cases=len(rows),exact=native_exact,bit_exact=native_bit_exact,max_difference=native_max)
            print('native',name,native_exact,native_max,flush=True)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
