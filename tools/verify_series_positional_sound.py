#!/usr/bin/env python3
"""Compare S2 and Rally positional sound driver requests at matched listener and vehicle inputs."""
import argparse
from ctypes import CDLL, POINTER, Structure, byref, c_float, c_int
from hashlib import sha256
import json
from pathlib import Path
import random
import struct
import subprocess
from tempfile import TemporaryDirectory

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_EIP, UC_X86_REG_ESP
from verify_rally_car import Original


class Levels(Structure):
    _fields_ = [(name, c_int) for name in ('frequency', 'volume', 'pan')]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    image = args.image.read_bytes()
    digest = sha256(image).hexdigest()
    profiles = {
        '1a6934a28b5071ca8c1d47656bd1235bf9ebf7f62fec6082b696c27ddeb29152': ('Rally indexed high', 0xa97a8, 0xceb0c, 0xce99a, 0xce6b4, 0xce89e),
        '1159d916e25ee25fbac2ce9373ed258e5a64e59a45adc016aac906cd615744d0': ('Rally 65K low', 0xc19f8, 0xe6dbc, 0xe6c4a, 0xe6964, 0xe6b4e),
        'bf6d09b13dc16cd2e01154a22df3325d759637f4e84deada3e76301abf987b80': ('Rally 65K high', 0xc1e78, 0xe62ac, 0xe613a, 0xe5e54, 0xe603e),
        'cd437a8a46f150ff828561f12815482e652b8afb92524219d82ae6764904415b': ('S2 Italian', 0xaf078, 0xd031c, 0xd01aa, 0xcfec4, 0xd00ae),
        '87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67': ('Rally software', 0xa9278, 0xcf5dc, 0xcf46a, 0xcf184, 0xcf36e),
        'a1a839720b3e73381655e7c0db6b3b227935ce4a154e6f2457217645e8597154': ('Rally 3Dfx', 0xba618, 0xd86f8, 0xd8586, 0xd82a0, 0xd848a),
        'fa6da6456248466ef558196c409af391f38260bb71e493b2c3d326d28ae868cb': ('S2 indexed', 0xaf338, 0xd05dc, 0xd046a, 0xd0184, 0xd036e),
        '51dd803563fd55f36e93b55efe9704ee6deb5f2059f7f09ffd52893c7151f328': ('S2 65K', 0xcdf38, 0xf34fc, 0xf338a, 0xf30a4, 0xf328e),
        '2da7c103cd9d91537f1b23c6fbe14024d71a6084323b41a31217fd5a42f55957': ('S2 3Dfx', 0xbc048, 0xda418, 0xda2a6, 0xd9fc0, 0xda1aa),
    }
    profile, entry, lookup, frequency, volume, pan = profiles[digest]
    engine = 'rally' if profile.startswith('Rally') else 's2'
    original = Original(image)
    mixer, packet = 0x200000, 0x220000
    original.CAR = mixer
    original.i(mixer + 0x6264, 1)
    original.i(mixer + 0xc, 1)
    original.i(mixer + 0x38, 123)
    requests = {}

    def driver(cpu, at, _size, _user):
        stack = cpu.reg_read(UC_X86_REG_ESP)
        if at == lookup:
            cpu.reg_write(UC_X86_REG_EAX, 123)
        else:
            requests[at] = cpu.reg_read(UC_X86_REG_EBX)
        cpu.reg_write(UC_X86_REG_ESP, stack + 4)
        cpu.reg_write(UC_X86_REG_EIP, original.geti(stack))

    for address in (lookup, frequency, volume, pan):
        original.u.hook_add(UC_HOOK_CODE, driver, begin=address, end=address)

    seed = random.Random(0xa9278)
    tested = 0
    folder = {'s2': 'screamer2', 'rally': 'rally'}[engine]
    with TemporaryDirectory() as temp:
        wrapper = Path(temp) / 'levels.c'
        wrapper.write_text(f'#include "{folder}/{engine}_sound_position.h"\n'
                           f'{engine}_voice_levels measure(float *p,int x,int z,float h,int range,float oct,int f,int v)'
                           '{return '+engine+'_positional_sound(p,x,z,h,range,oct,f,v);}\n')
        library = wrapper.with_suffix('.dylib')
        subprocess.run(['cc', '-dynamiclib', '-O2', '-ffp-contract=off', '-Iport/src',
                        str(wrapper), '-o', str(library)], check=True)
        measure = CDLL(str(library)).measure
        measure.restype = Levels
        measure.argtypes = [POINTER(c_float), c_int, c_int, c_float, c_int, c_float, c_int, c_int]
        for rate, level in ((10800, 0x3fff), (9200, 0x5fff), (11025, 0x7fff), (8000, 0x3fff)):
            original.i(mixer + 0x50, rate)
            original.i(mixer + 0xc4, level)
            for trajectory in range(32):
                previous = c_float(-1)
                original.f(mixer + 0x6064, -1)
                heading = c_float(seed.uniform(-3.14, 3.14)).value
                for step in range(32):
                    x = 55000 - step * 2450 if trajectory % 2 else -32000 + step * 2300
                    z = trajectory * 310 - 4500
                    reach = 80000 if trajectory % 3 == 0 else 50000
                    if trajectory <= 1:
                        x, z = (0, reach-1, reach, reach+1)[step % 4], 0
                    rpm = c_float(seed.uniform(600, 9000)).value
                    octaves = 0.0 if reach == 80000 else 2.0 * rpm / 9000
                    original.u.mem_write(packet, struct.pack('<iiifiiif', 0, 0, 0, heading, x, z,
                                                              reach, octaves))
                    requests.clear()
                    original.run(entry, edx=packet)
                    measured = measure(byref(previous), x, z, heading, reach, octaves, rate, level)
                    expected = (c_int(requests[frequency]).value, requests[volume] & 0xffff, requests[pan])
                    actual = (measured.frequency, measured.volume, measured.pan)
                    assert actual == expected, (trajectory, step, rate, x, z, actual, expected)
                    assert previous.value == original.getf(mixer + 0x6064)
                    tested += 1
    result = dict(profile=profile, cases=tested, passed=True, original_sha256=digest,
                  compared=['frequency', 'volume', 'pan', 'previous distance'])
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2) + '\n')
    print(result)


if __name__ == '__main__':
    main()
