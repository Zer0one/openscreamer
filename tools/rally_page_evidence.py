#!/usr/bin/env python3
"""Reconcile known direct page writes with the five original images.

Run rally_menu_fixups.py first. --export runs Ghidra on disposable read-only
projects. The output preserves missing owners, unmatched sites and conflicts.
"""
import argparse
import json
import os
import subprocess
from collections import defaultdict
from pathlib import Path

from rally_menu_fixups import decoder, directory, entry_shape, profiles

BASE = 'rally'
# STARTL owned functions with additional writers outside the 15 page callbacks.
# Each pair is an independently decoded entry and a store inside its body.
EXTRA = [(0x30e88, 0x30eb6), (0x3717c, 0x3719f), (0x37314, 0x37338),
         (0x37474, 0x37509)]


def read(name):
    return json.loads((directory / (name + '.json')).read_text())


def writers(profile, blob):
    result = []
    for access in profile['accesses']:
        if access['kind'] == 'write':
            operand = int(access['operand'], 16)
            start = operand - (1 if blob[operand-1] == 0xa3 else 2)
            result.append(start)
    return result


def extra_owners(base, blob, base_writes, writes):
    owners = []
    for entry, original_store in EXTRA:
        site = writes[base_writes.index(original_store)]
        shape = entry_shape(base, entry)
        matches = [pos for pos in range(site - 256, site)
                   if blob[pos] == base[entry] and entry_shape(blob, pos) == shape]
        if len(matches) != 1:
            raise ValueError(f'Owner {entry:#x} near {site:#x}: {matches}')
        owners.append(hex(matches[0]))
    return owners


def export(name, profile, extra):
    # Reuse executable and environment selected by the existing F0 export.
    previous = next(i for i in read('exports') if i['profile'] == name)
    seeds = [v['entry'] for v in profile['page_pointer_correspondences'].values()]
    seeds.extend(extra)
    stem = (directory / (name + '-page')).resolve()
    refs, ssa = str(stem) + '-refs.json', str(stem) + '-ssa.json'
    args = [previous['command'][0], str((directory/'projects').resolve()), name,
            '-process', Path(previous['image']).name, '-readOnly', '-noanalysis',
            '-scriptPath', str(Path('tools').resolve()), '-preScript',
            'SeedFunctions.java', *seeds, '-postScript', 'ReferenceSites.java',
            profile['slot'], refs, '-postScript', 'CallbackValues.java',
            profile['slot'], refs, ssa, '-postScript', 'DecompContaining.java', *seeds]
    env = dict(os.environ)
    env.setdefault('JAVA_HOME', str(Path(__file__).resolve().parents[2]/'ghidra/jdk-25.0.5+8/Contents/Home'))
    env['JAVA_TOOL_OPTIONS'] = '-Duser.home=' + str((directory/'user-home').resolve())
    log = directory / (name + '-pages-pass.log')
    with log.open('w') as stream:
        subprocess.run(args, stdout=stream, stderr=subprocess.STDOUT, check=True, env=env)
    if 'ERROR REPORT SCRIPT ERROR' in log.read_text():
        raise ValueError(f'Ghidra script failed, see {log}')


def high_resolution_register_store(blob):
    """Check the reviewed ECX path for the one STARTH store missing from SSA."""
    facts = {r['entry']: r['instructions'] for r in read('STARTH-facts')['functions']}
    graph = {r['entry']: r for r in read('STARTH-census')}
    chain = list(decoder.disasm(blob[0x317b9:0x317e3], 0x317b9))
    assert [(i.mnemonic, i.op_str) for i in chain] == [
        ('mov', 'ecx, 0x386dc'), ('call', '0x3f3d4'), ('call', '0x44111'),
        ('call', '0x4419e'), ('call', '0x11804'), ('call', '0x2d580'),
        ('mov', 'esi, dword ptr [0x134964]'), ('mov', 'dword ptr [0x134914], ecx')]
    transparent = {
        '0x3f3d4': {'0x42d69', '0x427e1'}, '0x4419e': {'0x42d69', '0x42ca2'},
        '0x2d580': {'0x46055', '0x45663', '0x441df'}, '0x441df': {'0xae818', '0xb16ac'}}
    for entry, calls in transparent.items():
        assert not any(any(k in i['text'] for k in ('CX',' CH',' CL,','LOOP','REP','PUSHAD','POPAD'))
                       for i in facts[entry])
        assert set(graph[entry]['calls']) == calls
        assert not graph[entry]['external_jumps'] and not graph[entry]['indirect_flows']
    addresses = {int(i['at'],16): i['text'] for ins in facts.values() for i in ins}
    for save, restore in [(0x42d6a,0x42e4b), (0x42ca3,0x42d66), (0x427e2,0x42901),
                          (0x46058,0x4607d), (0x45664,0x45811)]:
        assert addresses[save] == 'PUSH ECX' and addresses[restore] == 'POP ECX'
    assert addresses[0x45813] == 'RET 0x10'
    for entry, tail in [('0x44111', 0x43638), ('0x11804', 0x11771)]:
        assert addresses[int(entry,16)+1] == 'PUSH ECX'
        assert set(graph[entry]['external_jumps']) == {hex(tail)}
        assert blob[tail:tail+6] == bytes.fromhex('5f 5e 5a 59 5b c3')
    for entry in ['0xae818','0xb16ac']:
        instructions = facts[entry]
        assert instructions[1]['text'] == 'PUSHAD' and not graph[entry]['external_jumps']
        returns = [i for i in instructions if i['text'].startswith('RET')]
        assert returns and all(blob[int(i['at'],16)-1] == 0x61 for i in returns)
    return 'reviewed STARTH ECX preservation on normal returns'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--export', action='store_true')
    args = parser.parse_args()
    matrix = read('menu-slot-variants')
    base = Path(profiles[BASE]['image']).read_bytes()
    base_writes = writers(matrix[BASE], base)
    reviewed = {int(v['address'], 16): v for v in read('callback-normal-return-review')['writes']}
    assert set(base_writes) == set(reviewed)
    report = {}
    for name, profile in matrix.items():
        if name == 's2':
            continue
        blob = Path(profiles[name]['image']).read_bytes()
        writes = writers(profile, blob)
        extra = extra_owners(base, blob, base_writes, writes)
        if args.export and name != BASE:
            export(name, profile, extra)
        orig = reviewed.values() if name == BASE else read(name + '-page-ssa')
        observations = defaultdict(list)
        for row in orig:
            if name == BASE or row['decoded_write']:
                observations[int(row['address'], 16)].append(row)
        entries = []
        for start, site in zip(base_writes, writes, strict=True):
            [base_target] = reviewed[start]['targets']
            ref = profile['page_pointer_correspondences'].get(base_target, {'entry': '0x0'})['entry']
            targets = {v for row in observations[site] for v in row['targets']}
            unresolved = any(row['unresolved'] for row in observations[site])
            if targets - {ref}:
                raise ValueError(f'{name} store {site:#x}: SSA {targets}, expected {ref}')
            proof = None
            if targets == {ref} and not unresolved:
                proof = 'STARTL reviewed store' if name == BASE else 'local SSA'
            elif blob[site:site+2] == bytes.fromhex('c705'):
                value = int.from_bytes(blob[site+6:site+10], 'little')
                assert hex(value) == ref
                proof = 'local immediate store'
            if name == 'STARTH' and site == 0x317dd and proof is None:
                assert ref == '0x386dc'
                proof = high_resolution_register_store(blob)
            entries.append(dict(site=hex(site), base_site=hex(start), expected=ref,
                                evidence=proof, owners=sorted({o for r in observations[site]
                                    for o in (r['owners'] if name == BASE else [r['owner']])})))
        verified = sum(bool(e['evidence']) for e in entries)
        report[name] = dict(extra_owner_seeds=extra, verified=verified,
                            direct_writes=len(entries), entries=entries)
        print(name, verified, '/', len(entries), flush=True)
    (directory/'page-write-evidence.json').write_text(json.dumps(report, indent=2)+'\n')


if __name__ == '__main__':
    main()
