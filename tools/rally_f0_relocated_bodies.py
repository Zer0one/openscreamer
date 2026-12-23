"""Compare complete function bodies, preserving every non-address byte and pointer alias."""
import hashlib
import itertools
import json
import struct
from collections import defaultdict
from pathlib import Path
from rally_f0_page_routes import directory, profiles, read


def inspect(name):
    blob=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest()==profiles[name]['image_sha256']
    layout=next(r['layout'] for r in read('exports') if r['profile']==name)
    fixups=set(json.loads(Path(layout).read_text())['fixup_sites'])
    rows=read('callback-closure/'+name+'-functions')
    facts={f['entry']:f['instructions'] for f in read('callback-closure/'+name+'-facts')['functions']}
    output={}
    by_hash=defaultdict(list)
    for row in rows:
        pc=row['entry']
        code=facts.get(pc,[])
        if not code or len(code)!=row['instructions']:
            continue
        starts={int(i['at'],16) for i in code}
        buf=bytearray()
        seen={}
        targets=[]
        data_heads=[]
        for i in code:
            at=int(i['at'],16)
            n=i['length']
            raw=bytearray(blob[at:at+n])
            # Never normalize arbitrary constants. A changed short branch,
            # opcode, stack displacement or unrelocated immediate remains visible.
            refs=[]
            for d in range(n-3):
                if at+d in fixups:
                    target=struct.unpack_from('<I',blob,at+d)[0]
                    refs.append((d,'L',target))
                    data_heads.append(blob[target:target+4].hex())
            if (len(raw)==5 and raw[0] in (0xe8,0xe9)) or (len(raw)==6 and raw[:1]==b'\x0f' and 0x80<=raw[1]<=0x8f):
                d=n-4
                target=at+n+struct.unpack_from('<i',blob,at+d)[0]
                if target not in starts:
                    refs.append((d,'R',target))
                    targets.append(hex(target))
            buf.extend(struct.pack('<iBB',at-int(pc,16),n,len(refs)))
            for d,kind,target in refs:
                alias=seen.setdefault((kind,target),len(seen))
                local_offset = target-int(pc,16) if target in starts else None
                buf.extend(struct.pack('<cBHi',kind.encode(),d,alias,local_offset if local_offset is not None else -2147483648))
                raw[d:d+4]=bytes(4)
            buf.extend(raw)
        if sum(i['length'] for i in code)!=row['bytes']:
            continue
        digest=hashlib.sha256(buf).hexdigest()
        output[pc]=(digest,targets,data_heads)
        by_hash[digest].append(pc)
    return output,by_hash


def compare(left,right):
    a,ha=left
    b,hb=right
    # Require uniqueness within both complete exports, even for tiny helpers.
    pairs={pc:hb[h][0] for pc,(h,_,_) in a.items() if len(ha[h])==1 and len(hb[h])==1}
    matches={}
    for pc,t in pairs.items():
        _,ca,da=a[pc]
        _,cb,db=b[t]
        assert len(ca)==len(cb) and len(da)==len(db)
        matches[pc]=dict(target=t,external_control_operands=len(ca),
                         independently_paired_callees=sum(pairs.get(x)==y for x,y in zip(ca,cb)),
                         relocation_operands=len(da),different_first_four_bytes=sum(x!=y for x,y in zip(da,db)))
    return dict(matches=matches,summary=dict(unique_bodies=len(pairs),
                external_edges_all_aligned=sum(bool(m['external_control_operands']) and
                    m['independently_paired_callees']==m['external_control_operands'] for m in matches.values())))


if __name__=='__main__':
    images={n:inspect(n) for n in profiles}
    for a,b in itertools.combinations(images,2):
        report=compare(images[a],images[b])
        (directory/'callback-closure'/(a+'--'+b+'-bodies.json')).write_text(json.dumps(report,indent=2)+'\n')
        print(a,b,report['summary'])
