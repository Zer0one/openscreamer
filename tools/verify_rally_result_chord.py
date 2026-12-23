"""Measure the Battle result cursor after pressing both arrows and releasing the left one."""
import ctypes
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_ESP
from rally_f0_page_routes import decode, directory, profiles, read, stack
from rally_f0_replays import Original, indexed, match, u32
from verify_rally_battle_results import entries, shim


def run(name, result_page, baseline, lib):
    game = Original(name)
    uc = game.machine
    image = Path(profiles[name]['image']).read_bytes()
    published = read('runtime-services')[name]
    snapshot = int(published['keyboard'], 16)
    raw = next(i.operands[1].imm for i in decode.disasm(image[snapshot:snapshot+32], snapshot)
               if i.mnemonic == 'mov' and i.op_str.startswith('esi,'))
    fields = {}
    poll = match(game, baseline, 0x302e0, fields)
    uc.mem_write(fields[0x120a24], u32(0))
    code = list(decode.disasm(image[result_page:result_page + game.functions[result_page]['bytes']], result_page))
    left = next(i for i, op in enumerate(code) if op.mnemonic == 'cmp' and op.op_str.endswith('], 4'))
    first = code[left-2]
    assert first.mnemonic == 'cmp' and code[left-1].mnemonic == 'je'
    active = first.operands[0].mem.disp
    end = code[left-1].operands[0].imm
    choice = next(op.operands[0].mem.disp for op in code if op.mnemonic=='cmp' and op.op_str.endswith('], 1'))
    uc.mem_write(raw, bytes(128))
    uc.mem_write(choice, u32(1))
    uc.mem_write(fields[0x134378],u32(0))
    held = ctypes.c_int()
    native_choice = ctypes.c_int(1)
    traces = []
    for frame, keys in enumerate((12,8,0,8)):
        if frame == 0:
            uc.mem_write(raw+75, b'\x01\x00\x01')
        elif frame == 1:
            uc.mem_write(raw+75, b'\x00')
        else:
            uc.mem_write(raw+77, bytes([int(frame == 3)]))
        game.run(snapshot, 0, 0)
        changed = game.run(poll, 0, 0)
        command = int.from_bytes(uc.mem_read(fields[0x134378],4),'little')
        uc.mem_write(active, u32(bool(changed)))
        uc.reg_write(UC_X86_REG_ESP,stack+0xa000)
        uc.emu_start(first.address,end,count=100)
        assert uc.reg_read(UC_X86_REG_EIP)==end
        native_command=lib.nav(keys, ctypes.byref(held))
        lib.apply(ctypes.byref(native_choice),native_command)
        traces.append(dict(dos_choice=int.from_bytes(uc.mem_read(choice,4),'little'),
                           dos_command=command if changed else 0,
                           native_choice=native_choice.value,native_command=native_command))
    assert [r['dos_choice'] for r in traces]==[0,0,0,1],(name,traces)
    return traces


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/'chord.dylib'
        source=shim+'''\n#include "rally_control_sampler.h"
int nav(int keys,int *held){return rally_navigation_mask(NULL,NULL,keys,0,held);}
int apply(int *choice,int event){return rally_battle_result_event(choice,event);}'''
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',path],text=True,input=source,check=True)
        lib=ctypes.CDLL(str(path))
        reference=indexed('rally')
        report={name:run(name,entry,reference,lib) for name,entry in entries.items()}
    (directory/'result-chord.json').write_text(json.dumps(report,indent=2)+'\n')
    print(report['rally'])
