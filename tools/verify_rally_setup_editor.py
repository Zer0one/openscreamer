#!/usr/bin/env python3
"""Compare every setup-editor key and save/discard branch in all five Rally executables."""
import argparse
import ctypes as C
import hashlib
import json
from pathlib import Path
import random
import subprocess

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX
from verify_rally_car import Original, Setup
from rally_f0_page_routes import decode, profiles, read


class Editor(C.Structure):
    _fields_=[('draft',Setup)]+[(s,C.c_int) for s in ('selected','editing','candidate')]+[(s,C.c_float) for s in ('phase','left','right')]+[('blink_origin',C.c_uint),('cue',C.c_int*3)]


def exercise(name, image, native, advance):
    pages=read('menu-slot-variants')[name]
    entry=int(pages['page_pointer_correspondences']['0x333dc']['entry'],16)
    garage=int(pages['page_pointer_correspondences']['0x31ff4']['entry'],16)
    page=int(pages['slot'],16)
    ins=list(decode.disasm(image[entry:entry+2800],entry))
    [i]=[i for i in range(len(ins)-4) if ins[i+1].op_str=='eax, 4' and
         [op.mnemonic for op in ins[i+2:i+4]]==['jb','jbe']]
    dispatch=ins[i].address
    event=ins[i].operands[1].mem.disp
    assert ins[i+7].op_str=='eax, 0x20' and ins[i+9].mnemonic=='jmp'
    finish=ins[i+9].operands[0].imm
    escape=next(k for k,op in enumerate(ins) if op.address==ins[i+8].operands[0].imm)
    editing=ins[escape].operands[0].mem.disp
    sound=next(op.operands[0].imm for op in ins[escape:] if op.mnemonic=='call')
    activate=next(i for i,op in enumerate(ins) if op.op_str=='edi, dword ptr [ebp - 4]' and ins[i+1].op_str=='edi, 6')
    save=ins[activate+2].operands[0].imm
    copy=list(decode.disasm(image[save:save+90],save))
    storage=next(op.operands[1].mem.disp for op in copy if op.mnemonic=='lea' and op.op_str.startswith('edi, ['))
    draft=next(op.operands[1].mem.disp for op in copy if op.mnemonic=='lea' and op.op_str.startswith('esi, [ebp'))
    machine=Original(image)
    for op in copy:
        if op.mnemonic=='rep movsd':break
        if op.mnemonic in ('mov','imul') and len(op.operands)>1 and op.operands[1].type==3:
            machine.i(op.operands[1].mem.disp,0)
    calls=[]
    def no_audio(uc,address,size,data):
        sp=uc.reg_read(UC_X86_REG_ESP)
        calls.append(tuple(uc.reg_read(r) for r in (UC_X86_REG_EDX,UC_X86_REG_ECX))+ (machine.geti(sp+8),))
        assert uc.reg_read(UC_X86_REG_EBX)==0 and machine.geti(sp+4)==0
        ret=machine.geti(sp)
        uc.reg_write(UC_X86_REG_ESP,sp+12)
        uc.reg_write(UC_X86_REG_EIP,ret)
    machine.u.hook_add(UC_HOOK_CODE,no_audio,begin=sound,end=sound)
    frame=0x3ed000
    rng=random.Random(333)
    loop=list(decode.disasm(image[finish:finish+1600],finish))
    start=next(i for i,op in enumerate(loop) if op.mnemonic=='fld' and i>1 and loop[i-2].mnemonic=='test' and loop[i-1].mnemonic=='je' and loop[i+1].mnemonic=='fmul')
    dt=loop[start].operands[0].mem.disp
    phase_index=loop[start+2].operands[0].mem.disp
    assert phase_index==-12
    tick_start=loop[start-3].address
    tick_end=next(op.operands[0].imm for op in loop[start:] if op.mnemonic=='jle')
    count=0
    for row in range(8):
        for edit in range(2 if row<6 else 1):
            for candidate in (range(3) if row==2 else range(5)):
                for nav,key in enumerate((4,8,1,2,16,32)):
                    for phase in (0.,.25,1.):
                        setup=Setup(rng.randrange(5),rng.randrange(5),rng.randrange(3),
                                    rng.randrange(5),rng.randrange(5),rng.randrange(5))
                        state=Editor(setup,row,edit,candidate,phase)
                        machine.u.mem_write(frame+draft,bytes(setup))
                        machine.u.reg_write(UC_X86_REG_EBP,frame)
                        for addr,v in ((frame-4,row),(frame-8,candidate),(frame-12,0),(editing,edit),(event,key),(page,0)):
                            machine.i(addr,v)
                        machine.f(frame-12,phase)
                        marker=b'\xa5'*32
                        machine.u.mem_write(storage-4,marker)
                        calls.clear()
                        machine.run(dispatch,finish)
                        result=native(C.byref(state),nav)
                        assert calls==([tuple(state.cue)] if state.cue[0]>=0 else []),(name,row,edit,phase,nav,candidate,calls,tuple(state.cue))
                        original_page=machine.geti(page)
                        expected=1 if original_page and row==6 else 2 if original_page else 0
                        assert original_page in (0,garage)
                        values=(machine.geti(frame-4),machine.geti(editing),machine.geti(frame-8))
                        assert (state.selected,state.editing,state.candidate)==values,(name,row,edit,candidate,key,values)
                        assert bytes(state.draft)==bytes(machine.u.mem_read(frame+draft,24)) and result==expected
                        saved=marker[:4]+bytes(state.draft)+marker[-4:] if expected==1 else marker
                        assert bytes(machine.u.mem_read(storage-4,32))==saved
                        assert state.phase==machine.getf(frame-12)
                        step=rng.choice((.02,.031,.095,.2))
                        machine.f(dt,step)
                        machine.run(tick_start,tick_end)
                        advance(C.byref(state),step)
                        assert state.phase==machine.getf(frame-12),(name,row,state.phase,machine.getf(frame-12))
                        count+=1
    return dict(cases=count,dispatch=hex(dispatch),image_sha256=hashlib.sha256(image).hexdigest())


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--image',type=Path,help='check just this inventoried Rally executable')
    p.add_argument('--output',type=Path,default=Path('build/verification/rally-setup-editor'))
    args=p.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    lib=args.output.resolve()/'editor.dylib'
    subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','port/src/screamerrally/sr_menu_state.c','port/src/screamerrally/sr_save_choice.c','-o',lib],check=True)
    library=C.CDLL(str(lib))
    native=library.rally_setup_editor_event
    advance=library.rally_setup_editor_tick
    advance.argtypes=[C.POINTER(Editor),C.c_float]
    native.argtypes=[C.POINTER(Editor),C.c_int]
    wanted=args.image.read_bytes() if args.image else None
    report={}
    for name,record in profiles.items():
        if name=='s2':continue
        image=Path(record['image']).read_bytes()
        if wanted is not None and image!=wanted:continue
        assert hashlib.sha256(image).hexdigest()==record['image_sha256']
        report[name]=exercise(name,image,native,advance)
        print(name,report[name],flush=True)
    assert len(report)==(1 if wanted is not None else 5)
    (args.output/'results.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
