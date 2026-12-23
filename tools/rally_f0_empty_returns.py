"""Identify literal empty subroutines from pinned original code and retain their callers."""
import hashlib
import json
from pathlib import Path

from rally_f0_page_routes import directory, profiles, read


def review(name, meta):
    image = Path(meta['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest() == meta['image_sha256']
    functions = read(f'callback-closure/{name}-functions')
    empty = {}
    for row in functions:
        addr = row['entry']
        if (row['instructions'], row['bytes']) != (1, 1):
            continue
        if row['body_ranges'] != [dict(start=addr, end=addr)] or image[int(addr,16)] != 0xc3:
            continue
        empty[addr] = dict(opcode='c3', callers=[r['entry'] for r in functions if addr in r['calls']],
                           tail_branches=[r['entry'] for r in functions if addr in r['branches']])
    return dict(image_sha256=meta['image_sha256'], entries=empty)


if __name__ == '__main__':
    report = {name: review(name,meta) for name,meta in profiles.items()}
    (directory/'empty-returns.json').write_text(json.dumps(report,indent=2)+'\n')
    print({name:len(result['entries']) for name,result in report.items()})
