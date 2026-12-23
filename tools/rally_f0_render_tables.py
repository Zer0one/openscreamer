#!/usr/bin/env python3
"""Trace the original VIS.TAB loader to the image buffer and its indexed readers.

The candidate dispatch targets are initial LE operands. The material index and
later table writes must be recovered before accepting any particular draw path.
"""
from pathlib import Path
import hashlib
import json
import re

from rally_menu_fixups import directory, profiles, number


def read_json(path):
    return json.loads(path.read_text())


def evidence_for(name, profile, table_size):
    path = Path(profile['image'])
    blob = path.read_bytes()
    assert hashlib.sha256(blob).hexdigest() == profile['image_sha256']
    layout_name = path.stem.replace('3dfx-fixed', '3dfx')+'-layout.json'
    fixups = set(read_json(path.with_name(layout_name))['fixup_sites'])
    functions = read_json(directory/(name+'-census.json'))
    [loader] = [r for r in functions if any(s['text'].upper()=='TABS\\VIS.TAB' for s in r['original_strings'])]
    [buffer] = [m.start() for m in re.finditer(b'(?:\xbb\xbb\xaa\xaa){4096,}',blob)
                if len(m[0])==table_size]
    [ptr] = [site for site in fixups if number(blob,site)==buffer and buffer-8<=site<buffer]
    facts = read_json(directory/(name+'-facts.json'))['functions']
    ins = next(f['instructions'] for f in facts if f['entry']==loader['entry'])
    [size_index] = [i for i,v in enumerate(ins) if v['text']==f'MOV EBX,{table_size:#x}']
    end = next(i for i in range(size_index+1,len(ins)) if ins[i]['text'].startswith('CALL '))
    start = max(i for i in range(size_index) if ins[i]['text'].startswith('CALL '))
    args = [i['text'] for i in ins[start+1:end]]
    assert f'MOV EAX,[0x{ptr:08x}]' in args and 'MOV EDX,0x1' in args
    readers = [f for f in functions if any(buffer<=int(o['target'],16)<buffer+table_size
                                          for o in f['relocated_operands'])]
    # Identify the function with the pair of indexed material calls; preserve
    # each sibling reference even if Ghidra assigns an overlapping owner.
    [mesh] = [f for f in readers if len([i for i in f['indirect_flows']
              if i['instruction'].startswith('CALL dword ptr [EAX + ')])==2]
    [call0,call1] = [i for i in mesh['indirect_flows'] if i['instruction'].startswith('CALL dword ptr [EAX + ')]
    first = int(call0['instruction'].split(' + ')[1][:-1],16)-8
    assert int(call1['instruction'].split(' + ')[1][:-1],16)==first+12
    align = [i for f in functions for i in f['indirect_flows']
             if i['instruction']==f'CALL dword ptr [EDX + {first:#x}]']
    assert len(align)==1
    stop = first
    while stop in fixups:
        stop += 4
    slots = [{'at':hex(i),'initial_target':hex(number(blob,i))}
             for i in range(first,stop,4)]
    return dict(file_loader=loader['entry'], size=table_size, buffer_pointer=hex(ptr),
                destination=hex(buffer), end_exclusive=hex(buffer+table_size),
                loader_callers=[r['entry'] for r in functions if loader['entry'] in r['calls']],
                recorded_readers=[r['entry'] for r in readers],
                dispatch_sites=[i['address'] for i in [*align,call0,call1]],
                consecutive_fixup_slots=slots, distinct_initial_addresses=len({s['initial_target'] for s in slots}))


def main():
    content=Path('build/assessment/series/rally-cd/TABS/VIS.TAB').read_bytes()
    assert len(content)==0x27500
    results={n:evidence_for(n,p,len(content)) for n,p in profiles.items()}
    pinned = read_json(directory/'content-pins.json')['files']
    matches = [i for i in pinned if i['path'].upper()=='TABS/VIS.TAB']
    digest = hashlib.sha256(content).hexdigest()
    if matches:
        assert matches[0]['sha256']==digest
    (directory/'original-render-tables.json').write_text(json.dumps(dict(
        sr_media_sha256=digest, profiles=results,
        limit='Static file-read destination and original image consumers. Target table extent is a contiguous relocation run, not proof of valid indices or callable reachability.'),indent=2)+'\n')
    print({n:(r['destination'],len(r['consecutive_fixup_slots']),r['distinct_initial_addresses'])
           for n,r in results.items()})


if __name__=='__main__':
    main()
