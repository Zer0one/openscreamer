"""Check the original setup editor's paired switches and garage return in all six images."""
import hashlib
import json
import struct
from pathlib import Path

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP

from rally_f0_page_routes import decode, directory, original_machine, profiles, read, stack


def examine(name, profile, exports):
    blob = Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest() == profiles[name]['image_sha256']
    fixups = set(json.loads(Path(exports['layout']).read_text())['fixup_sites'])
    def instructions(pc, count=1):
        return list(decode.disasm(blob[pc:pc+count*15],pc,count=count))
    is_s2 = name == 's2'
    if is_s2:
        entry, garage = 0x3e0b6, 0x3cb0d
        # Both original garage branches store this function in the page slot.
        for addr in (0x3d256, 0x3d2ad):
            ins = instructions(addr)[0]
            assert ins.operands[0].mem.disp == int(profile['slot'],16)
            assert ins.operands[1].imm == entry
        begin, switches, stop, selected = 0x3e39f, (0x3e434,0x3e4c4), 0x3e55a, -16
    else:
        pages = profile['page_pointer_correspondences']
        entry, garage = [int(pages[key]['entry'],16) for key in ('0x333dc','0x31ff4')]
        ins = list(decode.disasm(blob[entry:entry+1800],entry))
        switches = [i.address for i in ins if i.mnemonic=='jmp' and 'ptr cs:[esi +' in i.op_str]
        assert len(switches) == 2
        [begin] = [i.address for i,j in zip(ins, ins[1:]) if i.op_str=='edi, dword ptr [ebp - 4]' and j.op_str=='edi, 6']
        selected = -4
    tables = []
    for pc in switches:
        jump = instructions(pc)[0]
        table = jump.operands[0].mem.disp
        assert all(table+4*i in fixups for i in range(6))
        targets = struct.unpack_from('<6I',blob,table)
        assert len(set(targets)) == 6
        tables.append(targets)
    if not is_s2:
        stop = instructions(tables[1][0],3)[2].operands[0].imm
    slots = [instructions(t)[0].operands[1].mem.disp for t in tables[0]]
    assert [instructions(t,2)[1].operands[0].mem.disp for t in tables[1]] == slots
    assert [(offset-min(slots))//4 for offset in slots] == [0,5,2,1,3,4]
    leading = list(decode.disasm(blob[begin:switches[0]],begin))
    edit = next(i for i in leading if i.mnemonic in ('cmp','mov') and
                any(o.type==3 and o.mem.disp>0x100000 for o in i.operands))
    edit_addr = next(o.mem.disp for o in edit.operands if o.type==3 and o.mem.disp>0x100000)
    audio = next(i.operands[1].mem.disp for i in leading if i.op_str.startswith('eax, dword ptr [0x'))
    sound = next(i.operands[0].imm for i in leading if i.mnemonic=='call')
    save = next(i.operands[0].imm for i in leading if i.mnemonic=='jge')
    write = next(i for i in instructions(save,40) if i.mnemonic=='lea' and i.op_str.startswith('edi, [') and
                 i.operands[1].mem.disp > 0x100000)
    storage = write.operands[1].mem.disp
    uc = original_machine(blob)
    # A disabled original sound device takes its normal early return.
    uc.mem_map(0x500000,0x10000)
    bp = stack + 0xa000
    def put(at, v):
        uc.mem_write(at, struct.pack('<I',v))
    def get(at):
        return struct.unpack('<I', uc.mem_read(at,4))[0]
    put(audio,0x500000)
    sound_ids = []
    def on_sound(machine, address, size, data):
        sound_ids.append(machine.reg_read(UC_X86_REG_EDX))
    uc.hook_add(UC_HOOK_CODE,on_sound,begin=sound,end=sound)
    def activate(index):
        put(bp+selected,index)
        uc.reg_write(UC_X86_REG_EBP,bp)
        uc.reg_write(UC_X86_REG_ESP,stack+0x8000)
        uc.emu_start(begin,stop,count=3000)
        assert uc.reg_read(UC_X86_REG_EIP)==stop, (name,index)
    initial = [1,2,3,4,5,6]
    put(edit_addr,0)
    for i,v in enumerate(initial):
        put(bp+min(slots)+i*4,v)
    expected = initial.copy()
    cases = []
    for i,offset in enumerate(slots):
        activate(i)
        assert get(edit_addr)==1 and get(bp-8)==expected[(offset-min(slots))//4]
        put(bp-8,20+i)
        activate(i)
        expected[(offset-min(slots))//4] = 20+i
        assert get(edit_addr)==0
        assert list(struct.unpack('<6I',uc.mem_read(bp+min(slots),24)))==expected
        cases.append(i)
    page = int(profile['slot'],16)
    for row, sample in ((7,13),(6,7)):
        put(page,0)
        uc.mem_write(storage-4,b'\xa5'*32)
        activate(row)
        assert get(page)==garage and sound_ids[-1]==sample
        block = struct.pack('<6I',*expected) if row==6 else b'\xa5'*24
        assert uc.mem_read(storage-4,32)==b'\xa5'*4+block+b'\xa5'*4
    assert sound_ids == [4]*12+[13,7]
    return dict(entry=hex(entry), garage=hex(garage), switches=list(map(hex,switches)),
                targets=[list(map(hex,t)) for t in tables], component_rows=cases,
                storage_order=[0,5,2,1,3,4], actions=['discard','save'])


if __name__ == '__main__':
    exports = {row['profile']:row for row in read('exports')}
    report = {}
    for name, profile in read('menu-slot-variants').items():
        report[name] = examine(name,profile,exports[name])
        print(name,report[name]['entry'],report[name]['actions'],flush=True)
    (directory/'setup-original.json').write_text(json.dumps(report,indent=2)+'\n')
