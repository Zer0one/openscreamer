"""Identify the memory, track resource and setup branches in each DOS edition."""
import hashlib
import json
import re
from pathlib import Path

from rally_f0_page_routes import profiles, read, directory


def inspect(name):
    data = Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(data).hexdigest() == profiles[name]['image_sha256']
    census = read(name + '-census')
    functions = {r['entry']: r['instructions'] for r in read('direct-closure/' + name + '-facts')['functions']}

    def owner(literal):
        [row] = [r for r in census if any(s['text'] == literal for s in r['original_strings'])]
        return row

    main = owner('/NOCHECKMEM')
    main_ops = functions[main['entry']]
    text = [i['text'] for i in main_ops]
    lower, upper = (5620000,7200000) if name=='s2' else (10000000,16000000)
    assert all(any(op.startswith('CMP ') and op.endswith(','+hex(n)) for op in text) for n in (lower,upper))
    args = [s['text'] for s in main['original_strings'] if s['text'].startswith('/')]
    result = dict(entry=main['entry'],thresholds_bytes=[lower, upper],options=args)
    if name!='s2':
        [write] = [i for i in main_ops if i['text'].startswith('MOV dword ptr [0x') and i['text'].endswith('],EDI')]
        [slot] = [r['target'] for r in write['references'] if r['type']=='WRITE']
        [reader] = [(e,ops,j) for e,ops in functions.items() for j,i in enumerate(ops)
                    if i['text'].startswith('TEST byte ptr ') and any(r['target']==slot for r in i['references'])]
        entry, ops, j = reader
        branch = [i['text'] for i in ops[j:j+10]]
        assert branch[2]=='MOV EDX,0x9' and branch[4].startswith('MOV EBX,dword ptr [0x')
        assert branch[6:8]==['MOV EBX,0xffffffff','MOV EDX,0x1']
        assert int(branch[1].split()[1],16)==int(ops[j+6]['at'],16)
        assert int(branch[5].split()[1],16)==int(ops[j+9]['at'],16)
        assert branch[3]==branch[8] and branch[9].startswith('CALL ')
        result.update(resource_flag=slot,track_loader=entry,choice_at=ops[j]['at'],
                      resource_loader=hex(int(branch[9].split()[1],16)),
                      reduced=dict(flags=9,index_source=branch[4]), enhanced=dict(flags=1,index=-1))
    setup = owner('%s\\config\\setup.cfg')
    ops = functions[setup['entry']]
    assert any(i['text']=='MOV EDX,0xa0' for i in ops)
    assert any(i['text']=='MOV EAX,0xffffffff' for i in ops)
    assert any('Run SETUP' in s['text'] for s in setup['original_strings'])
    result.update(setup=setup['entry'],controls=owner('%s\\config\\controls.cfg')['entry'],
                  path_config=owner('screamer.cfg')['entry'])
    return result


if __name__=='__main__':
    report = {name:inspect(name) for name in profiles}
    (directory/'startup-profiles.json').write_text(json.dumps(report,indent=2)+'\n')
    for name,r in report.items():
        print(name,r['entry'],r['thresholds_bytes'],r['options'],r.get('track_loader'))
