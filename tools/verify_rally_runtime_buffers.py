"""Measure DOS error reporting and game buffer fills in the five Rally images and S2."""
import hashlib
import json
from pathlib import Path
import struct

from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX

from rally_f0_page_routes import decode, directory, profiles, read, stack
from rally_f0_replays import Original


def instructions(image, start):
    for instruction in decode.disasm(image[start:start + 512], start):
        yield instruction
        if instruction.mnemonic == 'ret':
            return
    raise ValueError(f'No return at {start:#x}')


def calls(code):
    return [op.operands[0].imm for op in code if op.mnemonic == 'call']


def mapped_error(version, error):
    if error >= 256:
        return (error >> 8) & 255
    if version >= 3:
        if error == 80:
            error = 14
        elif error in (32, 33):
            error = 5
    mapping = (0, 9, 1, 1, 11, 6, 4, 5, 5, 5, 2, 3, -1, -1, 7, 8, 6, 8, 1, -1)
    return mapping[min(error, 19)]


def check(name, meta):
    image = Path(meta['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest() == meta['image_sha256']
    matches = {} if name == 'rally' else read(f'callback-closure/rally--{name}-bodies')['matches']

    def entry(start):
        return int(matches[hex(start)]['target'], 16) if matches else start

    original = Original.from_image(image, {})
    machine = original.machine
    translate = entry(0xd4be7)
    code = list(instructions(image, translate))
    dos_version, = [op.operands[1].mem.disp for op in code if op.op_str.startswith('al, byte ptr [')]
    entries = {'translate_file_error': translate}
    stored = []
    for label, setter in zip(('raw_dos_error', 'library_error'), calls(code), strict=True):
        getter, = calls(instructions(image, setter))
        entries['set_' + label] = setter
        entries['address_of_' + label] = getter
        stored.append(original.run(getter, 0, 0))
    assert stored[0] != stored[1]
    errors = [*range(256), 256, 257, 0x7f20, 0x8021, 0xff50, 0x10000, 0x1234abcd, 0xffffffff]
    for version in (2, 3, 6):
        machine.mem_write(dos_version, bytes([version]))
        for error in errors:
            for address in stored:
                machine.mem_write(address, b'\x55' * 4)
            assert original.run(translate, error, 0x87654321) == 0xffffffff
            raw, mapped = [struct.unpack('<i', machine.mem_read(at, 4))[0] for at in stored]
            assert raw == error & 255 and mapped == mapped_error(version, error), (name, version, error, raw, mapped)
            assert machine.reg_read(UC_X86_REG_EDX) == 0x87654321

    fill = entry(0xa89c0)
    helper, = calls(instructions(image, fill))
    words, = calls(instructions(image, helper))
    entries.update(fill_game_buffer=fill, aligned_fill=helper, fill_words=words)
    scratch = stack + 0x1000
    count = 0
    for alignment in (0, 1, 2, 3, 4, 8, 15, 16, 28, 31):
        offset = 32 + alignment
        for size in (0, 1, 2, 3, 4, 5, 7, 8, 15, 16, 17, 31, 32, 33, 63, 64, 65, 511):
            for value in (0, 0x5a, 0xff):
                sentinel = b'\xa7' * 640
                machine.mem_write(scratch, sentinel)
                machine.reg_write(UC_X86_REG_ECX, 0x314159)
                machine.reg_write(UC_X86_REG_EBX, size)
                assert original.run(fill, scratch + offset, 0x12340000 | value) == scratch + offset
                assert machine.reg_read(UC_X86_REG_ECX) == 0x314159
                assert machine.mem_read(scratch, 640) == sentinel[:offset] + bytes([value]) * size + sentinel[offset + size:]
                count += 1
    return dict(image_sha256=meta['image_sha256'], entries={k: hex(v) for k, v in entries.items()},
                file_errors=3 * len(errors), guarded_fills=count)


if __name__ == '__main__':
    report = {name: check(name, meta) for name, meta in profiles.items()}
    (directory / 'runtime-buffers.json').write_text(json.dumps(report, indent=2) + '\n')
    print({name: (r['file_errors'], r['guarded_fills']) for name, r in report.items()})
