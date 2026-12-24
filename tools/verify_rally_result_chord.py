"""Compare the Battle result cursor with the originals while arrows are held, released and repeated."""
import argparse
import ctypes
import itertools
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
    results = {}
    for label, frames in SEQUENCES.items():
        uc.mem_write(raw, bytes(128))
        uc.mem_write(choice, u32(1))
        uc.mem_write(fields[0x134378],u32(0))
        held = ctypes.c_int()
        consumed = ctypes.c_uint()
        native_choice = ctypes.c_int(1)
        down = 0
        traces = []
        for keys, makes in frames:
            # The interrupt at 0x3fec4 writes one for any make and zero for a break.
            for bit, scan in ((4,75),(8,77)):
                if makes&bit:uc.mem_write(raw+scan, b'\x01')
                elif not keys&bit:uc.mem_write(raw+scan, b'\x00')
            game.run(snapshot, 0, 0)
            changed = game.run(poll, 0, 0)
            command = int.from_bytes(uc.mem_read(fields[0x134378],4),'little')
            uc.mem_write(active, u32(bool(changed)))
            uc.reg_write(UC_X86_REG_ESP,stack+0xa000)
            uc.emu_start(first.address,end,count=100)
            assert uc.reg_read(UC_X86_REG_EIP)==end
            native_command=lib.nav(keys, makes, ctypes.byref(consumed), ctypes.byref(held))
            lib.apply(ctypes.byref(native_choice),native_command,ctypes.byref(consumed))
            traces.append(dict(dos_choice=int.from_bytes(uc.mem_read(choice,4),'little'),
                               dos_command=command if changed else 0,
                               native_choice=native_choice.value,native_command=native_command))
            assert not down&~keys&makes
            down=keys
        assert all((r['dos_choice'],r['dos_command'])==(r['native_choice'],r['native_command'])
                   for r in traces),(name,label,traces)
        results[label]=traces
    assert [r['dos_choice'] for r in results['both, release left, press right']]==[0,0,0,1]
    return results


# One (keys held, make codes received) pair a frame; 4 is Left, 8 is Right.
SEQUENCES={
    'both, release left, press right':[(12,12),(8,0),(0,0),(8,8)],
    'left, then right as well':[(4,4),(12,8),(12,0),(8,0)],
    'both, right repeats':[(12,12),(12,0),(12,8),(8,0),(8,8)],
    'both, left repeats':[(12,12),(12,4),(12,0),(12,4),(8,0),(0,0)],
    'single arrows':[(4,4),(4,0),(0,0),(8,8),(8,0),(8,8),(0,0),(4,4),(0,0)],
}
# Every four-frame walk through the two keys, with and without a repeat of a held key.
STATES=(0,4,8,12)
for walk in itertools.product(STATES,(0,4,8),repeat=4):
    frames=[]
    before=0
    for keys,repeat in zip(walk[::2],walk[1::2]):
        if repeat&~(keys&before):break
        frames.append((keys,keys&~before|repeat))
        before=keys
    else:SEQUENCES[str(frames)]=frames


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/'chord.dylib'
        source=shim+'''\n#include "common/series/control_sampler.h"
int nav(unsigned keys,unsigned makes,unsigned *consumed,int *held){
    *consumed&=~makes;
    return rally_navigation_mask(NULL,NULL,rally_live_keys(keys,consumed),0,held);
}
int apply(int *choice,int event,unsigned *consumed){
    int before=*choice,flags=rally_battle_result_event(choice,event);
    if(*choice!=before)rally_consume_arrow(event,consumed);
    return flags;
}'''
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',path],text=True,input=source,check=True)
        lib=ctypes.CDLL(str(path))
        reference=indexed('rally')
        report={name:run(name,entry,reference,lib) for name,entry in entries.items()}
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=directory/'result-chord.json')
    parser.parse_args().output.write_text(json.dumps(report)+'\n')
    print({name:len(r) for name,r in report.items()},'sequences matched')
