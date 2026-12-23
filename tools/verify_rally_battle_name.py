#!/usr/bin/env python3
"""Execute both Rally name slots and their callback transitions in the five original images."""
import hashlib
import json
import struct
from pathlib import Path

from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_EIP, UC_X86_REG_ESP
from rally_f0_page_routes import decode, memory_operand, original_machine, profiles, read, stack


def inspect(profile, matrix):
    blob = Path(profiles[profile]['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest() == profiles[profile]['image_sha256']
    pages = {int(key, 16): int(value['entry'], 16)
             for key, value in matrix['page_pointer_correspondences'].items()}
    slot = int(matrix['slot'], 16)
    page = pages[0x34d60]
    ops = list(decode.disasm(blob[page:page + 4096], page))
    cmp_slot = next(i for i, op in enumerate(ops) if op.mnemonic == 'cmp' and op.op_str.endswith('], 2'))
    player = memory_operand(ops[cmp_slot])
    # Both arms read the mesh letter from the same array, then store one byte
    # in the selected name. EBX has advanced over 28 keyboard records.
    readers = [i for i, op in enumerate(ops) if op.op_str.startswith('dl, byte ptr [ebx +')]
    assert len(readers) == 2
    first, second = [ops[i+3].operands[0].mem.disp for i in reversed(readers)]
    letter = ops[readers[0]].operands[1].mem.disp + 28*0x60
    start = ops[cmp_slot].address
    local_index = ops[readers[0]+1].operands[1].mem.disp
    stop = next(op.address for op in ops[cmp_slot:] if op.mnemonic == 'push')
    esc = next(i for i, op in enumerate(ops) if op.op_str == f'edi, dword ptr [{player:#x}]')
    # The earlier load of this global selects the initial name meshes.
    esc = next(i for i in range(esc, len(ops)-2) if ops[i].op_str == f'edi, dword ptr [{player:#x}]'
               and ops[i+1].op_str == 'edi, edi')
    esc_stop = next(op.operands[0].imm for op in ops[esc:esc+10] if op.mnemonic == 'jmp')
    chooser = pages[0x314f8]
    chooser_ops = list(decode.disasm(blob[chooser:chooser+1800], chooser))
    set_name = next(i for i,op in enumerate(chooser_ops) if op.op_str == f'esi, {page:#x}')
    assert chooser_ops[set_name-2].op_str == 'ebx, 1'
    end = next(op.address for op in chooser_ops[set_name:] if op.mnemonic == 'jmp')
    machine = original_machine(blob)
    def put(address, value):
        machine.mem_write(address, struct.pack('<I', value))
    def get(address):
        return int.from_bytes(machine.mem_read(address, 4), 'little')
    def run(pc, until):
        machine.emu_start(pc, until, count=512)
        assert machine.reg_read(UC_X86_REG_EIP) == until
    machine.reg_write(UC_X86_REG_ESP, stack + 0x8000)
    put(player, 0)
    run(chooser_ops[set_name-3].address, end)
    assert (get(player),get(slot)) == (1,page)
    machine.mem_write(first,b'ONE\0TWO\0')
    assert second == first+4
    cases = ['battle_opens_first_name']
    for current,typed,expected_next,expected_player in [(1,'ABC',page,2),(2,'XYZ',pages[0x35b14],1)]:
        put(player,current)
        put(slot,0)
        before = bytes(machine.mem_read(first,8))
        run(ops[esc].address,esc_stop)
        assert get(slot) == chooser and bytes(machine.mem_read(first,8)) == before
        cases.append(f'cancel_player_{current}')
        for i,ch in enumerate(typed):
            machine.mem_write(letter+i*0x60,bytes([ord(ch)-65]))
        put(stack+0x8000+local_index,0)
        machine.reg_write(UC_X86_REG_EBX,28*0x60)
        run(start,stop)
        expected = b'ABC\0TWO\0' if current==1 else b'ABC\0XYZ\0'
        assert bytes(machine.mem_read(first,8)) == expected
        assert (get(slot),get(player)) == (expected_next,expected_player)
        cases.append(f'commit_player_{current}')
    return dict(passed=cases,name_entry=hex(page),selector=hex(chooser),car_entry=hex(pages[0x35b14]))


if __name__ == '__main__':
    report={name:inspect(name,matrix) for name,matrix in read('menu-slot-variants').items() if name!='s2'}
    out=Path('build/verification/rally-f1/battle-name')
    out.mkdir(parents=True,exist_ok=True)
    (out/'original-routes.json').write_text(json.dumps(report,indent=2)+'\n')
    print(sum(len(row['passed']) for row in report.values()),'original cases passed')
