"""Compare the Rally wheel publisher against x86 rotations and all blocks of recorded DOS vehicles."""
import argparse
import ctypes as C
import json
import math
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from types import SimpleNamespace

from rally_f0_replays import indexed, match
from rally_menu_fixups import profiles
from verify_rally_body_pose import WRAPPER
from verify_rally_car import Original

INT3 = C.c_int * 3
INT6 = C.c_int * 6
FLOAT3 = C.c_float * 3


def wheel(lib, role, spin, steering, anchor=(0, 0, 0), bump=0):
    angles, position = INT3(), INT3()
    lib.rally_wheel_block_pose(role, FLOAT3(*anchor), bump, spin, steering, angles, position)
    return list(angles) + list(position)


def original_angles(lib, name):
    dos = Original(Path(profiles[name]['image']).read_bytes())
    entry = match(SimpleNamespace(functions=indexed(name)), indexed('rally'), 0x103d8, {})
    # The publisher independently quantizes spin and steering before its Euler conversion.
    rng = random.Random(44)
    cases = [(spin, steer) for steer in (0, 1, -1, 50, -128, 255, -256, 511, 512, 1024)
             for spin in (0, 1, 255, 511, 512, 513, 768, 1024, 1536, 2047)]
    cases += [(rng.randrange(-8192, 8192), rng.randrange(-260, 261)) for _ in range(2500)]
    for spin, steer in cases:
        phases = [C.c_float((i + .125) * math.pi / 1024).value for i in (spin, steer)]
        turns = [int(i * 1024 * .31830987334251404) & 2047 for i in phases] + [0]
        for j, angle in enumerate(turns):
            dos.f(dos.SETUP + 4*j, angle * 3.1415927410125732 / 1024)
        dos.run(entry, edx=dos.SETUP)
        expected = [int(dos.getf(dos.CAR + 4*j) * 1024 * .31830987334251404) & 2047 for j in range(3)]
        actual = wheel(lib, 0x10, *phases)[:3]
        assert actual == expected, (name, turns, actual, expected)
    return dict(entry=hex(entry), inputs=len(cases))


def publications(lib, root, model):
    mesh = model.read_bytes()
    count, = struct.unpack_from('<I', mesh, 20)
    roles = {name: ((0x20 if i % 2 else 0x10) + i//2)
             for i, name in enumerate(('flx', 'fli', 'blx', 'rli', 'frx', 'fri', 'brx', 'rri'))}
    blocks = []
    for i in range(count):
        obj, = struct.unpack_from('<I', mesh, 24 + 4*i)
        bind, = struct.unpack_from('<I', mesh, obj + 12)
        name = mesh[obj+104:obj+120].split(b'\0')[0].decode('ascii')
        blocks.append((roles.get(name), list(struct.unpack_from('<3i', mesh, bind+16))))
    report = {}
    files = sorted(root.glob('*/poses.json'))
    assert files
    for path in files:
        rows = json.loads(path.read_text())
        matrices = 0
        for row in rows:
            inputs = row['wheel_inputs']
            assert len(row['children']) == count
            for index, (role, bind) in enumerate(blocks):
                if role is None:
                    block = [int(f*1024*.31830987334251404) & 2047 for f in row['block_lean']]
                    block = [block[0], 0, block[1], bind[0], bind[1]+row['body_height'], bind[2]]
                else:
                    w = role & 3
                    block = wheel(lib, role, inputs['spins'][w], inputs['steer'], inputs['anchors'][w], inputs['bumps'][w])
                child = row['children'][index]
                assert block == child['pose'], (path, row['record'], index, block, child['pose'])
                m = (C.c_int*12)()
                lib.pose(INT6(*row['pose'][2:8]), INT6(*row['camera_draw']), INT6(*block), m)
                assert list(m) == child['matrix'], (path, row['record'], index)
                eye = INT3()
                lib.eye_position(INT6(*row['pose'][2:8]), INT6(*row['camera_draw']), INT6(*block), eye)
                assert list(eye) == child['inverse'][9:], (path, row['record'], index, list(eye))
                matrices += 1
        report[path.parent.name] = dict(records=[r['record'] for r in rows], matrices=matrices)
    return report


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for key in ('references', 'model', 'output'):
        p.add_argument('--'+key, type=Path, required=True)
    args = p.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        source = root/'transform.c'
        source.write_text(WRAPPER + """
void eye_position(const int *actor, const int *eye, const int *block, int *out)
{
    rally_rotation body = rally_rotation_make(actor+3);
    int relative[3];
    for(int i=0;i<3;i++) relative[i]=actor[i]-eye[i+3];
    rally_block_eye(&body,relative,block+3,block,out);
}
""")
        libfile = root/'wheel.dylib'
        subprocess.run(['cc', '-dynamiclib', '-O2', '-ffp-contract=off', '-Iport/src', source,
                        'port/src/screamerrally/sr_sim_car.c', 'port/src/screamerrally/sr_sim_drive.c', '-o', libfile], check=True)
        lib = C.CDLL(str(libfile))
        lib.rally_wheel_block_pose.argtypes = [C.c_int, C.POINTER(C.c_float), C.c_int, C.c_float, C.c_float,
                                               C.POINTER(C.c_int), C.POINTER(C.c_int)]
        result = dict(poses=publications(lib, args.references, args.model),
                      originals={n: original_angles(lib, n) for n in ('rally', 'STARTH', 'START65L', 'START65H', 'rally-3dfx')})
    args.output.write_text(json.dumps(result, indent=2)+'\n')
    print(result)
