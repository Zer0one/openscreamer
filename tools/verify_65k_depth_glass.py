"""Run the original RGB565 table generators and their depth-mapped glass writers."""
import hashlib
import json
from pathlib import Path
import struct

from unicorn.x86_const import (
    UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EDI, UC_X86_REG_EIP, UC_X86_REG_ES,
    UC_X86_REG_ESP, UC_X86_REG_FS, UC_X86_REG_GDTR, UC_X86_REG_GS,
)
from rally_f0_page_routes import directory, profiles, stack
from rally_f0_replays import Original, STOP
from verify_rally_visibility import descriptor


def dword(data, pos):
    return struct.unpack_from('<I', data, pos)[0]


def half(source, dest):
    return sum(((((source >> shift) & mask) + ((dest >> shift) & mask)) // 2) << shift
               for shift, mask in ((11, 31), (5, 63), (0, 31)))


def verify(image, generator, slots, writer):
    machine = Original.from_image(image, {}).machine
    sp = stack + 0x8000
    machine.mem_write(sp, struct.pack('<If', STOP, 0.5))
    machine.reg_write(UC_X86_REG_ESP, sp)
    machine.emu_start(generator, STOP, count=400_000)
    assert machine.reg_read(UC_X86_REG_EIP) == STOP
    channels = []
    for slot, width, shift in zip(slots, (32, 64, 32), (11, 5, 0), strict=True):
        base = dword(image, dword(image, slot))
        actual = struct.unpack(f'<{width * width}I', machine.mem_read(base, width * width * 4))
        expected = tuple(((s + d) // 2) << shift for d in range(width) for s in range(width))
        assert actual == expected
        channels.append(base)

    gdt = stack + 0xe000
    descriptors = struct.pack('<6Q', 0, 0xcf9b000000ffff, descriptor(0), *map(descriptor, channels))
    machine.mem_write(gdt, descriptors)
    machine.reg_write(UC_X86_REG_GDTR, (0, gdt, len(descriptors)-1, 0))
    for reg, selector in ((UC_X86_REG_FS, 24), (UC_X86_REG_GS, 32), (UC_X86_REG_ES, 40)):
        machine.reg_write(reg, selector)

    depth, palette, pixel = stack + 0x1000, stack + 0x2000, stack + 0x3000
    quantizer = bytes(((v >> 8) ^ v) & 255 for v in range(65536))
    row = tuple((v * 313 + 1234) & 65535 for v in range(256))
    machine.mem_write(dword(image, writer + 0x58), quantizer)
    machine.mem_write(dword(image, writer + 0x5e), struct.pack('<I', depth))
    machine.mem_write(depth, struct.pack('<256H', *row))
    machine.reg_write(UC_X86_REG_EDI, pixel)
    machine.reg_write(UC_X86_REG_EBP, palette)
    assert image[writer-7:writer] == bytes.fromhex('25ff000000746d')
    end = writer + 0x6d
    assert image[end-3:end] == bytes.fromhex('668907')
    cases = 0
    for idx in range(256):
        src = (idx * 421 + 0x2851) & 65535
        machine.mem_write(palette + idx * 2, struct.pack('<H', src))
        for dst in (0, 0xf800, 0x07e0, 0x001f, 0xa48a, 0xffff):
            machine.reg_write(UC_X86_REG_EAX, idx)
            machine.mem_write(pixel, struct.pack('<H', dst))
            machine.emu_start(writer - 7, end, count=70)
            assert machine.reg_read(UC_X86_REG_EIP) == end
            expected = dst if idx == 0 else row[quantizer[src if idx < 240 else half(src, dst)]]
            assert struct.unpack('<H', machine.mem_read(pixel, 2))[0] == expected
            cases += 1
    return dict(image_sha256=hashlib.sha256(image).hexdigest(), generator=hex(generator),
                writer=hex(writer), channel_entries=6144, depth_pixels=cases)


if __name__ == '__main__':
    cases = {}
    for name, generator, writer in [('START65H', 0x44154, 0xda73b), ('START65L', 0x43d44, 0xdb30b)]:
        image = Path(profiles[name]['image']).read_bytes()
        assert hashlib.sha256(image).hexdigest() == profiles[name]['image_sha256']
        cases[name] = verify(image, generator, [generator+n for n in (12, 0x6c, 0xcc)], writer)
    image = Path('build/render-research/65-flat.bin').read_bytes()
    cases['S2-65K'] = verify(image, 0x50306, [0x50310, 0x5035e, 0x503ac], 0xe781b)
    (directory/'depth-glass-65k.json').write_text(json.dumps(cases, indent=2)+'\n')
    for name, row in cases.items():
        print(name, row['channel_entries'], 'channel entries and', row['depth_pixels'], 'depth pixels')
