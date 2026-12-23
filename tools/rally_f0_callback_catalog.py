"""Per-site evidence for the near callback calls in each of the six original exports."""
import json
import struct
from collections import Counter, defaultdict
from pathlib import Path

from rally_f0_control_flow import audit
from rally_f0_page_routes import decode, directory, profiles, read


def formatter_targets(blob, rows, owner, sites):
    entry = int(owner, 16)
    start = list(decode.disasm(blob[entry:entry+64],entry))
    assert any(i.op_str=='dword ptr [esp + 0x11c], ecx' and i.mnemonic=='mov' for i in start)
    # Both callers pass a relocated immediate in ECX. Distinguish the buffer
    # sink (which adds a terminator) from the stream sink.
    callers = [r for r in rows if owner in r['calls']]
    assert len(callers)==2
    sinks = {}
    for r in callers:
        ops = []
        for span in r['body_ranges']:
            lo,hi = int(span['start'],16), int(span['end'],16)+1
            ops.extend(decode.disasm(blob[lo:hi],lo))
        [site] = [idx for idx,op in enumerate(ops) if op.mnemonic=='call' and op.op_str==owner]
        before = ops[:site]
        set_ecx = next(i for i in reversed(before) if i.op_str.startswith('ecx,'))
        assert set_ecx.mnemonic=='mov' and set_ecx.op_str.startswith('ecx, 0x')
        assert not any(i.mnemonic in ('call','jmp') for i in before if set_ecx.address<i.address)
        sinks[r['entry']]=hex(set_ecx.operands[1].imm)
    return dict(status='known direct callers', contract='formatted output via character sink',
                sinks=sinks,sites=sites)


def catalog(name, meta):
    image = Path(meta['image'])
    blob = image.read_bytes()
    flow = audit(name,meta)
    le = json.loads(image.with_name(image.stem.replace('3dfx-fixed','3dfx')+'-layout.json').read_text())
    refs = defaultdict(list)
    for addr in le['fixup_sites']:
        refs[struct.unpack_from('<I',blob,addr)[0]].append(addr)
    facts = read(name+'-facts')
    operand_owners = {}
    for row in facts['functions']:
        for i in row['instructions']:
            at = int(i['at'],16)
            for ref in i['references']:
                if ref['type'] in ('WRITE','READ','DATA','READ_WRITE'):
                    dest = int(ref['target'],16)
                    for p in refs.get(dest, []):
                        if at <= p < at+i['length']:
                            operand_owners[p] = dict(pc=i['at'],access=ref['type'])
    rows = read(name+'-census')
    pages = read('menu-slot-variants')[name]
    renderer = read('original-render-tables')['profiles'][name]
    report = {}
    for row in rows:
        near = [s for s in row['indirect_flows'] if s['category']=='callback_or_function_pointer']
        format_sites = [s['address'] for s in near if s['instruction']=='CALL dword ptr [ESP + 0x11c]']
        if format_sites:
            assert len(format_sites)==9
            sinks = formatter_targets(blob,rows,row['entry'],format_sites)
        for s in near:
            pc = s['address']
            op = next(decode.disasm(blob[int(pc,16):int(pc,16)+16],int(pc,16)))
            if pc in flow['register_calls']:
                evidence = dict(status='register contract', **flow['register_calls'][pc])
            elif pc == pages['call']:
                evidence = dict(status='page dispatch', slot=pages['slot'],
                                evidence='menu-slot-variants.json')
            elif pc in renderer['dispatch_sites']:
                evidence = dict(status='material dispatch', evidence='original-render-tables.json')
            elif pc in format_sites:
                evidence = {k:v for k,v in sinks.items() if k!='sites'}
            elif op.op_str.startswith('dword ptr [0x'):
                slot = op.operands[0].mem.disp
                obj = next(o for o in le['objects'] if o['base'] <= slot < o['base']+o['vsize'])
                assert slot+4 <= obj['base']+obj['vsize']
                value = int.from_bytes(blob[slot:slot+4],'little')
                references = {hex(p):operand_owners.get(p,{'access':'unclassified use'})
                              for p in refs[slot]}
                evidence = dict(status='absolute slot, initial value and literal references',
                                slot=hex(slot), initial_value=hex(value), references=references)
            else:
                evidence = dict(status='target provenance open')
            report[pc] = dict(owner=row['entry'], instruction=s['instruction'], **evidence)
    assert len(report)==meta['indirect_categories']['callback_or_function_pointer']
    return dict(image_sha256=meta['image_sha256'],calls=report,
                counts=dict(Counter(v['status'] for v in report.values())))


if __name__=='__main__':
    report={name:catalog(name,meta) for name,meta in profiles.items()}
    (directory/'callback-catalog.json').write_text(json.dumps(report,indent=2)+'\n')
    for name,r in report.items():
        print(name,r['counts'])
