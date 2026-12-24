"""Compare the speed limit applied after a contact (0x1b6c0) with the original programs, bit for bit."""
import argparse
import ctypes as C
import hashlib
import json
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from verify_rally_car import Body, Original
from verify_rally_collision_sweep import collision_profiles

FIELDS = [('corner', 0x514), ('previous_corner', 0x770), ('velocity', 0x544), ('previous_velocity', 0x7a0)]


def verify(image, addresses, lib):
    pc = lambda addr: addresses[addr] if addresses else addr
    original = Original(image)
    car = original.CAR
    rng = random.Random(241226)
    limited = 0
    for case in range(4000):
        b = Body()
        b.width, b.length, b.correction_time = 1800, 2800, .3
        step = rng.choice([.01, .02, .04, .05])
        # Half of the cars were slower than the fixed limit of 3330.
        speed = rng.uniform(0, 4000) if case % 2 else rng.uniform(3000, 16000)
        course = [rng.uniform(-1, 1), rng.uniform(-.2, .2), rng.uniform(-1, 1)]
        size = sum(v*v for v in course)**.5
        for k in range(3):
            b.position[k] = rng.randrange(-120000, 120000)
            b.previous_position[k] = b.position[k]+rng.randrange(-300, 300)
            b.angle[k] = rng.uniform(-3, 3)
        b.previous_heading = b.angle[1]+rng.uniform(-.1, .1)
        for j in range(4):
            ratio = rng.uniform(.98, 1.02) if case % 3 else rng.uniform(.5, 2)
            for k in range(3):
                b.previous_velocity[j][k] = course[k]/size*speed
                b.previous_corner[j][k] = b.position[k]+rng.randrange(-1400, 1400)+rng.random()
                b.corner[j][k] = b.previous_corner[j][k]+course[k]/size*speed*ratio*step
        original.u.mem_write(car, bytes(0xcc8))
        for k in range(3):
            original.i(car+0x4d8+4*k, b.position[k])
            original.i(car+0x734+4*k, b.previous_position[k])
            original.f(car+0x4e4+4*k, b.angle[k])
        original.f(car+0x744, b.previous_heading)
        original.f(car+0x34, b.correction_time)
        original.f(pc(0x135d10), step)
        for name, off in FIELDS:
            for j in range(4):
                for k in range(3):
                    original.f(car+off+12*j+4*k, getattr(b, name)[j][k])
        before = bytes(b.corner)
        original.run(pc(0x1b6c0))
        assert lib.rally_body_motion(C.byref(b), step)
        limited += bytes(b.corner) != before
        for name, off in FIELDS:
            assert bytes(getattr(b, name)) == bytes(original.u.mem_read(car+off, 48)), (case, name)
        for name, off in [('speed', 0x500), ('direction', 0x508), ('slope', 0x50c), ('turn_rate', 0x44), ('slip', 0x4d4)]:
            assert getattr(b, name) == original.getf(car+off), (case, name)
        assert list(b.position) == list(struct.unpack('<3i', original.u.mem_read(car+0x4d8, 12))), (case, 'position')
    assert limited > 1000
    return dict(cases=4000, limited=limited, image_sha256=hashlib.sha256(image).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--all-programs', action='store_true')
    args = parser.parse_args()
    names = ['STARTH', 'START65L', 'START65H', 'rally-3dfx'] if args.all_programs else []
    with tempfile.TemporaryDirectory() as tmp:
        dll = Path(tmp)/'body.dylib'
        subprocess.run(['cc','-Iport/src', '-dynamiclib', '-O2', '-ffp-contract=off', 'port/src/screamerrally/sr_sim_car.c', '-o', dll], check=True)
        lib = C.CDLL(str(dll))
        lib.rally_body_motion.argtypes = [C.POINTER(Body), C.c_float]
        reports = {}
        for name, image, addresses in collision_profiles(args.image, names, (0x1b6c0,)):
            reports[name] = verify(image, addresses, lib)
            print(name, reports[name], flush=True)
    args.output.mkdir(parents=True, exist_ok=True)
    (args.output/'results.json').write_text(json.dumps(reports, indent=2)+'\n')


if __name__ == '__main__':
    main()
