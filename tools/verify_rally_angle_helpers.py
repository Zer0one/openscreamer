"""Execute Rally's look-at, half-turn and angular easing routines on known inputs."""
import argparse
import ctypes as C
import hashlib
import json
import math
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EBX
from rally_f0_page_routes import decode, profiles, read
from verify_rally_car import Original
from verify_rally_textured_clip import vertex_segments

FLOAT3 = C.c_float * 3
INT3 = C.c_int * 3
WRAP = '''
#include "screamerrally/sr_sim_angles.h"
#include "screamerrally/sr_menu_state.h"
float replay_turn(unsigned version,float a,float b){return rally_physics_difference(rally_private_physics(version),a,b);}
float turn(float a,float b){return rally_angle_difference(a,b);}
float ease(float a,float b,float k){return rally_angle_ease(a,b,k);}
void look(float out[3],int target[3],int eye[3]){rally_look_angles(out,target,eye);}
'''


def floats(data):
    return struct.pack('<f', data)


def targets(seed, count):
    rng = random.Random(seed)
    extreme = (0, 1, -1, 46340, 46341, -46341, 65536, 1000000000, -2147483648, 2147483647)
    for x in extreme:
        for y in (0, -99, 99, x):
            for z in (0, 1, x):
                yield (0,0,0), (x,y,z)
    for i in range(count):
        radius = (17000,60000,1000000000)[i%3]
        yield tuple(rng.randint(-radius,radius) for _ in range(3)), tuple(rng.randint(-radius,radius) for _ in range(3))


def angles():
    pi = C.c_float(math.pi).value
    for a in (pi, -pi, 0., 2*pi, -2*pi):
        for b in (-pi, pi, 0., 2**-26, -2**-26, 2**-23, -2**-23):
            yield a,b
    rng = random.Random(29)
    for _ in range(320):
        yield C.c_float(rng.uniform(-20,20)).value,C.c_float(rng.uniform(-20,20)).value


def compare(name, profile, native, references):
    image = Path(profile['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest() == profile['image_sha256']
    machine = Original(image)
    vertex_segments(machine)
    owners = read('callback-closure/' + name + '-functions')
    def owner(key):
        row, = [r for r in owners if r['candidate_sha256'] == references[key]['candidate_sha256']]
        return int(row['entry'],16), row
    if name == 's2':
        look = 0x338a1  # last call of the travel camera, 0x135b6
    else:
        look, _ = owner('look')
    # The Watcom domain handler initializes its return, prints the error,
    # sets errno, then loads that return. Silence only the DOS stderr writer.
    pattern = bytes.fromhex('8b53048b03e8')
    assert image.count(pattern) == 1
    call = image.index(pattern) + 5
    printer = next(decode.disasm(image[call:call+5],call)).operands[0].imm
    machine.u.mem_write(printer, b'\xc3')
    out = FLOAT3()
    count = exact = 0
    worst = 0.
    for target,eye in targets(0x2ae40,640):
        machine.u.mem_write(machine.KEYS,bytes(INT3(*target)))
        machine.u.mem_write(machine.SETUP,bytes(INT3(*eye)))
        machine.u.reg_write(UC_X86_REG_EBX,machine.SETUP)
        machine.run(look,edx=machine.KEYS)
        expected = bytes(machine.u.mem_read(machine.CAR,12))
        native.look(out,INT3(*target),INT3(*eye))
        actual = bytes(out)
        exact += actual == expected
        error = max(abs(a-b) for a,b in zip(out,struct.unpack('<3f',expected)))
        if name != 's2':
            assert actual == expected,(name,target,eye,list(out),struct.unpack('<3f',expected))
        worst = max(worst,error)
        count += 1
    report = dict(look=hex(look), look_cases=count, look_exact=exact, maximum_angle_error=worst)
    if name == 's2':return report
    turn, _ = owner('turn')
    ease, row = owner('ease')
    table = int(row['relocated_operands'][0]['target'],16)
    machine.i(table,machine.KEYS)
    # Store x87 ST(0) after RET 8; leave the original return value untouched.
    sink = 0x290000
    machine.u.mem_write(sink,b'\xd9\x1d'+struct.pack('<I',machine.CAR)+b'\xc3')
    def returned(a,b):
        machine.u.mem_write(machine.STACK+4,struct.pack('<2fI',a,b,machine.RET))
        machine.run(turn)
        machine.u.emu_start(sink,sink+6,count=1)
        return machine.getf(machine.CAR)
    checks=half=0
    for a,b in angles():
        expected=returned(a,b)
        assert floats(expected)==floats(native.turn(a,b)),(name,'turn',a,b,expected,native.turn(a,b))
        old=C.c_float(a-b).value
        if abs(old)==C.c_float(math.pi).value and expected*old<0:half+=1
        pi = C.c_float(math.pi).value
        historical = old
        while historical > pi:
            historical = C.c_float(historical - 2*pi).value
        while historical < -pi:
            historical = C.c_float(historical + 2*pi).value
        for version in range(5,14):
            want = expected if version >= 11 else historical
            assert floats(native.replay_turn(version,a,b)) == floats(want),(name,version,a,b)
        for k in (0.,.25,.875,1.):
            machine.f(machine.CAR,a)
            machine.f(machine.KEYS+36,k)
            machine.u.mem_write(machine.STACK+4,struct.pack('<fi',b,9))
            machine.run(ease)
            assert floats(machine.getf(machine.CAR))==floats(native.ease(a,b,k)),(name,'ease',a,b,k)
            checks+=1
    report.update(turn=hex(turn),ease=hex(ease),turn_cases=checks//4,ease_cases=checks,half_turn_reversals=half,private_replay_cases=checks//4*9)
    return report


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    base=read('callback-closure/rally-functions')
    refs={k:next(row for row in base if row['entry']==a)
          for k,a in [('look','0x2ae40'),('turn','0x14310'),('ease','0x10110')]}
    with tempfile.TemporaryDirectory() as tmp:
        lib=Path(tmp)/'angles.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src','-x','c','-','-o',lib],
                       input=WRAP,text=True,check=True)
        native=C.CDLL(str(lib))
        native.look.argtypes=[C.POINTER(C.c_float),C.POINTER(C.c_int),C.POINTER(C.c_int)]
        native.replay_turn.argtypes=[C.c_uint,C.c_float,C.c_float]
        native.replay_turn.restype=C.c_float
        for name,n in [('turn',2),('ease',3)]:
            fn=getattr(native,name);fn.argtypes=[C.c_float]*n;fn.restype=C.c_float
        result={n:compare(n,p,native,refs) for n,p in profiles.items()}
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print(result)
