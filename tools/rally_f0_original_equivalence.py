"""Compare six original images with explicit byte, relocation and callee contracts.

Only register-only leaf bodies can receive independent functional equivalence
credit here. This tool never assigns native implementation or game acceptance.
"""
import hashlib
import itertools
import json
from collections import Counter,defaultdict
from pathlib import Path

from capstone.x86 import X86_OP_MEM
from rally_f0_page_routes import decode,directory,profiles,read

# Pure deterministic integer operations; exclude flag-undefined instructions
# whose flags might be consumed as output, timing, FP state and implicit memory.
pure_ops=set('mov movsx movzx lea add adc sub sbb xor or and not neg inc dec cmp test nop bswap'.split())
pure_ops.update('setz setnz sete setne seta setae setb setbe setl setle setg setge'.split())


def inspect(name):
    blob=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest()==profiles[name]['image_sha256']
    rows=read('direct-closure/'+name+'-functions')
    fingerprints=defaultdict(list)
    strict={}
    for r in rows:
        fingerprints[r['candidate_sha256']].append(r['entry'])
        spans=r['body_ranges']
        if r['relocated_operands'] or r['indirect_flows'] or r['calls'] or r['external_jumps'] or len(spans)!=1:
            continue
        start=int(r['entry'],16)
        if start!=int(spans[0]['start'],16):
            continue
        stop=int(spans[0]['end'],16)+1
        raw=blob[start:stop]
        if len(raw)!=r['bytes'] or len(raw)<2:
            continue
        ops=list(decode.disasm(raw,start))
        if len(ops)!=r['instructions'] or ops[-1].mnemonic!='ret' or ops[-1].op_str:
            continue
        # For the broader leaf contract, equality includes raw branch operands,
        # all constants and the length. Caller-provided memory may still differ.
        if any(op.mnemonic in ('rdtsc','rdmsr','int','iret','syscall','sysenter','in','out','hlt')
               for op in ops):
            continue
        pure=all(op.mnemonic in pure_ops and
                 (op.mnemonic=='lea' or not any(x.type==X86_OP_MEM for x in op.operands))
                 for op in ops[:-1])
        strict[r['entry']]=(hashlib.sha256(raw).hexdigest(),pure)
    return rows,fingerprints,strict


def compare(left,right):
    rows,li,leaf_a=left
    rrows,ri,leaf_b=right
    by_target={r['entry']:r for r in rrows}
    result={}
    for r in rows:
        fingerprint=r['candidate_sha256']
        if len(li[fingerprint])!=1 or len(ri[fingerprint])!=1:
            continue
        t=ri[fingerprint][0]
        other=by_target[t]
        a=leaf_a.get(r['entry'])
        b=leaf_b.get(t)
        if a is not None and b==a:
            evidence='same register-only leaf' if a[1] else 'same raw leaf, memory and ABI contract required'
        else:
            evidence='structural candidate'
        result[r['entry']]=dict(target=t,evidence=evidence)
    for r in rows:
        item=result.get(r['entry'])
        if not item or item['evidence']!='structural candidate':
            continue
        other=by_target[item['target']]
        dep=r['calls']+r['external_jumps']
        expected=other['calls']+other['external_jumps']
        if dep and len(dep)==len(expected) and all(result.get(k,{}).get('target')==v for k,v in zip(dep,expected)):
            item['evidence']='structural candidate with corresponding direct destinations'
    return dict(known={k:len(v) for k,v in [('left',rows),('right',rrows)]},
                counts=dict(Counter(v['evidence'] for v in result.values())),matches=result)


if __name__=='__main__':
    out=directory/'direct-closure'
    originals={n:inspect(n) for n in profiles}
    for a,b in itertools.combinations(profiles,2):
        comparison=compare(originals[a],originals[b])
        (out/(a+'--'+b+'.json')).write_text(json.dumps(comparison,indent=2)+'\n')
        print(a,b,comparison['counts'])
