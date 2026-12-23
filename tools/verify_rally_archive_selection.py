"""Exercise the two archive roots and follow the UNR request to the original archive opener."""
import hashlib
import json
from pathlib import Path

from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESP, UC_X86_REG_EIP
from rally_f0_page_routes import directory, profiles, read, stack
from rally_f0_replays import Original, STOP, u32


def check(name, meta):
    image = Path(meta['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest() == meta['image_sha256']
    functions = read(f'callback-closure/{name}-functions')
    ops = {r['entry']: r['instructions'] for r in read(f'callback-closure/{name}-facts')['functions']}
    if name == 'rally':
        setter = '0x3e988'
    elif name == 's2':
        setter = '0x4b3f3'  # Two library copies in the S2 spline loader.
    else:
        setter = read(f'callback-closure/rally--{name}-bodies')['matches']['0x3e988']['target']
    def targets(row):
        return [int(o['target'], 16) for o in row['relocated_operands'] if 'target' in o]
    [reader] = [r for r in functions if {b'%s.UNR', b'OBJ_LST'}.issubset(
        {image[t:t+12].split(b'\0')[0] for t in targets(r)})]
    instructions = ops[reader['entry']]
    calls = [int(i['text'].split()[1], 16) for i in instructions if i['text'].startswith('CALL ')][:2]
    assert len(calls) == 2
    inputs = [int(i['text'].split(',')[1], 16) for i in ops[setter]
              if i['text'].startswith('MOV '+('EAX' if name == 's2' else 'EDI')+',0x')]
    assert len(inputs) == 2 and inputs[1] - inputs[0] == 52
    first_address = next(i['text'] for i in instructions if i['text'].startswith(('PUSH 0x','MOV EAX,0x')))
    basename = int(first_address[first_address.index('0x'):],16)
    game = Original.from_image(image, {})
    uc = game.machine
    count = 0
    for first in (b'', b'MAP1.DAT', b'DATA\\SCENE03A.DAT', b'A'*47):
        for second in (b'', b'GARAGE.DAT', b'DATA\\MAP7.DAT', b'B'*47):
            for src, value in zip((stack+0x1000, stack+0x1100), (first, second), strict=True):
                uc.mem_write(src, value+b'\0')
            for addr in inputs:
                uc.mem_write(addr, b'\xa5'*52)
            game.run(int(setter, 16), stack+0x1000, stack+0x1100)
            for addr, value in zip(inputs, (first, second), strict=True):
                assert bytes(uc.mem_read(addr,52)) == (value+b'\0').ljust(52,b'\xa5')
            for track in (b'MAP1', b'MAP7', b'SCENE03A'):
                uc.mem_write(basename,track+b'\0')
                uc.mem_write(stack+0x8000, u32(STOP))
                uc.reg_write(UC_X86_REG_ESP,stack+0x8000)
                uc.emu_start(int(reader['entry'],16), calls[1], count=100000)
                assert uc.reg_read(UC_X86_REG_EIP)==calls[1]
                for reg, expected in ((UC_X86_REG_EDX,second),(UC_X86_REG_EBX,track+b'.UNR'),(UC_X86_REG_ECX,b'rb')):
                    assert game.string(uc.reg_read(reg)) == expected
                count += 1
    return dict(image_sha256=meta['image_sha256'],setter=setter,unr_reader=reader['entry'],
                archive_open=hex(calls[1]),archive_roots=list(map(hex,inputs)),selectors=16,member_requests=count)


if __name__ == '__main__':
    report = {name: check(name,meta) for name,meta in profiles.items()}
    (directory/'archive-selection.json').write_text(json.dumps(report,indent=2)+'\n')
    for name,row in report.items():
        print(name,row)
