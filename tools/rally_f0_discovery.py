"""Partition original executable objects and relate owner records to observable obligations.

Reachability is an over-approximate call graph. A dependency on a generic helper
does not transfer a game role or native acceptance to the helper.
"""
import argparse
import hashlib
import itertools
import json
import struct
from collections import Counter,defaultdict,deque
from pathlib import Path

from capstone import CS_GRP_CALL, CS_GRP_JUMP, CS_GRP_RET
from capstone.x86 import X86_OP_IMM
from rally_f0_registered_entries import resolved_callbacks
from rally_f0_page_routes import decode, directory, profiles, read

labels=('undecoded','Ghidra unowned instruction','Ghidra owned instruction','VIS.TAB destination',
        'relocated raster table','unrolled interpolator','decimal data after CALL/POP',
        'relocated pointer literal','verified x87 table','initial material dispatch table')


def ranges(blob,code,facts,flow,render,raster,fixups):
    mask=bytearray(len(blob))
    for label,seq in [(1,facts['unowned_instructions']),
                      (2,(i for r in facts['functions'] for i in r['instructions']))]:
        for i in seq:
            pc=int(i['at'],16)
            mask[pc:pc+i['length']]=bytes([label])*i['length']
    def mark(a,b,label):
        assert 0<=a<=b<=len(blob)
        mask[a:b]=bytes([label])*(b-a)
    for pos in fixups:
        if pos+4<=len(mask) and mask[pos:pos+4]==b'\0'*4:
            mark(pos,pos+4,7)
    for info in flow['jumps'].values():
        if 'table' in info:
            start=int(info['table'],16)
            mark(start,start+4*len(info['targets']),8)
    for info in flow['unowned_edges'].values():
        if 'data' in info:
            a,b=map(lambda x:int(x,16),info['data'])
            mark(a,b,6)
    for at,info in raster['tables'].items():
        mark(int(at,16),int(info['table_end'],16),4)
        a,b=map(lambda x:int(x,16),info['unrolled_code'])
        mark(a,b,5)
    for slot in render['consecutive_fixup_slots']:
        a=int(slot['at'],16)
        mark(a,a+4,9)
    mark(int(render['destination'],16),int(render['end_exclusive'],16),3)
    output=[]
    counts=Counter()
    for obj in code:
        a=obj['base']
        for key,group in itertools.groupby(mask[a:a+obj['vsize']]):
            length=sum(1 for _ in group)
            output.append(dict(start=hex(a),end_exclusive=hex(a+length),classification=labels[key]))
            counts[labels[key]]+=length
            a+=length
        assert a==obj['base']+obj['vsize']
    return output,dict(counts)


def trace_block(blob, start, source, owners, code, excluded):
    # These are jump destinations within a caller, not CALL entries. Stop at
    # an already owned instruction, a RET, or an explicitly unresolved edge.
    pending=[int(start,16)]
    result={}
    exits=set()
    unknown=[]
    while pending:
        pc=pending.pop()
        if hex(pc) in result:
            continue
        if not any(o['base'] <= pc < o['base']+o['vsize'] for o in code) or any(a <= pc < b for a,b in excluded):
            unknown.append(hex(pc))
            continue
        joins=owners(hex(pc))
        if joins:
            exits.update(joins)
            continue
        op=next(decode.disasm(blob[pc:pc+16],pc,count=1),None)
        if op is None:
            unknown.append(hex(pc))
            continue
        result[hex(pc)]=dict(size=op.size,text=op.mnemonic+' '+op.op_str)
        if op.group(CS_GRP_RET):
            continue
        if op.group(CS_GRP_JUMP) or op.group(CS_GRP_CALL):
            if not op.operands or op.operands[0].type!=X86_OP_IMM:
                unknown.append(hex(pc))
            else:
                target=op.operands[0].imm
                if op.group(CS_GRP_CALL):
                    callee=owners(hex(target))
                    exits.update(callee)
                    if not callee:
                        unknown.append(hex(target))
                else:
                    pending.append(target)
            if op.mnemonic=='jmp':
                continue
        pending.append(pc+op.size)
    return dict(source_owner=source,instructions=result,exits=sorted(exits),unresolved=unknown)


def graph(name, export_dir, read_slots, page_targets, material_targets):
    meta=profiles[name]
    p=Path(meta['image'])
    blob=p.read_bytes()
    assert hashlib.sha256(blob).hexdigest()==meta['image_sha256']
    le=json.loads(p.with_name(p.stem.replace('3dfx-fixed','3dfx')+'-layout.json').read_text())
    code=[o for o in le['objects'] if o['flags']&4 and o['flags']&0x2000]
    assert sum(o['vsize'] for o in code)==meta['code32_bytes']
    rows={r['entry']:r for r in read(export_dir+'/'+name+'-functions')}
    facts=read(export_dir+'/'+name+'-facts')
    renderer=read('original-render-tables')['profiles'][name]
    flow=read('control-flow-review')[name]
    raster=read('raster-callback-routes')[name]
    intervals,counts=ranges(blob,code,facts,flow,renderer,raster,set(le['fixup_sites']))
    # All bytes covered by a body, including secondary shared epilogues.
    body_at=defaultdict(set)
    for ent,r in rows.items():
        for span in r['body_ranges']:
            for a in range(int(span['start'],16),int(span['end'],16)+1):
                body_at[a].add(ent)
    def owners(va):
        if va in rows:
            return {va}
        return body_at.get(int(va,16),set())
    callback_targets = resolved_callbacks(name) if export_dir == 'callback-closure' else {}
    origins=defaultdict(set)
    for req,maps in read('requirement-coverage')['original_addresses'].items():
        m=maps[name]
        if m.get('at'):
            for owner in owners(m['at']):
                origins[owner].add(req)
    reviewed=defaultdict(set)
    for entry in read(name+'-census'):
        for role in entry['roles']:
            reviewed[entry['entry']].add(role)
    # Invalid call targets in inline decimal data and the address of a far slot
    # are not executable dependencies. Keep literal calls out of the data span.
    false_edges=defaultdict(set)
    for ent,r in flow['unowned_edges'].items():
        if 'slot' in r:
            false_edges[ent].add(r['slot'])
        else:
            a,b=map(lambda x:int(x,16),r['data'])
            body=next(f for f in facts['functions'] if f['entry']==ent)
            for i in body['instructions']:
                if a<=int(i['at'],16)<b:
                    false_edges[ent].update(x['target'] for x in i['references'] if 'CALL' in x['type'] or 'JUMP' in x['type'])
    edges=defaultdict(set)
    open_direct=defaultdict(set)
    for ent,r in rows.items():
        for dest in set(r['calls']+r['external_jumps'])-false_edges[ent]:
            targets=owners(dest)
            if not targets:
                open_direct[ent].add(dest)
            edges[ent].update(targets)
    for ent,r in rows.items():
        for s in r['indirect_flows']:
            for t in s.get('analysis_targets',[]):
                if t not in false_edges[ent]:
                    edges[ent].update(owners(t))
            pc=s['address']
            for t in callback_targets.get(pc,[]):
                edges[ent].update(owners(t))
            record=flow['register_calls'].get(pc,{})
            for t in record.get('targets',[])+[v['target'] for v in record.get('records',[])]:
                edges[ent].update(owners(t))
            if pc==read_slots[name]['call']:
                for p in page_targets[name]:
                    edges[ent].update(owners(p))
            if pc in renderer['dispatch_sites']:
                for t in material_targets[name]:
                    edges[ent].update(owners(t))
    blocks={}
    if export_dir in ('direct-closure','callback-closure'):
        excluded = [(int(renderer['destination'],16),int(renderer['end_exclusive'],16))]
        excluded += [(int(at,16),int(info['table_end'],16)) for at,info in raster['tables'].items()]
        excluded += [(int(r['data'][0],16),int(r['data'][1],16)) for r in flow['unowned_edges'].values() if 'data' in r]
        for ent,missing in list(open_direct.items()):
            for dest in sorted(missing):
                if dest not in rows[ent]['external_jumps']:
                    continue
                block=trace_block(blob,dest,ent,owners,code,excluded)
                blocks[dest]=block
                if block['instructions'] and not block['unresolved']:
                    open_direct[ent].remove(dest)
                    edges[ent].update(block['exits'])
    indirect=[s for s in read('callback-catalog')[name]['calls'].values() if s['status']=='target provenance open']
    active=deque([meta['crt_entry']])
    reachable=set(active)
    while active:
        for target in edges[active.popleft()]-reachable:
            reachable.add(target)
            active.append(target)
    owners_report={}
    for ent,r in rows.items():
        owners_report[ent]=dict(original_roles=sorted(reviewed[ent]),requirement_anchors=sorted(origins[ent]),
                                dependencies=sorted(edges[ent]),candidate_path_from_crt=ent in reachable,
                                unowned_direct_targets=sorted(open_direct[ent]))
    return dict(image_sha256=meta['image_sha256'],partitions=intervals,byte_counts=counts,owners=owners_report,recovered_blocks=blocks,
                summary=dict(owners=len(rows),with_role_or_requirement=sum(bool(reviewed[e] or origins[e]) for e in rows),
                             potentially_reached_from_crt=len(reachable),remaining_direct_edges=sum(map(len,open_direct.values())),
                             indirect_stack_structure_sites=len(indirect)))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--direct',action='store_true')
    parser.add_argument('--callbacks',action='store_true')
    args=parser.parse_args()
    export_dir='callback-closure' if args.callbacks else 'direct-closure' if args.direct else 'registered-entries'
    read_slots=read('menu-slot-variants')
    page_targets={}
    material_targets={}
    for name in profiles:
        page_targets[name]={v['destination'] for v in read('page-catalog/'+name+'-routes')['stores'].values()}-{'0x0'}
        mat=read('material-selectors')['profiles'].get(name,{}).get('initial_dispatch',{})
        material_targets[name]={t for row in mat.values() for t in row}
    for name in profiles:
        data=graph(name,export_dir,read_slots,page_targets,material_targets)
        (directory/export_dir/(name+'-discovery.json')).write_text(json.dumps(data,indent=2)+'\n')
        print(name,data['summary'],flush=True)
