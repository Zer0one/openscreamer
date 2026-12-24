"""Exercise the indexed material 208 pixel writers on all byte-valued texels."""
import ctypes
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDI, UC_X86_REG_EIP, UC_X86_REG_ESP, UC_X86_REG_FS, UC_X86_REG_GDTR
from rally_f0_material_selectors import selectors
from rally_f0_page_routes import decode, directory, profiles, read, stack
from rally_f0_replays import Original
from verify_rally_menu_banks import member
from verify_rally_visibility import descriptor


def physical_texels():
    index = read('asset-index')['archives']
    result = {}
    for key,library in read('material-selectors')['libraries'].items():
        if '208' not in library['selectors']:
            continue
        _,archive,name = key.split('/')
        data = member(archive[:-4],name,index)
        assert hashlib.sha256(data).hexdigest()==library['sha256']
        for k,selector in enumerate(selectors(data,16)):
            if selector!=208:continue
            _,texture,width,height = struct.unpack_from('<4i',data,k*16)
            count = struct.unpack_from('<I',data,texture)[0]
            frames = struct.unpack_from(f'<{count}I',data,texture+8)
            hist = Counter()
            for frame in set(frames):
                for y in range(height):
                    line = frame+256*y
                    assert line+width<=len(data)
                    hist.update(data[line:line+width])
            result[f'{key}#{k}'] = dict(frames=count,unique_frames=len(set(frames)),
                                         direct=sum(n for t,n in hist.items() if t>=112),
                                         zero=hist[0],range=[min(hist),max(hist)])
    assert len(result)==27
    return result


def dispatch_probe(image, start, uc):
    """Execute the phase flag extraction and the branch into either span."""
    end = start + 0x1200
    mask = image.index(bytes.fromhex('81e10000060074'), start, end)
    # Instructions before AND may vary in alignment. The original phase is
    # loaded before the texture count. Re-enter at the AND with that value.
    setup = list(decode.disasm(image[mask:mask+80], mask))
    flags = setup[2].operands[0].mem.disp
    done = next(i.address for i in setup if i.mnemonic=='pop' and i.op_str=='ecx')
    gate = image.index(b'\xf7\x05'+struct.pack('<II',flags,0x60000),mask,end)
    ops = list(decode.disasm(image[gate:gate+180],gate))
    tests = [op for op in ops if op.mnemonic=='test']
    enable = tests[1].operands[0].mem.disp
    near = next(op.operands[1].mem.disp for op in ops if op.op_str.startswith('ecx, dword ptr [') and op.mnemonic=='mov')
    far = next(op.operands[1].mem.disp for op in ops if op.op_str.startswith('ecx, dword ptr [') and op.mnemonic=='sub')
    # The common keyed entry loads the selected table address and jumps to
    # the second span. The preceding jump goes to the first span.
    fork = next(i for i,op in enumerate(ops) if i>3 and op.op_str.startswith('eax, dword ptr [') and
                ops[i-1].mnemonic=='jmp' and ops[i+1].mnemonic=='jmp')
    normal,keyed = (ops[i].operands[0].imm for i in (fork-1,fork+1))
    assert gate<normal<keyed<end
    def stop(cpu,pc,size,user):cpu.emu_stop()
    hooks = [uc.hook_add(UC_HOOK_CODE,stop,begin=a,end=a) for a in (normal,keyed)]
    def run(phase,depth,valid=True):
        from unicorn.x86_const import UC_X86_REG_ECX
        uc.reg_write(UC_X86_REG_ESP,stack+0xf000)
        uc.reg_write(UC_X86_REG_ECX,phase)
        uc.emu_start(mask,done,count=12)
        assert int.from_bytes(uc.mem_read(flags,4),'little')==phase&0x60000
        for addr,val in ((enable,int(depth)),(near,6000),(far,-25000 if valid else 25000)):
            uc.mem_write(addr,struct.pack('<i',val))
        uc.emu_start(gate,0,count=55)
        at=uc.reg_read(UC_X86_REG_EIP)
        assert at in (normal,keyed),(hex(at),hex(normal),hex(keyed))
        return int(at==keyed)
    return run


def verify(name, native, table, table_ptr, native_key):
    image = Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    dispatch = read('original-render-tables')['profiles'][name]['consecutive_fixup_slots']
    start = int(dispatch[208//4]['initial_target'],16)
    uc = Original.from_image(image,{}).machine
    gdt, lookup, pixel = stack+0xe000,stack+0x1000,stack+0xd000
    uc.mem_write(gdt,struct.pack('<4Q',0,0xcf9b000000ffff,descriptor(0),descriptor(lookup)))
    uc.reg_write(UC_X86_REG_GDTR,(0,gdt,31,0))
    uc.reg_write(UC_X86_REG_FS,24)
    uc.mem_write(lookup,table);uc.reg_write(UC_X86_REG_EDI,pixel)
    original_key = dispatch_probe(image,start,uc)
    count=0
    for flags in (0,0x20000,0x40000,0x60000):
        for frame in (0,128,16383):
            for active,valid in ((False,True),(True,True),(True,False)):
                phase=flags|frame
                assert original_key(phase,active,valid)==native_key(phase,active and valid)
                count+=1
    results = dict(dispatch_cases=count)
    for keyed in (False,True):
        # First unrolled write reached after the span loads the texel into AH.
        prefix = bytes.fromhex('2500ff0000') + (b'\x74' if keyed else bytes.fromhex('3d00700000'))
        site = image.index(prefix,start,start+0x1000)
        ops = list(decode.disasm(image[site:site+48],site))
        put = next(i for i in ops if i.mnemonic=='mov' and i.op_str=='byte ptr [edi], al')
        assert any(i.op_str=='eax, 0x7000' for i in ops) and any('fs:[eax]' in i.op_str for i in ops)
        end = put.address+put.size
        if keyed:assert ops[1].operands[0].imm==end
        tested = 0
        for source in range(256):
            for dest in range(0,256,17):
                uc.reg_write(UC_X86_REG_EAX,(source<<8)|0xa5)
                uc.mem_write(pixel,bytes([dest]))
                uc.emu_start(site,end,count=12)
                expected = uc.mem_read(pixel,1)[0]
                assert native(source,dest,keyed,table_ptr)==expected,(name,site,source,dest)
                tested += 1
        results['keyed' if keyed else 'normal'] = dict(at=hex(site),cases=tested)
    return results


def main():
    # A non-identity first row distinguishes a lookup from transparent zero.
    table = bytes((row*29+pixel*11+7)&255 for row in range(112) for pixel in range(256))
    pointer = (ctypes.c_uint8*len(table)).from_buffer_copy(table)
    with tempfile.TemporaryDirectory() as tmp:
        lib = Path(tmp)/'indexed.dylib'
        wrapper = Path(tmp)/'probe.c'
        wrapper.write_text('#include "screamerrally/sr_draw_indexed.h"\nuint8_t pixel(uint8_t s,uint8_t d,int k,const uint8_t*t){return rally_indexed_208(s,d,k,t);}\nint pick(int p,int d){return rally_indexed_208_key(p,d);}\n')
        subprocess.run(['cc','-shared','-fPIC','-Iport/src',str(wrapper),'-o',str(lib)],check=True)
        library = ctypes.CDLL(str(lib))
        native = library.pixel
        native.argtypes = [ctypes.c_uint8,ctypes.c_uint8,ctypes.c_int,ctypes.POINTER(ctypes.c_uint8)]
        native.restype = ctypes.c_uint8
        results = {n:verify(n,native,table,pointer,library.pick) for n in ('rally','STARTH','s2')}
    assets = physical_texels()
    (directory/'indexed-208.json').write_text(json.dumps(dict(originals=results,assets=assets),indent=2)+'\n')
    print(results)
    print(len(assets),'materials;',sum(v['direct'] for v in assets.values()),'direct texels')


if __name__=='__main__':
    main()
