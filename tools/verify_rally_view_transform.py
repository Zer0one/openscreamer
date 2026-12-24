"""Execute the original camera transform and compare both stored matrices to Rally's renderer."""
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from rally_f0_page_routes import decode, directory, profiles, read, stack
from rally_f0_replays import Original


def check(name, meta, rotation, trig):
    image=Path(meta['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==meta['image_sha256']
    entry=0x76b34 if name=='rally' else int(read(f'callback-closure/rally--{name}-bodies')['matches']['0x76b34']['target'],16)
    def body(address):
        result=[]
        for op in decode.disasm(image[address:address+2048],address):
            result.append(op)
            if op.mnemonic=='ret':
                return result
        raise AssertionError(hex(address))
    code=body(entry)
    selector=next(op.operands[1].mem.disp for op in code if op.op_str.startswith('ds, word ptr cs:'))
    origin_read=next(i for i,op in enumerate(code) if op.op_str=='eax, dword ptr [edi + 0x24]')
    position=code[origin_read+1].operands[0].mem.disp
    floats=next(op.operands[1].mem.disp for op in code if op.mnemonic=='lea' and op.op_str.startswith('ebx, [0x'))
    scale_address=next(op.operands[0].mem.disp for op in code if op.mnemonic=='fmul')
    scale=struct.unpack_from('<f',image,scale_address)[0]
    assert scale==ctypes.c_float(0.000061035).value
    build,cache=[op.operands[0].imm for op in code if op.mnemonic=='call']
    compose,translate=[op.operands[0].imm for op in body(build) if op.mnemonic=='call']
    cached=[op.operands[0].mem.disp for op in body(cache) if op.mnemonic=='mov' and op.op_str.startswith('dword ptr [0x')]
    assert len(cached)==12
    machine=Original.from_image(image,{})
    machine.machine.mem_write(selector,struct.pack('<H',16))
    buf=stack+0x1000
    triple=ctypes.c_int32*3
    matrix=ctypes.c_int32*9
    for i in range(2048):
        angles=(i,(i*193+79)&2047,(i*359+417)&2047)
        xyz=(17*i-1000,2500-i*91,i*203)
        machine.machine.mem_write(buf,struct.pack('<6i',*angles,*xyz)+bytes([0xa5])*96)
        machine.run(entry,buf,0)
        forward,inverse=matrix(),matrix()
        rotation(triple(*angles),forward,inverse)
        for offset,expected in ((24,forward),(72,inverse)):
            actual=struct.unpack('<12i',machine.machine.mem_read(buf+offset,48))
            assert actual[:9]==tuple(expected) and actual[9:]==(0,0,0),(name,i,offset,actual,tuple(expected))
        for angle,a,b,reverse_a,reverse_b in zip(angles,cached[:6:2],cached[1:6:2],cached[6::2],cached[7::2],strict=True):
            for loc,index,component in ((a,angle,0),(b,angle,1),(reverse_a,2047-angle,0),(reverse_b,2047-angle,1)):
                assert struct.unpack('<i',machine.machine.mem_read(loc,4))[0]==trig(index,component)
        assert struct.unpack('<3i',machine.machine.mem_read(position,12))==xyz
        assert bytes(machine.machine.mem_read(floats,36))==struct.pack('<9f',*(k*scale for k in inverse))
    return dict(image_sha256=meta['image_sha256'],entry=hex(entry),rotation=hex(build),compose=hex(compose),translate=hex(translate),
                secondary_cache=hex(cache),angle_cache_words=2048*12,poses=2048,checked_fixed_coefficients=2048*18,
                original_float_scale=scale,checked_float_coefficients=2048*9)


if __name__=='__main__':
    source='''#include "screamerrally/sr_draw_transform.h"
#include <string.h>
int trig(int angle,int component){return rally_turn_table[angle][component];}
void matrix(const int a[3],int f[9],int inv[9]){
    rally_rotation r=rally_rotation_make(a), t=rally_rotation_inverse(&r);
    memcpy(f,r.axis,sizeof r.axis);
    memcpy(inv,t.axis,sizeof t.axis);
}'''
    with tempfile.TemporaryDirectory() as work:
        lib=Path(work)/'matrix.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',lib],input=source,text=True,check=True)
        native=ctypes.CDLL(str(lib))
        matrix=native.matrix
        matrix.argtypes=[ctypes.POINTER(ctypes.c_int32)]*3
        report={name:check(name,meta,matrix,native.trig) for name,meta in profiles.items()}
    (directory/'view-transform.json').write_text(json.dumps(report,indent=2)+'\n')
    print({name:r['poses'] for name,r in report.items()})
