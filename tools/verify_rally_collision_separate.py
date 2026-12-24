"""Compare candidate order, overlap correction and low-speed spins against the original Rally grid."""
import argparse
from collections import Counter
import ctypes as C
import hashlib
import json
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX

from verify_rally_car import Original
from verify_rally_collision_sweep import Event, collision_profiles


def verify(image, addresses, lib, state):
    pc = lambda addr: addresses[addr] if addresses else addr
    base = pc(0x11906c)
    original = Original(image)
    ordered = []

    def candidate(uc, addr, size, context):
        ordered.append([uc.reg_read(UC_X86_REG_EAX), uc.reg_read(UC_X86_REG_EDX), 0])

    def moved(uc, addr, size, context):
        ordered[-1][2] = 1

    # The conditional jump skips both corner writes and spin when depth <= 0.
    start = pc(0x1d1bc)
    first_write = start + (0x1e215 - 0x1d1bc)
    assert image[first_write-6:first_write-4] == b'\x0f\x83'
    original.u.hook_add(UC_HOOK_CODE, candidate, begin=start, end=start)
    original.u.hook_add(UC_HOOK_CODE, moved, begin=first_write, end=first_write)
    rng = random.Random(123116)
    counts = Counter()
    max_error = 0
    trace = (C.c_int*45)()
    for case in range(2000):
        count = rng.randrange(2, 7)
        values = (C.c_float*(count*8))()
        for i in range(count):
            crowded = case % 5 == 0
            radius = 320 if crowded else 1300
            x,z = (rng.uniform(-radius,radius) for _ in range(2))
            yaw = rng.uniform(-3.14,3.14)
            height = rng.uniform(-240,240) if crowded else rng.uniform(-1500,1500)
            speed = rng.uniform(0,4.99) if crowded else rng.uniform(1,80)
            values[i*8:i*8+8] = (x,z,x+rng.uniform(-500,500),z+rng.uniform(-500,500),
                                  yaw,yaw+rng.uniform(-.2,.2),speed,height)
        before, after = (C.create_string_buffer(count*0xcc8) for _ in range(2))
        event = Event()
        assert lib.separate_fixture(state,values,count,before,after,C.byref(event))
        original.u.mem_write(base,before.raw)
        original.i(pc(0x132908),count)
        ordered.clear()
        original.run(pc(0x1e5d8),max_instructions=3000000)
        n = lib.read_separation_calls(trace)
        native = [list(trace[3*i:3*i+3]) for i in range(n)]
        assert native == ordered, (case, native, ordered)
        assert sum(row[2] for row in ordered) == event.affected
        counts['cases'] += 1
        counts['candidates'] += n
        counts['rejected_by_distance'] += count*(count-1)//2-n
        counts['separations'] += event.affected
        counts['multiple_separations'] += event.affected>1
        for i in range(count):
            offset = i*0xcc8
            ref = bytes(original.u.mem_read(base+offset,0xcc8))
            spin = struct.unpack_from('<i',ref,0x58)[0]
            assert spin == struct.unpack_from('<i',after,offset+0x58)[0], (case,i,spin)
            counts['spins'] += spin != 0
            for field in [0x54]+[off+k*4 for off in (0x514,0x770,0x544) for k in range(12)]:
                got = struct.unpack_from('<f',after,offset+field)[0]
                want = struct.unpack_from('<f',ref,field)[0]
                err = abs(got-want)
                assert err == 0, (case,i,hex(field),got,want)
                max_error = max(max_error,err)
            # All remaining bytes, including body position and damage, should be untouched.
            for off,end in ((0,0x54),(0x5c,0x514),(0x544,0x770),(0x7a0,0xcc8)):
                assert ref[off:end] == before.raw[offset+off:offset+end], (case,i,off)
    assert all(counts.values()) and counts['spins'] and counts['multiple_separations']
    return dict(counts=counts,max_error=max_error,image_sha256=hashlib.sha256(image).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image',type=Path,required=True)
    parser.add_argument('--data',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--software-family',action='store_true')
    parser.add_argument('--include-3dfx',action='store_true')
    args = parser.parse_args()
    reports = {}
    with tempfile.TemporaryDirectory() as tmp:
        dll = Path(tmp)/'separate.dylib'
        subprocess.run(['cc','-dynamiclib','-DRALLY_TEST_SEPARATION','-O2','-ffp-contract=off','-Iport/src',
                        '-Iport/tests','port/src/screamerrally/sr_sim_car.c','port/src/screamerrally/sr_sim_drive.c','port/src/screamerrally/sr_sim_collision.c',
                        'port/tests/rally_collision_bridge.c','-o',dll],check=True)
        lib = C.CDLL(str(dll))
        lib.create.restype = C.c_void_p
        lib.create.argtypes = [C.c_void_p,C.c_size_t]*3+[C.c_int]
        lib.separate_fixture.argtypes = [C.c_void_p,C.POINTER(C.c_float),C.c_int,C.c_void_p,C.c_void_p,C.POINTER(Event)]
        lib.read_separation_calls.argtypes = [C.POINTER(C.c_int)]
        assets = []
        for name in ('GAME/CARS.DTR','MAP1/MAP1DAT.DTR','CARS101/AUTO1.3DX'):
            data = (args.data/name).read_bytes()
            assets.extend([data,len(data)])
        state = lib.create(*assets,0)
        assert state
        names = ['STARTH','START65L','START65H'] if args.software_family else []
        if args.include_3dfx:
            names.append('rally-3dfx')
        for name,image,addresses in collision_profiles(args.image,names,(0x1e5d8,0x1d1bc)):
            reports[name] = verify(image,addresses,lib,state)
            print(name,reports[name],flush=True)
    args.output.mkdir(parents=True,exist_ok=True)
    (args.output/'results.json').write_text(json.dumps(reports,indent=2)+'\n')


if __name__=='__main__':
    main()
