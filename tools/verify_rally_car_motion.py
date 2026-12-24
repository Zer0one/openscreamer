#!/usr/bin/env python3
"""Compare Rally's selection-screen car transforms to the five original binaries."""
import ctypes as C
import hashlib
import json
import math
import struct
import subprocess
import tempfile
from pathlib import Path
from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_FPCW
from rally_f0_page_routes import decode, original_machine, profiles, read, stack

class Selector(C.Structure):
    _fields_ = [('car', C.c_int), ('yaw', C.c_int*5), ('ticks', C.c_uint),
                ('position', C.c_float*3), ('car_x', C.c_float), ('gear_x', C.c_float),
                ('gear_y', C.c_float), ('caption_y', C.c_float)]

def operand(instruction):
    return instruction.operands[-1].mem.disp

def check(name, entry, native=None, live=None):
    blob = Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest() == profiles[name]['image_sha256']
    ops = list(decode.disasm(blob[entry:entry+4300],entry))
    start = next(i for i,o in enumerate(ops) if o.op_str=='ecx, 0xfffffbb4')
    init = ops[start:start+14]
    begin, end = init[0].address, init[12].operands[0].imm
    part = [o for o in ops if begin <= o.address < end]
    select = next(i for i,o in enumerate(part) if o.mnemonic=='cmp' and o.op_str.startswith('ebp, dword ptr [esp'))
    ease = next(i for i,o in enumerate(part) if o.op_str=='ebx, 0x46')
    step = operand(part[select+2])
    screen = next(operand(o) for o in part[select:] if o.op_str.startswith('esi, dword ptr [0x'))
    table = part[ease+3].operands[0].imm
    helper = list(decode.disasm(blob[table:table+40],table))
    table_global = next(operand(o) for o in helper if o.op_str.startswith('ebx, dword ptr [0x'))
    # Stop the camera angle helper at its entry. Its independently tested output
    # does not feed back into the selection models or the position interpolator.
    camera_call = next(part[i-1] for i,o in enumerate(part) if o.mnemonic=='jmp' and i>0 and part[i-1].mnemonic=='call')
    uc = original_machine(blob)
    uc.reg_write(UC_X86_REG_FPCW,0x37f)
    uc.mem_write(camera_call.operands[0].imm,b'\xc3')
    frame = stack+0x8000
    def write(addr,val): uc.mem_write(addr,struct.pack('<I',val))
    def vector(addr,fmt): return struct.unpack(fmt,uc.mem_read(addr,struct.calcsize(fmt)))
    write(operand(init[1]),0)
    write(frame+operand(init[5]),5)
    write(table_global,stack+0x1800)
    state = Selector()
    for i in range(5):
        model = stack+0x100*i
        write(init[10].operands[-1].imm+0x1c*i+12,model)
        write(model+24,i*128)
    position = frame + operand(part[ease+2])
    uc.mem_write(position,bytes(12))
    for tick in range(len(live) if live is not None else 150):
        car=(tick//13)%5
        trans=int((tick//8)%2)
        dt=C.c_float((.02,.04,.1,.027)[tick%4]).value
        if live is not None:
            car,trans,dt,*draw=live[tick]
        rate=min(49,int(1./dt))
        gains=(C.c_float*100)(*(math.pow(.5+j*C.c_float(.005).value,50./(rate+1)) for j in range(100)))
        uc.mem_write(stack+0x1800,bytes(gains))
        uc.mem_write(step,struct.pack('<f',dt))
        write(screen,trans)
        write(frame+operand(part[select]),car)
        uc.emu_start(begin,end,count=1500)
        assert uc.reg_read(UC_X86_REG_EIP)==end
        if native is not None:
            native.rally_car_selector_step(C.byref(state),car,trans,tick==0,2,C.c_float(dt),gains)
        angles=[vector(stack+0x100*i+24,'<i')[0] for i in range(5)]
        actual=vector(stack+0x100*car+8,'<3i')
        if live is not None:
            assert tuple(draw)==(*actual,angles[car]),(name,tick,draw,actual,angles)
        else:
            assert angles==list(state.yaw),(name,tick,angles,list(state.yaw))
            assert bytes(uc.mem_read(position,12))==bytes(state.position),(name,tick)
            assert actual==tuple(map(int,state.position))
    return dict(callback=hex(entry),steps=tick+1,models=5)

def main():
    report={}
    with tempfile.TemporaryDirectory() as tmp:
        lib=Path(tmp)/'selector.dylib'
        subprocess.run(['cc','-Iport/src','-shared','-O2','-ffp-contract=off','port/src/screamerrally/sr_menu_scene.c',
                        '-o',str(lib)],check=True)
        native=C.CDLL(str(lib))
        for name,r in read('menu-slot-variants').items():
            if name!='s2':
                report[name]=check(name,int(r['page_pointer_correspondences']['0x35b14']['entry'],16),native)
    out=Path('build/verification/rally-f2/cars')
    out.mkdir(parents=True,exist_ok=True)
    (out/'motion.json').write_text(json.dumps(report,indent=2)+'\n')
    print(sum(r['steps'] for r in report.values()),'original/native steps passed')

if __name__=='__main__':
    main()
