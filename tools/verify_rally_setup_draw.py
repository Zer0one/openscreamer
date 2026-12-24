"""Compare every sprite and localized tyre label submitted by the Rally setup page."""
import ctypes as C
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_EBP,UC_X86_REG_ESP
from rally_f0_page_routes import decode, profiles, read
from verify_rally_setup_editor import Editor, Original, Setup

Draw=C.CFUNCTYPE(None,C.c_int,C.c_int,C.c_int,C.c_int)


def exercise(name,native):
    image=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    entry=int(read('menu-slot-variants')[name]['page_pointer_correspondences']['0x333dc']['entry'],16)
    ops=list(decode.disasm(image[entry:entry+4200],entry))
    first=next(i for i,op in enumerate(ops) if op.op_str=='ecx, 0x63')
    last=next(i for i,op in enumerate(ops[first:],first) if op.op_str=='edx, 0xb2')
    end=next(i for i in range(last,len(ops)) if ops[i].mnemonic=='call')+1
    sprite=ops[first+1].operands[0].imm
    centre=ops[end-1].operands[0].imm
    draw=ops[first:end]
    scale=1 if name in ('rally','START65L') else 2
    text=next(draw[i+1].operands[0].imm for i,op in enumerate(draw) if i and op.op_str.startswith('ebx, dword ptr [ebp') and draw[i+1].mnemonic=='call' and draw[i+1].operands[0].imm not in (sprite,centre))
    timer=next(i for i,op in enumerate(draw) if op.mnemonic=='fld' and draw[i-2].mnemonic=='test')
    editing=draw[timer-3].operands[1].mem.disp
    dt=draw[timer].operands[0].mem.disp
    clock=next(draw[i-1].operands[1].mem.disp for i,op in enumerate(draw) if op.op_str=='eax, 0x3f')
    arrows=[op.operands[0].mem.disp for op in draw if op.mnemonic=='test' and op.op_str.startswith('dword ptr [ebp') and op.op_str.endswith('0x7fffffff')]
    assert len(arrows)==2
    string=next(op.operands[1].mem.disp for op in draw if op.op_str.startswith('ecx, dword ptr [ecx*4'))
    machine=Original(image)
    uc=machine.u
    calls=[]
    def intercept(uc,pc,size,data):
        x,y,k,ax=[uc.reg_read(r) for r in (UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EAX)]
        if pc==centre:
            calls.append((1,ax,0,x))
        elif pc==sprite:
            calls.append((0,k,C.c_int(x).value,C.c_int(y).value))
        else:
            sp=uc.reg_read(UC_X86_REG_ESP)
            assert struct.unpack('<3I',uc.mem_read(sp+4,12))==(2,1,2*scale)
            calls.append((2,k-0x800000,x,y))
    for fn,ret in ((sprite,4),(centre,0),(text,12)):
        uc.mem_write(fn,b'\xc2'+struct.pack('<H',ret))
        uc.hook_add(UC_HOOK_CODE,intercept,begin=fn,end=fn)
    for v in range(-1,5):
        machine.i(string+4*v,0x800000+86+v)
    frame=0x3ed000
    phase_offset=draw[timer+2].operands[0].mem.disp
    count=0
    for row in range(8):
        for value in range(5):
            for phase,edit,step in ((0,0,.02),(0,1,.023),(.31,1,.057),(.73,0,.033),(1,1,.02)):
                for tick in (5,40):
                    state=Editor(Setup(),row,edit,value,phase,.5 if value&1 else 0,.75 if value&2 else 0)
                    machine.i(frame-4,row)
                    machine.i(frame-8,value)
                    machine.f(frame+phase_offset,phase)
                    machine.f(frame+arrows[0],state.left)
                    machine.f(frame+arrows[1],state.right)
                    machine.i(editing,edit)
                    machine.f(dt,step)
                    machine.i(clock,tick)
                    uc.reg_write(UC_X86_REG_EBP,frame)
                    uc.reg_write(UC_X86_REG_EBX,34*scale)
                    uc.reg_write(UC_X86_REG_ECX,0)
                    calls.clear()
                    machine.run(ops[first-2].address,ops[end].address,edx=250*scale)
                    actual=[]
                    native(C.byref(state),scale,tick,step,Draw(lambda *args:actual.append(args)))
                    assert calls==actual,(name,row,value,phase,calls,actual)
                    assert (state.phase,state.left,state.right)==tuple(machine.getf(frame+n) for n in (phase_offset,*arrows))
                    count+=1
    return dict(draw_lists=count,scale=scale,entry=hex(entry))


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        lib=Path(tmp)/'setup.dylib'
        subprocess.run(['cc','-dynamiclib','-Iport/src','port/src/screamerrally/sr_menu_state.c','port/src/screamerrally/sr_save_choice.c','-o',lib],check=True)
        draw=C.CDLL(str(lib)).rally_setup_editor_draw
        draw.argtypes=[C.POINTER(Editor),C.c_int,C.c_uint,C.c_float,Draw]
        report={}
        for name in profiles:
            if name!='s2':
                report[name]=exercise(name,draw)
                print(name,report[name],flush=True)
    target=Path('build/verification/rally-f2/setup-draw.json')
    target.parent.mkdir(parents=True,exist_ok=True)
    target.write_text(json.dumps(report,indent=2)+'\n')
