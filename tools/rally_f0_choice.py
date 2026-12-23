"""Exercise the original CHOICE.DAT readers and writers with in-memory file I/O."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP

from rally_f0_page_routes import decode, directory, original_machine, profiles, read, stack

# Entry pairs identified by the original filenames, open modes and callers.
entries = {'rally': (0x2a51c, 0x2a8e4), 'STARTH': (0x2a5ac, 0x2a974),
           'START65L': (0x2b34c, 0x2b714), 'START65H': (0x2b3dc, 0x2b7a4),
           'rally-3dfx': (0x3b56c, 0x3b934), 's2': (0x32d07, 0x33190)}


def digest(data):
    return hashlib.sha256(data).hexdigest()


rank_entries = {'rally':0x2ce80, 'STARTH':0x2cfec, 'START65L':0x2dcb8,
                'START65H':0x2de24, 'rally-3dfx':0x3dfa0}


def rank_cases(machine, fs, name, run):
    """Use the original result handler in the mode that skips replay archiving."""
    pc = rank_entries[name]
    f = fs[pc]
    baseline = next(r for r in read('rally-functions') if r['entry']=='0x2ce80')
    assert f['candidate_sha256'] == baseline['candidate_sha256']
    mapping = {}
    for src,dst in zip(baseline['relocated_operands'],f['relocated_operands'],strict=True):
        assert src['at'] == dst['at']
        old,new = int(src['target'],16),int(dst['target'],16)
        assert mapping.setdefault(old,new) == new
    def field(at, value):
        machine.mem_write(mapping[at], struct.pack('<I',value))
    for at,value in [(0x132908,1),(0x13290c,0),(0x12a3c8,0),(0x132a28,4),
                     (0x1207f8,0),(0x119120,1),(0x132918,2),(0x13291c,3)]:
        field(at,value)
    machine.mem_write(mapping[0x132918]+8,b'NEW\0')
    groups = [mapping[0x12ad7c],mapping[0x130fec]]
    original = [(float(10+i), f'{i:03d}'.encode()+b'\0', 0, 2, 3) for i in range(15)]
    def write_rows(at, rows):
        columns = zip(*rows)
        for col, (fmt, values) in enumerate(zip(('f','4s','I','I','I'),columns,strict=True)):
            machine.mem_write(at+col*60,struct.pack('<'+fmt*15,*values))
    def read_rows(at):
        columns = [struct.unpack('<'+fmt*15,machine.mem_read(at+i*60,60))
                   for i,fmt in enumerate(('f','4s','I','I','I'))]
        return list(zip(*columns))
    out = stack+0x1100
    cases = []
    for label,time,lap,finished in [('outside',30.,40.,True),('not_finished',5.,6.,False),
                                    ('middle',16.5,18.5,True),('last',24.,24.,True),
                                    ('tie_first',10.,10.,True)]:
        for addr in groups:
            write_rows(addr,original)
        field(0x1190b8,2 if finished else 0)
        machine.mem_write(mapping[0x119ca8],struct.pack('<f',time))
        machine.mem_write(mapping[0x119cb0],struct.pack('<f',lap))
        machine.mem_write(out,struct.pack('<i',-5))
        machine.reg_write(UC_X86_REG_EAX,0)
        machine.reg_write(UC_X86_REG_EDX,out)
        run(pc)
        rank, = struct.unpack('<i',machine.mem_read(out,4))
        for j,(addr,v) in enumerate(zip(groups,(time,lap),strict=True)):
            idx = next((i for i,row in enumerate(original) if v<=row[0]),15)
            expected = list(original)
            if finished and idx<15:
                expected.insert(idx,(v,b'NEW\0',0,2,3))
            assert read_rows(addr) == expected[:15], (name,label,j)
            if j==0:
                assert rank == (-5 if not finished else -1 if idx==15 else idx)
        cases.append(dict(case=label,total_time=time,lap_time=lap,returned_index=rank))
    return cases


def exercise(name, fixture, observe=None):
    load, save = entries[name]
    blob = Path(profiles[name]['image']).read_bytes()
    assert digest(blob) == profiles[name]['image_sha256']
    fs = {int(r['entry'], 16): r for r in read(name+'-functions')}
    return exercise_image(name, fixture, blob, fs, load, save, observe)


def exercise_image(name, fixture, blob, fs, load, save, observe=None):
    reader = [int(x,16) for x in fs[load]['calls']]
    fmt, opn, write_word, close = [int(x,16) for x in fs[save]['calls']]
    assert reader[:2] == [fmt, opn] and reader[-1] == close
    ins = list(decode.disasm(blob[save:save+fs[save]['bytes']], save))
    [base] = [i.operands[1].mem.disp for i in ins if i.op_str.startswith('eax, dword ptr [eax + 0x')]
    [words] = [i.operands[1].imm for i in ins if i.mnemonic == 'cmp' and i.op_str.endswith(('0x2077','0x2140'))]
    size = words*4
    assert len(fixture) == size
    machine = original_machine(blob)
    output = bytearray()
    count = 0
    mode = 'read'
    input_data = fixture
    opens = closes = 0

    def service(uc, address, length, _):
        nonlocal count, opens, closes
        eax = uc.reg_read(UC_X86_REG_EAX)
        if address == opn:
            raw_mode = bytes(uc.mem_read(uc.reg_read(UC_X86_REG_EDX),3)).rstrip(b'\0')
            assert raw_mode == (b'wb' if mode=='write' else b'rb')
            opens += 1
            uc.reg_write(UC_X86_REG_EAX, 0 if mode=='missing' else 1)
        elif address == close:
            assert eax == 1
            closes += 1
        elif address in (reader[-2], write_word):
            assert uc.reg_read(UC_X86_REG_EDX) == 4 and uc.reg_read(UC_X86_REG_EBX) == 1
            assert uc.reg_read(UC_X86_REG_ECX) == 1
            if address == write_word:
                assert mode == 'write'
                output.extend(uc.mem_read(eax,4))
            else:
                assert mode == 'read' and count < size
                uc.mem_write(eax, input_data[count:count+4])
            count += 4
            uc.reg_write(UC_X86_REG_EAX, 1)

    for addr in (fmt, opn, reader[-2], write_word, close):
        machine.mem_write(addr, b'\xc3')
        machine.hook_add(UC_HOOK_CODE, service, begin=addr, end=addr)
    def run(pc):
        sp = stack+0x8000
        stop = stack+0xf000
        machine.reg_write(UC_X86_REG_ESP, sp)
        machine.mem_write(sp, struct.pack('<I',stop))
        machine.emu_start(pc,stop,count=1000000)
        assert machine.reg_read(UC_X86_REG_EIP)==stop and machine.reg_read(UC_X86_REG_ESP)==sp+4

    # Poison the complete destination so a missing initialization is detectable.
    machine.mem_write(base, b'\xa5'*size)
    run(load)
    decoded = bytes(machine.mem_read(base,size))
    if observe:observe("decoded",decoded)
    assert count == size and opens == closes == 1
    for i,(encoded,) in enumerate(struct.iter_unpack('<I',fixture)):
        [actual] = struct.unpack_from('<I',decoded,4*i)
        assert actual == ((encoded ^ i) - i*(0x104f1+0x1b)) & 0xffffffff
    count = 0
    mode = 'write'
    run(save)
    assert bytes(output)==fixture and count==size and opens==closes==2
    result = dict(load=hex(load),save=hex(save),image_sha256=digest(blob),decoded_base=hex(base),
                  words=words,bytes=size,file_sha256=digest(fixture),decoded_sha256=digest(decoded))
    if name != 's2':
        mode = 'missing'
        run(load)
        assert opens==3 and closes==2
        defaults = bytes(machine.mem_read(base,size))
        if observe:observe("defaults",defaults)
        first = 0x12ad7c-0x12a388
        times = struct.pack('<I',0x4560fffc)*15
        table_count = 3*7*4 + 3*7
        for index in range(table_count):
            start = first + index*300
            assert defaults[start:start+60]==times
        result.update(default_groups=table_count, slots_per_group=15, defaults_sha256=digest(defaults))
        result['rank_cases'] = rank_cases(machine, fs, name, run)
        with_rank = bytes(machine.mem_read(base,size))
        mode, count = 'write', 0
        output.clear()
        run(save)
        assert count == size
        mode, count = 'read', 0
        input_data = bytes(output)
        machine.mem_write(base,b'\xa5'*size)
        run(load)
        assert count == size and bytes(machine.mem_read(base,size)) == with_rank
        result['ranked_reload_sha256'] = digest(with_rank)
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rally',type=Path,default=Path('build/assessment/rally-dosbox/SR/CONFIG/CHOICE.DAT'))
    parser.add_argument('--s2',type=Path,required=True,help='S2 original-format CHOICE.DAT')
    args = parser.parse_args()
    rally, s2 = args.rally.read_bytes(), args.s2.read_bytes()
    report = {name:exercise(name,s2 if name=='s2' else rally) for name in entries}
    for key in ('decoded_sha256','defaults_sha256'):
        assert len({r[key] for n,r in report.items() if n!='s2'})==1
    (directory/'choice-roundtrip.json').write_text(json.dumps(report,indent=2)+'\n')
    for name,r in report.items():
        print(name,r['bytes'],'bytes verified in both directions')
