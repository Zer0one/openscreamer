#!/usr/bin/env python3
"""Compare Rally's native overlay controller to the five relocated originals.
Intercept display, keyboard and other host calls. Exercise the x86 branches,
FPU timers, localized credit groups, interrupt paths and returned sprite index.
"""
import ctypes as C
import hashlib
import json
import struct
import subprocess
import tempfile
from pathlib import Path

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EBX, UC_X86_REG_EIP, UC_X86_REG_ESP
from rally_f0_clocks import clock_sample
from rally_f0_page_routes import decode, memory_operand, original_machine, profiles, stack

entries = {'rally': 0x2f5bc, 'STARTH': 0x2f850, 'START65L': 0x30400,
           'START65H': 0x30694, 'rally-3dfx': 0x40844}
lines = (Path('build/assessment/series/rally-dec/LOCAL/ATTRACT.TXT')
         .read_bytes().splitlines())
assert lines[-2:] == [b'#', b'#'] and max(map(len, lines)) < 40
native_lines = ((C.c_char * 256) * len(lines))()
for i, line in enumerate(lines):
    native_lines[i].value = line


class State(C.Structure):
    _fields_ = [(k, C.c_int) for k in ('stage','group','ending')] + [
        (k, C.c_float) for k in ('shown','pause','black')]


class Frame(C.Structure):
    _fields_ = [(k, C.c_int) for k in ('clear','sprite','y','first_line','lines','text_y','finish')] + [
        ('white', C.c_float), ('black', C.c_float)]


def compare(profile, entry, native, schedules=None):
    blob = Path(profiles[profile]['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest() == profiles[profile]['image_sha256']
    ins = list(decode.disasm(blob[entry:entry+2200],entry))
    # The two return paths each finish with a full register teardown.
    end = [i for i,op in enumerate(ins) if op.mnemonic=='ret'][1]
    ins = ins[:end+1]
    find = lambda mnemonic, operands: next(i for i,op in enumerate(ins)
                                           if op.mnemonic==mnemonic and op.op_str.startswith(operands))
    stage = memory_operand(ins[find('mov','edi, dword ptr')])
    poll_i = find('test','eax, eax') - 1
    event = memory_operand(ins[find('cmp','eax, 0x10')-1])
    ending = memory_operand(ins[poll_i+3])
    dwell_i = find('fld','dword ptr')
    delta = memory_operand(ins[dwell_i])
    shown = memory_operand(ins[dwell_i+2])
    group_i = next(i for i,op in enumerate(ins) if op.mnemonic=='inc' and op.op_str=='ecx')
    group = memory_operand(ins[group_i-1])
    text_i = next(i for i,op in enumerate(ins) if op.mnemonic=='mov' and op.op_str.startswith('esi, dword ptr [0x') and i>dwell_i)
    texts = memory_operand(ins[text_i])
    sprite_i = next(i for i in range(dwell_i,len(ins)) if ins[i].mnemonic=='call' and ins[i+1].op_str.startswith('edi, dword ptr'))
    sprite_fn = ins[sprite_i].operands[0].imm
    first_struct = next(op for op in ins[dwell_i:sprite_i] if op.mnemonic=='mov' and op.op_str.startswith('edx, dword ptr [0x'))
    table = memory_operand(first_struct)
    [text_fn]=[op.operands[0].imm for i,op in enumerate(ins) if op.mnemonic=='call' and
               any(p.mnemonic=='add' and p.op_str in ('edi, 0x10','edi, 0x20') for p in ins[i-3:i])]
    counts = {}
    scenarios = [('natural',None),('escape_virgin',(1,32)),('enter_milestone',(2,16)),
                              ('escape_flash',(3,32)),('enter_credits',(4,16)),
                              ('ignored_up',(1,1)),('ignored_right',(2,8)),('ignored_backspace',(4,64))]
    for scenario, trigger in (schedules or scenarios):
        machine = original_machine(blob)
        def put(at,fmt,v): machine.mem_write(at,struct.pack('<'+fmt,v))
        def get(at,fmt): return struct.unpack('<'+fmt,machine.mem_read(at,4))[0]
        put(table,'I',stack+0x9000)
        for j,line in enumerate(lines):
            addr=stack+0xa000+j*40
            put(texts+j*4,'I',addr)
            machine.mem_write(addr,line+b'\0')
        dt=0 if schedules else .125
        put(delta,'f',dt)
        state=State()
        sentinel=stack+0xf000
        sprites=[]
        labels=[]
        key=0
        def intercept(uc, address, size, op):
            if address==ins[poll_i].address:
                uc.reg_write(UC_X86_REG_EAX,int(bool(key)))
            if op.operands[0].imm==text_fn:
                pointer=uc.reg_read(UC_X86_REG_ECX)
                line=(pointer-stack-0xa000)//40
                y=uc.reg_read(UC_X86_REG_EBX)
                labels.append((line,y))
            if op.operands[0].imm==sprite_fn:
                sprites.append(uc.reg_read(UC_X86_REG_ECX))
            uc.reg_write(UC_X86_REG_ESP,stack+0x8000-6*4-0x20)
            uc.reg_write(UC_X86_REG_EIP,address+size)
        for op in ins:
            if op.mnemonic=='call': machine.hook_add(UC_HOOK_CODE,intercept,op,op.address,op.address)
        for tick in range(4000):
            if schedules:
                dt,_=clock_sample('race',dt,4)
                put(delta,'f',dt)
                key=trigger.get(tick,0)
            else:
                key=trigger[1] if trigger and state.stage==trigger[0] and not state.ending else 0
            put(event,'I',key)
            put(stack+0x8000,'I',sentinel)
            machine.reg_write(UC_X86_REG_ESP,stack+0x8000)
            sprites.clear()
            labels.clear()
            machine.emu_start(entry,sentinel,count=4000)
            assert machine.reg_read(UC_X86_REG_EIP)==sentinel
            frame=native(C.byref(state),dt,int(key in (16,32)),native_lines,len(lines))
            expected=get(stage,'i'),get(group,'i'),get(shown,'f'),get(shown+4,'f')
            assert bool(get(ending,'f'))==bool(state.ending)
            assert get(ending+4,'f')==state.black
            actual=state.stage,state.group,state.shown,state.pause
            assert expected==actual,(profile,scenario,tick,expected,actual)
            assert (sprites[-1] if sprites else -1)==frame.sprite,(profile,scenario,tick,sprites,frame.sprite)
            if not frame.finish and frame.sprite>=0:
                scale=1 if profile in ('rally','START65L') else 2
                expected_labels=[(frame.first_line+i,scale*(frame.text_y+16*i)) for i in range(frame.lines)]
                assert labels==expected_labels,(profile,scenario,tick,frame.sprite,labels,expected_labels)
            if frame.finish:
                assert sprites[-1]==2
                break
        else: raise AssertionError((profile,scenario,'never ended'))
        counts[scenario]=tick+1
    return counts


def overlay_library(tmp):
    lib=Path(tmp)/'attract.dylib'
    source='#include "screamerrally/sr_menu_attract.h"\nrally_attract_frame step(rally_attract*s,float dt,int key,const rally_text_line *t,int n){return rally_attract_step(s,dt,key,t,n);}'
    subprocess.run(['cc','-shared','-Iport/src','-x','c','-','-o',str(lib)],input=source+'\nfloat timer(float p,unsigned t){return rally_race_clock(p,t).step;}',text=True,check=True)
    dylib=C.CDLL(str(lib))
    timer=dylib.timer
    timer.argtypes=[C.c_float,C.c_uint]
    timer.restype=C.c_float
    for previous in (.001,.02,.04,.15,.2):
        for ticks in (1,2,4,12,29,30,31,60,100):
            expected,_=clock_sample('race',C.c_float(previous).value,ticks)
            assert timer(previous,ticks)==expected
    native=dylib.step
    native.argtypes=[C.POINTER(State),C.c_float,C.c_int,C.c_void_p,C.c_int]
    native.restype=Frame
    return native


def main():
    with tempfile.TemporaryDirectory() as tmp:
        native=overlay_library(tmp)
        report={k:compare(k,v,native) for k,v in entries.items()}
    dest=Path('build/verification/rally-f1/overlay-oracles.json')
    dest.parent.mkdir(parents=True,exist_ok=True)
    dest.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))

if __name__=='__main__':
    main()
