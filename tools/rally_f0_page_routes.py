"""F0 evidence from the five relocated SR images. Run from the checkout root."""
import hashlib
import json
import struct
import subprocess
import tempfile
from collections import defaultdict
from pathlib import Path

from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86 import X86_OP_MEM, X86_REG_ESP
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EIP, UC_X86_REG_ESP

from rally_menu_fixups import directory, profiles

decode = Cs(CS_ARCH_X86, CS_MODE_32)
decode.detail = True
stack = 0x400000


def read(name):
    return json.loads((directory / (name + '.json')).read_text())


def memory_operand(instruction, base=0):
    [operand] = [op.mem for op in instruction.operands if op.type == X86_OP_MEM]
    assert operand.base == base and operand.index == 0
    return operand.disp


def name_cases(blob, page, multiplayer, attract, slot):
    instructions = list(decode.disasm(blob[page:page + 4096], page))
    by_pc = {i.address: n for n, i in enumerate(instructions)}
    [start] = [n for n, i in enumerate(instructions[:-3])
               if i.op_str == 'edi, 0x41f00000' and instructions[n+3].op_str == 'eax, 8']
    dispatch = instructions[start:start+26]
    assert dispatch[8].op_str == 'eax, 0x20' and dispatch[14].op_str == 'eax, 0x10'
    esc = by_pc[dispatch[10].operands[0].imm]
    enter = by_pc[dispatch[15].operands[0].imm]
    event = memory_operand(dispatch[1])
    mode = memory_operand(instructions[esc])
    dialog = memory_operand(instructions[enter])
    answer = stack + memory_operand(instructions[enter+3], X86_REG_ESP)
    running = memory_operand(instructions[enter+7])
    fade = memory_operand(instructions[enter+9])
    end = dispatch[25].address
    assert memory_operand(dispatch[25]) == dialog
    [tick] = [n for n, i in enumerate(instructions) if i.mnemonic == 'fsub'
              and n > start and instructions[n+1].mnemonic == 'fldz'
              and instructions[n-5].mnemonic == 'test']
    idle = instructions[tick-5].address
    tick_end = instructions[tick-4].operands[0].imm
    delta = memory_operand(instructions[tick])
    timer = stack + memory_operand(dispatch[2], X86_REG_ESP)
    # Read the six camera fields immediately before the renderer consumes them.
    [depth] = [i for i,op in enumerate(instructions) if op.op_str == 'edi, 0xfffff380']
    camera = original_machine(blob)
    backdrop = instructions[depth+1]
    assert backdrop.mnemonic == 'call'
    first = depth-2 if instructions[depth-2].op_str == 'ecx, 0x3e8' else depth
    camera.emu_start(instructions[first].address, backdrop.address)
    setup = instructions[depth+2:]
    publish = next(op for op in setup if op.mnemonic == 'call')
    camera.emu_start(setup[0].address, publish.address)
    camera_record = camera.reg_read(UC_X86_REG_EAX)
    pose = struct.unpack('<6i', camera.mem_read(camera_record,24))
    assert pose == (10,1024,0,0,1000,-3200), pose
    branches = []

    def put(address, value):
        machine.mem_write(address, struct.pack('<I', value))

    def get(address):
        return struct.unpack('<I', machine.mem_read(address, 4))[0]

    def execute(pc, stop):
        machine.emu_start(pc, stop, count=128)
        assert machine.reg_read(UC_X86_REG_EIP) == stop

    def state():
        return [get(dialog), get(answer), get(running), get(slot)]

    # Inputs are already decoded navigation events. Rendering and device polling
    # are outside the tested instruction ranges. Preserve state between events.
    machine = original_machine(blob)
    machine.reg_write(UC_X86_REG_ESP, stack)
    for address, value in [(mode, 0), (dialog, 0), (running, 1), (slot, 0), (fade, 0)]:
        put(address, value)
    opened = 0xffffffff
    sequence = [
        ('open', 32, [opened, 0, 1, 0]), ('select_no', 8, [opened, 1, 1, 0]),
        ('accept_no', 16, [0, 1, 1, 0]), ('reopen', 32, [opened, 1, 1, 0]),
        ('confirm_retained_no', 16, [0, 1, 1, 0]), ('open_to_cancel', 32, [opened, 1, 1, 0]),
        ('escape_prompt', 32, [0, 1, 1, 0]), ('open_again', 32, [opened, 1, 1, 0]),
        ('select_yes', 4, [opened, 0, 1, 0]), ('accept_yes', 16, [opened, 0, 0, 0])]
    for label, key, expected in sequence:
        put(event, key)
        execute(dispatch[0].address, end)
        assert state() == expected, (label, state(), expected)
        branches.append(dict(case=label, output=state()))
    put(mode, 1)
    put(dialog, 0)
    put(event, 32)
    execute(dispatch[0].address, end)
    assert get(slot) == multiplayer
    branches.append(dict(case='multiplayer_escape', destination=hex(get(slot))))

    for label, elapsed, modal, transition, target in [
            ('before_timeout', 0.25, 0, 0, 0), ('exact_timeout', 1.0, 0, 0, 0),
            ('expired', 1.25, 0, 0, attract), ('modal', 1.25, opened, 0, 0),
            ('transition_in_progress', 1.25, 0, 0x3f800000, 0)]:
        put(dialog, modal)
        put(slot, 0)
        put(fade, transition)
        machine.mem_write(timer, struct.pack('<f', 1))
        machine.mem_write(delta, struct.pack('<f', elapsed))
        execute(idle, tick_end)
        assert get(slot) == target, (label, hex(get(slot)), hex(target))
        branches.append(dict(case=label, destination=hex(get(slot))))
    return dict(camera_angles_position=pose, entry=hex(page), events=hex(dispatch[0].address), timeout=hex(idle),
                output_fields=['dialog', 'answer', 'running', 'next_page'], cases=branches)


# Original entries recorded independently in the F0 presentation census.
hud_entries = {
    'rally': (0x3a4b0, 0x3af88), 'STARTH': (0x3a834, 0x3b310),
    'START65L': (0x3b160, 0x3bc38), 'START65H': (0x3b4f0, 0x3bfcc),
    'rally-3dfx': (0x4b6c4, 0x4c1a0), 's2': (0x457d6, 0x46aca),
}


def attract_setup_cases(blob, entry, name_page, page_slot):
    instructions = list(decode.disasm(blob[entry:entry+768],entry))
    end = next(i for i,op in enumerate(instructions) if op.mnemonic=='ret')
    calls = [op for op in instructions[:end] if op.mnemonic=='call']
    assert len(calls)==13
    # The third call reads the localized text. Stop at the fourth (race
    # service), then supply its normal and user-interrupted return values.
    race = calls[3]
    text_name = instructions[12].operands[1].imm
    assert blob[text_name:text_name+8]==b'attract\0'
    index_address = memory_operand(instructions[18])
    entrants = memory_operand(instructions[22])
    track = memory_operand(instructions[23])
    difficulty = memory_operand(instructions[25])
    mode = memory_operand(instructions[31])
    assert track==entrants+4
    cases=[]
    for status in (0,0x11d7):
        machine=original_machine(blob)
        for index in range(3):
            machine.reg_write(UC_X86_REG_ESP,stack+0x8000)
            machine.mem_write(difficulty,struct.pack('<I',2))
            machine.mem_write(index_address,struct.pack('<I',index))
            for service in calls[:3]:
                target=service.operands[0].imm
                machine.mem_write(target,b'\xc3')
            machine.emu_start(entry,race.address,count=1024)
            assert machine.reg_read(UC_X86_REG_EIP)==race.address
            def word(address):return struct.unpack('<I',machine.mem_read(address,4))[0]
            assert word(difficulty)==0
            ids=[word(entrants+0x14+i*44) for i in range(6)]
            assert (word(entrants),word(mode),word(track),ids)==(6,0x80,index+2,[0,1,2,3,0,1])
            machine.reg_write(UC_X86_REG_EAX,status)
            machine.emu_start(race.address+race.size,calls[7].address,count=128)
            assert machine.reg_read(UC_X86_REG_EIP)==calls[7].address
            assert word(index_address)==(index+1)%3 and word(page_slot)==name_page
            cases.append(dict(index=index,track=index+2,entrant_ids=ids,difficulty=word(difficulty),race_return=status,
                              next_index=word(index_address),next_page=hex(word(page_slot))))
    return dict(text='LOCAL.DAT/ATTRACT.TXT',race=hex(race.operands[0].imm),cases=cases)


def original_machine(blob):
    uc = Uc(UC_ARCH_X86, UC_MODE_32)
    uc.mem_map(0, (len(blob) + 4095) & ~4095)
    uc.mem_write(0, blob)
    uc.mem_map(stack, 0x10000)
    uc.reg_write(UC_X86_REG_ESP, stack + 0x8000)
    uc.reg_write(UC_X86_REG_EBP, stack + 0x8100)
    return uc


def race_cases(name, blob, demo):
    selector, instruments = hud_entries[name]
    ins = list(decode.disasm(blob[selector:selector+160], selector))
    first = next(i for i in ins if i.mnemonic == 'test' and i.op_str.endswith(', 0x80'))
    mode = memory_operand(first)
    machine = original_machine(blob)
    results = {}
    for flags, stop in [(0, instruments), (0x40, instruments), (0x80, demo), (0xc0, demo)]:
        machine.mem_write(mode, bytes([flags]))
        machine.emu_start(first.address, stop, count=64)
        assert machine.reg_read(UC_X86_REG_EIP) == stop
        results[hex(flags)] = hex(stop)
    return results


def skip_demo_cases(blob, demo):
    ins = list(decode.disasm(blob[demo:demo+240], demo))
    # Start immediately after the original poll and supply its returned status.
    start = next(n for n,i in enumerate(ins) if i.mnemonic == 'test' and i.op_str == 'eax, eax')
    [key] = [n for n,i in enumerate(ins) if i.op_str == 'eax, 0x10' and i.mnemonic == 'cmp']
    fade = memory_operand(ins[start+2])
    event = memory_operand(ins[key-1])
    end = ins[key+1].operands[0].imm
    assert ins[key+1].mnemonic == 'jb' and ins[key+3].op_str == 'eax, 0x20'
    machine = original_machine(blob)
    results = []
    for keycode, polled, initial, expected in [
            (16, 1, 0, 0x3f800000), (32, 1, 0, 0x3f800000), (8, 1, 0, 0),
            (16, 0, 0, 0), (32, 1, 0x3f000000, 0x3f000000)]:
        machine.mem_write(event, struct.pack('<I', keycode))
        machine.mem_write(fade, struct.pack('<I', initial))
        machine.reg_write(UC_X86_REG_EAX, polled)
        machine.emu_start(ins[start].address, end, count=48)
        assert machine.reg_read(UC_X86_REG_EIP) == end
        [actual] = struct.unpack('<I', machine.mem_read(fade, 4))
        assert actual == expected
        results.append(dict(event=keycode, polled=polled, before=hex(initial), after=hex(actual)))
    return results


def isolated_page(blob, address):
    # Inspect possible unaligned pointer words and E8/E9 relative operands,
    # including bytes Ghidra did not decode. Record candidates, not call sites.
    word = struct.pack('<I', address)
    pointers = []
    pos = blob.find(word)
    while pos >= 0:
        pointers.append(hex(pos))
        pos = blob.find(word, pos+1)
    relative = [hex(pos) for pos in range(len(blob)-4) if blob[pos] in (0xe8, 0xe9)
                and pos+5+struct.unpack_from('<i', blob, pos+1)[0] == address]
    return dict(entry=hex(address), absolute_words=pointers, near_call_or_jump=relative,
                preceding_bytes=blob[address-12:address].hex())


def page_paths(pages, edges, dispatcher):
    names = {hex(address): base for base, address in pages.items()}
    root = hex(pages['0x31e44'])
    paths = {root: []}
    queue = [root]
    for source in queue:
        for site in edges[source]:
            target = site['target']
            if target in names and target not in paths:
                paths[target] = paths[source] + [dict(owner=source, **site)]
                queue.append(target)
    rows = {}
    for entry, base in names.items():
        direct = [dict(owner=owner, **site) for owner, sites in edges.items()
                  for site in sites if site['target'] == entry]
        rows[base] = dict(entry=entry, possible_page_path=paths.get(entry),
                          dispatcher_store=any(s['owner'] == dispatcher for s in direct),
                          incoming_stores=direct)
    return rows


def native_prompt_sequence():
    source = r"""
#include "screamerrally/sr_menu_state.h"
#include <stdio.h>
int main(void) {
    rally_name_entry name;
    rally_name_init(&name, "ABC");
    int keys[] = {RALLY_NAV_ESCAPE, RALLY_NAV_RIGHT, RALLY_NAV_ENTER,
                  RALLY_NAV_ESCAPE, RALLY_NAV_ENTER, RALLY_NAV_ESCAPE, RALLY_NAV_ESCAPE,
                  RALLY_NAV_ESCAPE, RALLY_NAV_LEFT, RALLY_NAV_ENTER};
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
        int result = rally_name_event(&name, keys[i], 0);
        printf("%d %d %d\n", name.quit, name.answer, result);
    }
}
"""
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / 'name'
        subprocess.run(['cc', '-Iport/src', '-x', 'c', '-', 'port/src/screamerrally/sr_menu_state.c','port/src/screamerrally/sr_save_choice.c',
                        '-o', str(binary)], input=source, text=True, check=True)
        lines = subprocess.check_output([str(binary)], text=True).splitlines()
    return [dict(zip(('dialog', 'answer', 'result'), map(int, line.split()), strict=True))
            for line in lines]


def main():
    matrix = read('menu-slot-variants')
    stores = read('page-write-evidence')
    report = {}
    presentation = read('presentation-owners')
    for name, verified in stores.items():
        blob = Path(profiles[name]['image']).read_bytes()
        digest = hashlib.sha256(blob).hexdigest()
        assert digest == profiles[name]['image_sha256']
        row = matrix[name]
        pages = {key: int(v['entry'], 16) for key, v in row['page_pointer_correspondences'].items()}
        cases = name_cases(blob, pages['0x34d60'], pages['0x314f8'], pages['0x31e44'], int(row['slot'], 16))
        edges = defaultdict(list)
        for site in verified['entries']:
            assert site['evidence']
            for owner in site['owners']:
                edges[owner].append(dict(store=site['site'], target=site['expected']))
        isolated = isolated_page(blob, pages['0x31190'])
        assert isolated['absolute_words'] == row['page_pointer_correspondences']['0x31190']['operand_sites']
        assert not isolated['near_call_or_jump']
        report[name] = dict(image_sha256=digest, name_cases=cases, stores_by_owner=edges,
                            pages=page_paths(pages, edges, row['dispatcher']),
                            self_registering_page=isolated,
                            attract_setup=attract_setup_cases(blob,pages['0x31e44'],pages['0x34d60'],int(row['slot'],16)),
                            demo_input=skip_demo_cases(blob, int(presentation[name][0],16)),
                            hud_targets=race_cases(name, blob, int(presentation[name][0],16)))
        print(name, len(cases['cases']), 'original branch cases')
    ref = Path(profiles['s2']['image']).read_bytes()
    assert hashlib.sha256(ref).hexdigest() == profiles['s2']['image_sha256']
    report['s2'] = dict(hud_targets=race_cases('s2', ref, int(presentation['s2'][0],16)))
    report['native_name_sequence'] = native_prompt_sequence()
    for name in stores:
        for native,case in zip(report['native_name_sequence'],report[name]['name_cases']['cases'][:10],strict=True):
            dialog,answer,running,_ = case['output']
            assert native == dict(dialog=int(bool(dialog)), answer=answer, result=0 if running else 2), (name,case,native)
    (directory/'page-routes.json').write_text(json.dumps(report, indent=2)+'\n')


if __name__ == '__main__':
    main()
