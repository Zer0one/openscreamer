"""Compare the original effect table generators with the software RGB565 helpers."""
import ctypes
from contextlib import contextmanager
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,
                              UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP)
from rally_f0_page_routes import directory, profiles, stack
from rally_f0_replays import Original, STOP
from verify_65k_depth_glass import dword


def verify(image, generator, bright, slot, pixel):
    machine = Original.from_image(image, {}).machine
    tables = [dword(image, dword(image, slot) + ch*4) for ch in range(3)]
    results = {}
    # The first two RGB triples come from the Italian Rally track; the next
    # two are from S2 England. Other rows are the constant effect families.
    for row, rgb in ((16, (225,215,195)), (32, (174,152,118)),
                     (16, (225,225,225)), (32, (52,149,54)),
                     (0, (0,0,0)), (48, (0,0,0)), (64, (255,255,255))):
        sp = stack + 0x8000
        machine.mem_write(sp, struct.pack('<I', STOP))
        for reg, value in ((UC_X86_REG_EAX,rgb[0]), (UC_X86_REG_EDX,rgb[1]),
                           (UC_X86_REG_EBX,rgb[2]), (UC_X86_REG_ECX,row), (UC_X86_REG_ESP,sp)):
            machine.reg_write(reg,value)
        machine.emu_start(bright if row == 48 else generator, STOP, count=800_000)
        assert machine.reg_read(UC_X86_REG_EIP) == STOP
        target = (rgb[0] >> 3) << 11 | (rgb[1] >> 2) << 5 | rgb[2] >> 3
        checked = 0
        for base, width, shift in zip(tables, (32,64,32), (11,5,0), strict=True):
            offset = base + row*width*4
            table = struct.unpack(f'<{width*16}I', machine.mem_read(offset,width*16*4))
            mask = (width-1) << shift
            for i, reference in enumerate(table):
                amount, channel = divmod(i,width)
                actual = pixel(channel << shift, target, amount, row == 48) & mask
                assert actual == reference, (row,rgb,shift,channel,amount,actual,reference)
                checked += 1
        results[f'{row}-{rgb}'] = checked
    return results


@contextmanager
def native_pixel():
    with tempfile.TemporaryDirectory() as t:
        source = Path(t)/'probe.c'
        lib = Path(t)/'probe.dylib'
        source.write_text('#include "engine/render_format.h"\nuint16_t pixel(uint16_t s,uint16_t t,unsigned a,int b)'
                          '{return b?os_brighten565(s,a):os_mix565(s,t,a);}\n')
        subprocess.run(['cc','-O2','-shared','-fPIC','-Iport/src',source,'-o',lib],check=True)
        pixel = ctypes.CDLL(str(lib)).pixel
        pixel.argtypes = (ctypes.c_uint16,ctypes.c_uint16,ctypes.c_uint,ctypes.c_int)
        pixel.restype = ctypes.c_uint16
        yield pixel


def main():
    with native_pixel() as pixel:
        report = {}
        for name, gen, bright, slot in [('START65H',0x44288,0x44460,0x442a9),
                                        ('START65L',0x43e78,0x44050,0x43e99),
                                        ('S2',0x50400,0x50591,0x50426)]:
            image = Path('build/render-research/65-flat.bin' if name=='S2' else profiles[name]['image']).read_bytes()
            if name!='S2':
                assert hashlib.sha256(image).hexdigest() == profiles[name]['image_sha256']
            rows = verify(image,gen,bright,slot,pixel)
            report[name] = dict(image_sha256=hashlib.sha256(image).hexdigest(),groups=rows)
            print(name,sum(rows.values()),'channel values')
        (directory/'effect-tables-65k.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__ == '__main__':
    main()
