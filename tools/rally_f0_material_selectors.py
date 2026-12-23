"""Inventory material selector values actually stored in pinned Rally libraries."""
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct

from lzw import lzw_decode

ROOT = Path('build/verification/rally-f0')
CONTENT = Path('build/assessment/series/rally-cd')


def selectors(raw, stride):
    first_texture = len(raw)
    values = []
    pos = 0
    while pos+stride <= first_texture:
        selector, texture, width, height = struct.unpack_from('<4i',raw,pos)
        assert selector>=0 and selector%16==0, (pos,selector)
        values.append(selector)
        if texture>0:
            assert pos+stride<=texture<=len(raw)-12, (pos,texture)
            first_texture=min(first_texture,texture)
        pos+=stride
    assert pos==first_texture
    return values


def main():
    assets = json.loads((ROOT/'asset-index.json').read_text())['archives']
    tables = json.loads((ROOT/'original-render-tables.json').read_text())['profiles']
    report = {}
    for archive, info in assets.items():
        members=info['entries']
        libs=[m for m in members if m['name'].endswith('.MLB')]
        if not libs:
            continue
        data=(CONTENT/archive).read_bytes()
        assert hashlib.sha256(data).hexdigest()==info['sha256']
        names={m['name'] for m in members}
        for m in libs:
            stored=data[m['offset']:m['offset']+m['stored']]
            assert hashlib.sha256(stored).hexdigest()==m['stored_sha256']
            raw=lzw_decode(stored,expected=m['uncompressed']) if m['method'] else stored
            assert len(raw)==m['uncompressed']
            high=m['name'][:-4]+'.HIC' in names
            vals=selectors(raw,32 if high else 16)
            report[archive+'/'+m['name']]=dict(high_colour=high,sha256=hashlib.sha256(raw).hexdigest(),
                                              count=len(vals),selectors=dict(Counter(vals)))
    result={}
    for name,table in tables.items():
        if name=='s2':
            continue
        high=name in ('START65L','START65H','rally-3dfx')
        libs={p:r for p,r in report.items() if r['high_colour']==high}
        counts=Counter()
        for r in libs.values():
            counts.update(r['selectors'])
        slots=table['consecutive_fixup_slots']
        targets={k:[r['initial_target'] for r in slots[k//4:k//4+4]] for k in sorted(counts)}
        assert all(len(row)==4 for row in targets.values())
        result[name]=dict(libraries=len(libs),records=sum(counts.values()),selectors=dict(sorted(counts.items())),
                          initial_dispatch=targets)
    (ROOT/'material-selectors.json').write_text(json.dumps(dict(libraries=report,profiles=result),indent=2)+'\n')
    for n,d in result.items():
        print(n,d['libraries'],d['records'],d['selectors'])


if __name__=='__main__':
    main()
