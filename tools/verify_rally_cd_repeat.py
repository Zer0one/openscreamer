"""Run the original drive-status polling policy with a controlled drive reply."""
import hashlib
import itertools
import json
from pathlib import Path
import struct

from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX

from rally_f0_page_routes import directory, profiles, read
from verify_rally_car import Original


def exercise(image, entry):
    code = Cs(CS_ARCH_X86, CS_MODE_32)
    code.detail = True
    instructions = list(code.disasm(image[entry:entry + 125], entry))
    guards = [i.operands[0].mem.disp for i in instructions
              if i.mnemonic == 'bt' and i.op_str.startswith('dword ptr')]
    query, play = [i.operands[0].imm for i in instructions if i.mnemonic == 'call']
    clock, _, repeat, track, _ = [i.operands[1].mem.disp for i in instructions
                                  if i.op_str.startswith('eax, dword ptr') and i.mnemonic == 'mov']
    previous, = [i.operands[1].mem.disp for i in instructions if i.mnemonic == 'sub']
    reply_ptr, = [i.operands[1].mem.disp for i in instructions if i.op_str.startswith('edi,')]
    assert len(guards) == 4
    machine = Original(image)
    events = []

    def observe(cpu, address, size, data):
        if address == query:
            events.append('status')
        elif address == play:
            events.append([cpu.reg_read(UC_X86_REG_EAX), cpu.reg_read(UC_X86_REG_EDX)])

    for address in (query, play):
        machine.u.mem_write(address, b'\xc3')
        machine.u.hook_add(UC_HOOK_CODE, observe, begin=address, end=address)
    machine.i(reply_ptr, machine.KEYS)
    machine.i(track, 7)
    cases = 0
    restarts = 0
    for flags, delta, busy, loop, start in itertools.product(
            itertools.product((0, 1), repeat=4), (0, 1, 39, 40, 41, 95),
            (0, 1), (0, 1), (500, -20)):
        for address, flag in zip(guards, flags):
            machine.i(address, flag)
        machine.i(clock, start + delta)
        machine.i(previous, start)
        machine.i(repeat, loop)
        machine.u.mem_write(machine.KEYS + 3, struct.pack('<H', busy << 9))
        events.clear()
        machine.run(entry)
        poll = flags == (1, 1, 0, 0) and delta >= 40
        restart = poll and not busy and loop
        expected = ['status'] if poll else []
        if restart:
            expected.append([7, loop])
        assert events == expected, (hex(entry), flags, delta, busy, loop, events)
        assert machine.geti(previous) == (start + delta if poll else start)
        assert machine.u.reg_read(UC_X86_REG_EAX) == (7 if poll and (busy or loop) else 0)
        cases += 1
        restarts += int(bool(restart))
    return dict(entry=hex(entry), cases=cases, restarts=restarts,
                status_service=hex(query), play_service=hex(play))


def main():
    key = next(row['candidate_sha256'] for row in read('callback-closure/rally-functions')
               if row['entry'] == '0x40970')
    result = {}
    for name, profile in profiles.items():
        image = Path(profile['image']).read_bytes()
        assert hashlib.sha256(image).hexdigest() == profile['image_sha256']
        entry, = [row['entry'] for row in read('callback-closure/' + name + '-functions')
                  if row['candidate_sha256'] == key]
        result[name] = exercise(image, int(entry, 16))
    (directory / 'cd-repeat.json').write_text(json.dumps(result, indent=2) + '\n')
    print(result)


if __name__ == '__main__':
    main()
