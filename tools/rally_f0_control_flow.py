"""Reconcile indirect jumps, register calls and unowned direct edges in the pinned exports."""
import hashlib
import json
import struct
from pathlib import Path

from rally_f0_page_routes import decode, directory, profiles, read


def write_json(path, data):
    path.write_text(json.dumps(data, indent=2) + '\n')


def operand_targets(blob, at, count, fixups, code):
    result = []
    for offset in range(at, at + count * 4, 4):
        assert offset in fixups
        value, = struct.unpack_from('<I', blob, offset)
        assert value in code
        result.append(hex(value))
    return result


def jump_record(name, blob, site, setup, fixups, code):
    pc = int(site['address'], 16)
    ins = next(decode.disasm(blob[pc:pc+12], pc))
    if site['address'] in setup['switches']:
        idx = setup['switches'].index(site['address'])
        base = ins.operands[0].mem.disp
        targets = operand_targets(blob, base, 6, fixups, code)
        assert targets == setup['targets'][idx]
        return dict(contract='setup component switch', targets=targets)
    if ins.op_str == 'eax':
        assert name == 'rally-3dfx'
        assert blob[pc-10:pc] == bytes.fromhex('c607e983e80589470161')
        imports = json.loads(Path('build/assessment/rally-re/3dfx-import-calls.json').read_text())
        for item in imports:
            stub = item['target']
            assert blob[stub] == 0xe8 and stub + 5 + struct.unpack_from('<i', blob, stub+1)[0] == 0xdfd8c
        return dict(contract='Glide import stub patches itself to JMP rel32 and retries',
                    named_calls=len(imports), names=sorted({i['name'] for i in imports}))
    index = ins.reg_name(ins.operands[0].mem.index)
    assert index in ('eax', 'edx') and ins.operands[0].mem.scale == 4
    count = 64 if index == 'eax' else 8
    base = ins.operands[0].mem.disp
    targets = operand_targets(blob, base, count, fixups, code)
    assert base + count * 4 not in fixups
    if index == 'eax':
        assert blob[pc-3:pc] == bytes.fromhex('83ec2c')
        assert next(decode.disasm(blob[int(targets[0], 16):], int(targets[0], 16))).mnemonic.startswith('fdiv')
    else:
        assert blob[pc-2:pc] == bytes.fromhex('dec1')
        assert blob[pc-160:pc].count(bytes.fromhex('11d2')) >= 2
    return dict(contract='x87 division dispatch' if index == 'eax' else 'x87 signed quadrant dispatch',
                table=hex(base), index=index, targets=targets)


def register_call(blob, row, site, body, fixups, code):
    entry = int(row['entry'], 16)
    pc = int(site['address'], 16)
    ops = list(decode.disasm(blob[entry:pc+2], entry))
    if blob[pc-5:pc] == bytes.fromhex('8b44241060'):
        assert [op.mnemonic for op in ops[:12]] == ['mov', 'pushal'] + ['mov', 'push'] * 5
        assert all(op.op_str == 'eax' for op in ops[3:12:2])
        assert ops[2].address + 1 in fixups
        target = ops[2].operands[1].imm
        [call] = [i for i in body if i['at'] == site['address']]
        assert any(r['target'] == hex(target) and r['type'] == 'COMPUTED_CALL' for r in call['references'])
        # The fall-through to CALL can branch over one early return. No other
        # instructions on this path change ESP until PUSHAD saves the registers.
        assert [i.mnemonic for i in ops[12:-3] if i.mnemonic in
                ('push','pop','pushal','popal','call','ret','jmp')]==['popal','ret']
        # This is the CD driver, not a game network packet. Follow its direct
        # call to the DPMI real-mode interrupt simulator.
        helper = next(i for i in decode.disasm(blob[target:target+64],target) if i.mnemonic=='call')
        driver = helper.operands[0].imm
        service = [(i.mnemonic,i.op_str) for i in decode.disasm(blob[driver:driver+80],driver)]
        for op in [('mov','ax, 0x1510'),('mov','bl, 0x2f'),('mov','ax, 0x300'),('int','0x31')]:
            assert op in service
        return dict(contract='MSCDEX request via DPMI real-mode interrupt simulation',
                    targets=[hex(target)], driver=hex(driver))
    ranges = {op.operands[0].reg: op for op in ops if op.mnemonic == 'mov'
              and op.op_str.startswith(('esi, 0x','edi, 0x'))}
    assert len(ranges) == 2
    start, stop = [i.operands[1].imm for i in ranges.values()]
    assert start < stop and (stop-start) % 6 == 0
    assert 'esi, 6' in [i.op_str for i in ops if i.mnemonic=='add']
    assert 'eax, dword ptr [ebx + 2]' in [i.op_str for i in ops]
    end_pc = int(body[-1]['at'],16)
    assert bytes.fromhex('c60302') in blob[pc:end_pc]
    records = []
    for addr in range(start, stop, 6):
        state, priority, target = struct.unpack_from('<BBI', blob, addr)
        assert not target or (addr + 2 in fixups and target in code)
        records.append(dict(state=state, priority=priority,target=hex(target)))
    return dict(contract='runtime priority record dispatch', start=hex(start), end=hex(stop), records=records)


def unowned_edges(blob, row, body):
    [target] = row['unowned_direct_targets']
    refs = [i for i in body if i['text'].startswith('CALL') and any(r['target']==target for r in i['references'])]
    [call] = refs
    pc = int(call['at'],16)
    if call['text'].startswith('CALLF ['):
        assert blob[pc:pc+2] == bytes.fromhex('ff1d')
        assert struct.unpack_from('<I',blob,pc+2)[0] == int(target,16)
        return dict(contract='indirect far call; exported target is the pointer slot', pc=hex(pc), slot=target)
    # CALL main_table_end; POP EDI; RET returns the address of inline data
    # to the outer caller. The callee consumes the supposed return address.
    entry = int(row['entry'],16)
    end = entry + 5 + struct.unpack_from('<i',blob,entry+1)[0]
    assert blob[entry]==0xe8 and blob[end:end+2] == bytes.fromhex('5fc3')
    data = blob[entry+5:end]
    powers = b''.join(struct.pack('<II', (10**i) >> 32, (10**i) & 0xffffffff) for i in range(20))
    assert powers in data and entry+5 <= pc < end
    return dict(contract='inline decimal table after CALL/POP; no fall-through',
                pc=hex(pc), rejected_target=target, data=[hex(entry+5),hex(end)])


def audit(name, meta):
    image = Path(meta['image'])
    blob = image.read_bytes()
    assert hashlib.sha256(blob).hexdigest() == meta['image_sha256']
    layout = image.with_name(image.stem.replace('3dfx-fixed','3dfx')+'-layout.json')
    le = json.loads(layout.read_text())
    [code_obj] = [obj for obj in le['objects'] if obj['base'] <= int(meta['crt_entry'], 16) < obj['base'] + obj['vsize']]
    code = range(code_obj['base'], code_obj['base'] + code_obj['vsize'])
    fixups = set(le['fixup_sites'])
    bodies = {f['entry']: f['instructions'] for f in read(name+'-facts')['functions']}
    setup = read('setup-original')[name]
    jumps, calls, edges = {}, {}, {}
    for row in read(name+'-census'):
        body = bodies[row['entry']]
        for site in row['indirect_flows']:
            if site['category']=='unresolved_jump':
                jumps[site['address']] = jump_record(name, blob, site, setup, fixups, code)
            if site['instruction']=='CALL EAX':
                calls[site['address']] = register_call(blob, row, site, body, fixups, code)
        if row['unowned_direct_targets']:
            edges[row['entry']] = unowned_edges(blob, row, body)
    assert len(jumps) == meta['indirect_categories']['unresolved_jump']
    assert len(calls)==3 and len(edges)==2
    return dict(image_sha256=meta['image_sha256'], jumps=jumps, register_calls=calls, unowned_edges=edges)


if __name__ == '__main__':
    results = {name:audit(name, meta) for name, meta in profiles.items()}
    write_json(directory/'control-flow-review.json', results)
    for name, record in results.items():
        print(name, *(len(record[k]) for k in ('jumps','register_calls','unowned_edges')))
