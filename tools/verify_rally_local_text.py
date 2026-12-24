"""Compare complete localized string tables with DOS, including the final sentinel."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP

from dat_container import read_container
from lzw import lzw_decode
from rally_f0_page_routes import directory, profiles, read, stack
from rally_f0_replays import Original, STOP, u32


def original_reader(name, meta):
    image = Path(meta['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest() == meta['image_sha256']
    entry = 0x29d00
    if name == 's2':
        entry = 0x32443
    elif name != 'rally':
        entry = int(read(f'callback-closure/rally--{name}-bodies')['matches'][hex(entry)]['target'], 16)
    row, = [r for r in read(f'callback-closure/{name}-facts')['functions'] if r['entry'] == hex(entry)]
    calls = [int(i['text'].split()[1], 16) for i in row['instructions'] if i['text'].startswith('CALL 0x')]
    opener, line = calls[2], calls[4]
    alloc, rewind = (calls[7], calls[9]) if name == 's2' else (calls[5], calls[7])
    assert calls.count(line) == 2
    game = Original.from_image(image, {})
    machine = game.machine
    data_addr, pool, pointers = 0x900000, 0x910000, 0x920000
    machine.mem_map(data_addr, 0x30000)
    state = {}

    def service(uc, pc, size, user):
        a = uc.reg_read(UC_X86_REG_EAX)
        if pc == opener:
            uc.mem_write(a, bytes(0xb0))
            uc.mem_write(a + 8, u32(len(state['data'])))
            uc.mem_write(a + 0x14, u32(1))
            uc.mem_write(a + 0x1c, u32(data_addr))
            result = 0
        elif pc == alloc:
            state['allocation'] = uc.reg_read(UC_X86_REG_EBX)
            result = pool
        elif pc == rewind:
            uc.mem_write(a + 0xc, u32(0))
            uc.mem_write(a + 0x18, u32(0))
            result = 0
        else:
            result = 0
        uc.reg_write(UC_X86_REG_EAX, result)

    for address in (opener, alloc, rewind, calls[-1]):
        machine.mem_write(address, b'\xc3')
        machine.hook_add(UC_HOOK_CODE, service, begin=address, end=address)

    def request(data):
        state.update(data=data, allocation=None)
        if data:
            machine.mem_write(data_addr, data)
        machine.mem_write(pointers, b'\xa7' * 2048)
        machine.mem_write(stack + 0x1000, b'STRINGS\0')
        sp = stack + 0x8000
        machine.mem_write(sp, u32(STOP))
        for reg, value in ((UC_X86_REG_EAX, stack + 0x1000), (UC_X86_REG_EDX, pointers), (UC_X86_REG_ESP, sp)):
            machine.reg_write(reg, value)
        machine.emu_start(entry, STOP, count=2000000)
        assert machine.reg_read(UC_X86_REG_EIP) == STOP and machine.reg_read(UC_X86_REG_EAX) == pool
        result = []
        offset = 0
        for address, in struct.iter_unpack('<I', machine.mem_read(pointers, 2048)):
            if address == 0xffffffff:
                assert offset == state['allocation']
                return result
            assert address == pool + offset
            word = bytes(machine.mem_read(address, 256)).split(b'\0', 1)[0]
            offset += len(word) + 1
            result.append(word)
        raise AssertionError('missing DOS table sentinel')
    return request, dict(strings=hex(entry), line=hex(line))


def main():
    archive = Path('build/assessment/series/rally-cd/DATA/LOCAL.DAT')
    raw, entries = read_container(archive)
    cases = {}
    for member in entries:
        assert member['method'] == 3
        start = member['offset']
        cases[member['name']] = lzw_decode(raw[start:start + member['stored']], expected=member['uncompressed'])
    cases['mixed'] = b'\r\n*comment\r\n#\r\n \t*literal\nA\rB\tC\n' + b'D' * 255 + b'\nlast unterminated'
    with tempfile.TemporaryDirectory() as work:
        native = Path(work) / 'local-text'
        code = '''#include "screamerrally/sr_menu_text.h"
#include <string.h>
int main(void){
    static rally_text_line lines[512];
    int count=rally_read_local_lines(stdin,lines,512);
    for(int i=0;i<count;++i) fwrite(lines[i],1,strlen(lines[i])+1,stdout);
    return ferror(stdin)||ferror(stdout);
}'''
        subprocess.run(['cc', '-Iport/src', '-x', 'c', '-', '-o', native], input=code, text=True, check=True)
        measured = {}
        for name, meta in profiles.items():
            load, entries = original_reader(name, meta)
            rows = {}
            for key, data in cases.items():
                expected = load(data)
                result = subprocess.run([native], input=data, capture_output=True, check=True).stdout
                assert result == b''.join(word + b'\0' for word in expected), (name, key)
                rows[key] = dict(lines=len(expected), maximum=max(map(len, expected)),
                                 sha256=hashlib.sha256(result).hexdigest())
            measured[name] = dict(image_sha256=meta['image_sha256'], entries=entries, cases=rows)
    (directory / 'local-text.json').write_text(json.dumps(measured, indent=2) + '\n')
    print({name: row['cases']['STRINGS.TXT']['lines'] for name, row in measured.items()})


if __name__ == '__main__':
    main()
