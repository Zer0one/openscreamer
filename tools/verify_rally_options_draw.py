#!/usr/bin/env python3
"""Compare the complete Options text submission list with each original executable."""
import ctypes as C
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP
from rally_f0_page_routes import decode, profiles, read, stack
from rally_f0_replays import Original


def check(name, pc, native, callback):
    image = Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest() == profiles[name]['image_sha256']
    ops = list(decode.disasm(image[pc:pc+1700],pc))
    title = next(i for i,o in enumerate(ops) if o.op_str=='eax, 0x28')
    end = next(o for o in ops[title:] if o.mnemonic=='test' and o.op_str.endswith('0x7fffffff'))
    draw = [o for o in ops[title+2:] if o.address < end.address]
    first_call = next(i for i,o in enumerate(draw) if o.mnemonic=='call')
    text_fn = draw[first_call].operands[0].imm
    string_table = next(o.operands[1].mem.disp for o in draw[:first_call] if o.op_str.startswith("ecx, dword ptr [") and "*4" in o.op_str)
    options = next(o.operands[1].mem.disp for o in draw[:first_call] if o.op_str.startswith(('eax, dword ptr [esi +','eax, dword ptr [edi +')))
    tick = next(draw[i-1].operands[1].mem.disp for i,o in enumerate(draw) if o.mnemonic=='test' and o.op_str.endswith('0x20'))
    font = next(draw[i-1].operands[1].mem.disp for i,o in enumerate(draw) if o.mnemonic=='fild' and o.op_str.endswith('+ 0x60]'))
    scale = 2 if any(o.op_str=='edx, 0x190' for o in draw) else 1
    original = Original(name)
    machine = original.machine
    def put(address,word):
        machine.mem_write(address,struct.pack('<I',word))
    put(font,stack+0x3000)
    font_file = Path('build/assessment/series/rally-dec/GRAF2') / ('MENUH.FNT' if scale==2 else 'MENUL.FNT')
    height, = struct.unpack_from('<I',font_file.read_bytes(),1+3*32)
    put(stack+0x3060,height)
    # Give each localized string a distinct token. The service below observes
    # the submitted token without accessing the substituted glyph data.
    for i in range(145):
        put(string_table+4*i,0x800000+i)
    machine.mem_write(text_fn,b'\xc2\x0c\x00')
    calls=[]
    def observe(uc,pc,size,user):
        x,y,addr,sp = (uc.reg_read(r) for r in (UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP))
        ft,col,gap = struct.unpack('<3I',uc.mem_read(sp+4,12))
        ident = addr-0x800000
        if ident<0:
            assert bytes(uc.mem_read(addr,2))==b':\0',(name,hex(addr),calls)
            ident=-1
        calls.append((x,y,ident,ft,col,gap))
    machine.hook_add(UC_HOOK_CODE,observe,begin=text_fn,end=text_fn)
    matched=0
    spans=(2,3,4,3,2,2,2,2)
    base=(121,123,126,130,133,135,137,139)
    for phase in range(4):
        values=tuple(phase%span for span in spans)
        for i,v in enumerate(values):
            put(options+i*4,v)
        labels=(C.c_int*8)(*(a+b for a,b in zip(base,values)))
        for sel in range(9):
            for time in (0,32):
                put(tick,time)
                machine.reg_write(UC_X86_REG_ESP,stack+0x8000)
                put(stack+0x8008,sel)
                calls.clear()
                machine.emu_start(draw[0].address,end.address,count=3000)
                assert machine.reg_read(UC_X86_REG_EIP)==end.address
                rendered=[]
                def record(_,x,y,string,ft,col):
                    rendered.append((x*scale,y*scale,string,ft,col,2*scale))
                native(labels,sel,time,height//scale,callback(record),None)
                assert rendered==calls,(name,sel,time,rendered,calls)
                matched+=1
    return dict(callback=hex(pc),draw_lists=matched,scale=scale)


def main():
    cb=C.CFUNCTYPE(None,C.c_void_p,*([C.c_int]*5))
    with tempfile.TemporaryDirectory() as tmp:
        lib=Path(tmp)/'menu.dylib'
        subprocess.run(['cc','-Iport/src','-shared','-O2','-ffp-contract=off','port/src/screamerrally/sr_menu_scene.c','-o',str(lib)],check=True)
        draw=C.CDLL(str(lib)).rally_options_draw
        draw.argtypes=[C.POINTER(C.c_int),C.c_int,C.c_uint,C.c_int,cb,C.c_void_p]
        result={k:check(k,int(v['page_pointer_correspondences']['0x37528']['entry'],16),draw,cb)
                for k,v in read('menu-slot-variants').items() if k!='s2'}
    dest=Path('build/verification/rally-f2/options')
    dest.mkdir(parents=True,exist_ok=True)
    (dest/'draw.json').write_text(json.dumps(result,indent=2)+'\n')
    print(sum(r['draw_lists'] for r in result.values()),'original/native draw lists matched')

if __name__=='__main__':
    main()
