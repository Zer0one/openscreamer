"""Extend the private function census with page entries recovered from the original images."""
import argparse
import hashlib
import json
import os
import struct
import subprocess
from collections import Counter
from pathlib import Path

from rally_f0_page_routes import decode, directory, profiles, read, original_machine
from unicorn.x86_const import UC_X86_REG_EIP

DEST = directory/'page-catalog'


def s2_stores(blob, layout, slot):
    fixups = set(layout['fixup_sites'])
    accesses = [p for p in sorted(fixups) if struct.unpack_from('<I',blob,p)[0] == slot]
    # Also check the entire image for a literal with no loader fixup.
    key = struct.pack('<I',slot)
    start = 0
    while (site := blob.find(key,start)) >= 0:
        assert site in fixups
        start = site+1
    stores = {}
    kinds = Counter()
    for p in accesses:
        op = blob[p-2:p]
        if op == b'\xc7\x05':
            target = struct.unpack_from('<I',blob,p+4)[0]
            assert (p+4 in fixups) == bool(target)
            assert not target or blob[target:target+6] == bytes.fromhex('535152565755')
            stores[p-2] = target
            kinds['store'] += 1
        else:
            kinds[{b'\x83\x3d':'compare',b'\x3b\x05':'compare',b'\xff\x15':'dispatch'}[op]] += 1
    return stores, dict(kinds)


def export(name, old, seeds):
    target = DEST/(name+'-functions.json')
    log = DEST/(name+'.log')
    args = [old['command'][0],str((directory/'projects').resolve()),name,'-process',
            Path(old['image']).name,'-readOnly','-noanalysis','-scriptPath',str(Path('tools').resolve()),
            '-preScript','SeedFunctions.java',*map(hex,seeds),
            '-postScript','FunctionCandidates.java',old['layout'],str(target.resolve()),
            '-max-cpu','2','-log',str((DEST/(name+'-ghidra.log')).resolve()),
            '-scriptlog',str((DEST/(name+'-script.log')).resolve())]
    env = dict(os.environ,JAVA_HOME=os.environ.get('JAVA_HOME',str(Path(__file__).resolve().parents[2]/'ghidra/jdk-25.0.5+8/Contents/Home')),
               JAVA_TOOL_OPTIONS='-Duser.home='+str((directory/'user-home').resolve()))
    with log.open('w') as stream:
        subprocess.run(args,stdout=stream,stderr=subprocess.STDOUT,check=True,env=env)
    transcript = log.read_text()
    assert 'REPORT SCRIPT ERROR' not in transcript and 'decoded function candidates' in transcript, log


def summarize(name, rows, seeds, stores):
    entries = {int(r['entry'],16):r for r in rows}
    assert all(s in entries for s in seeds)
    spans = [(int(t['start'],16),int(t['end'],16),pc) for pc,f in entries.items() for t in f['body_ranges']]
    graph = {}
    for site, target in stores.items():
        owners = [pc for a,b,pc in spans if a<=site<=b]
        assert len(owners)<=1
        graph[hex(site)] = dict(owner=hex(owners[0]) if owners else None,destination=hex(target))
    before = {int(r['entry'],16) for r in read(name+'-functions')}
    new = set(entries)-before
    assert before <= set(entries)
    return dict(functions_before=len(before), functions_after=len(entries), new_entries=sorted(map(hex,new)),
                owned_stores=sum(bool(v['owner']) for v in graph.values()), total_stores=len(graph),
                page_targets=len(set(stores.values())-{0}), stores=graph)


def direct_path(blob, entry, site, upper):
    """Find a static path in one page body with normal returns at calls."""
    from collections import deque
    pending, parent = deque([entry]), {entry:None}
    while pending:
        pc = pending.popleft()
        if pc==site:
            path = []
            while pc is not None:
                path.append(pc)
                pc = parent[pc]
            return path[::-1]
        i = next(decode.disasm(blob[pc:pc+15],pc,count=1), None)
        if i is None or i.mnemonic.startswith(('ret','iret')):
            continue
        targets = [] if i.mnemonic=='jmp' else [pc+i.size]
        if i.mnemonic.startswith(('j','loop')) and i.operands[0].type==2:
            targets.append(i.operands[0].imm)
        for target in targets:
            if entry<=target<upper and target not in parent:
                parent[target]=pc
                pending.append(target)
    raise ValueError(f'No direct path from {entry:#x} to {site:#x}')


def award_return(name, blob, profile, stores):
    slot = int(profile['slot'],16)
    if name=='s2':
        entry,begin,end,mode,stage=0x43868,0x43ea6,0x43ed8,0x1324e4,0x1324c4
        ordinary,extra=0x43107,0x3bb68
    else:
        pages = profile['page_pointer_correspondences']
        entry,ordinary=[int(pages[k]['entry'],16) for k in ('0x38a44','0x382d8')]
        [row]=[r for r in read('page-write-evidence')[name]['entries'] if r['base_site']=='0x39082']
        site=int(row['site'],16)
        # Anchor on the verified store, with the compare and both state reads.
        begin = site-39
        ins=list(decode.disasm(blob[begin:site+16],begin))
        assert [i.mnemonic for i in ins[:11]]==['cmp','je','mov','test','jne','mov','mov','mov','cmp','mov','jmp']
        stage,mode=ins[0].operands[0].mem.disp,ins[2].operands[1].mem.disp
        assert ins[6].operands[1].mem.disp==stage and ins[8].op_str=='esi, 2'
        assert ins[9].address==site and ins[9].operands[0].mem.disp==slot
        end=ins[10].operands[0].imm
        extra=ordinary
    path=direct_path(blob,entry,begin,end+0x1000)
    uc=original_machine(blob)
    cases=[]
    for val in (1,2,3):
        for ptr,word in [(slot,0),(mode,0),(stage,val)]:
            uc.mem_write(ptr,struct.pack('<I',word))
        uc.emu_start(begin,end,count=32)
        assert uc.reg_read(UC_X86_REG_EIP)==end
        dest=struct.unpack('<I',uc.mem_read(slot,4))[0]
        assert dest==(ordinary if val==2 else extra)
        cases.append([val,hex(dest)])
    return dict(owner=hex(entry),branch=hex(begin),path=[hex(p) for p in path],
                selectors=cases,scope='Normal returns on the static path; executed selected branch only')


def s2_port_graph(stores):
    """Compare the Italian page graph with the compiled S2 port source's dispatch cases."""
    import re
    source = Path('port/src/screamer2/routines/s2_routines.h').read_text()
    source = re.sub(r'/\*.*?\*/|//[^\n]*',' ',source,flags=re.S)
    original = sorted({int(r['destination'],16) for r in stores.values()}-{0})
    native = {int(k,16) for k,v in re.findall(r'case (0x[\da-f]+)u:\s*FUN_([\da-f]+)\(\);\s*break;',source)
              if int(k,16)==int(v,16)}
    # Ordering supplies candidates only. Validate the mapping with the graph below.
    mapping = dict(zip(original,sorted(native),strict=True))
    inverse = {v:k for k,v in mapping.items()}
    instructions = re.compile(r'(?:I|U)32\(0x132494\)\s*=(?!=)\s*([^;]+);')
    rows = {}
    for entry,port in mapping.items():
        pos = re.search(r'^static void FUN_'+f'{port:08x}'+r'\(void\)\s*\{',source,re.M).end()
        end = re.search(r'^\}',source[pos:],re.M).start()+pos
        targets = set()
        for expr in instructions.findall(source[pos:end]):
            if '?' in expr:
                expr = expr.split('?')[1]
                choices = expr.split(':')
                assert len(choices)==2
            else:
                choices = [expr]
            targets.update(int(v.strip(),0) for v in choices)
        disk = {int(r['destination'],16) for r in stores.values() if r['owner']==hex(entry)}
        translated = {inverse[v] if v else 0 for v in targets}
        rows[hex(entry)] = dict(source_entry=hex(port),original=sorted(map(hex,disk)),
                                native=sorted(map(hex,translated)),same_targets=disk==translated)
    # Refine using the directed topology alone, independently of numerical order.
    from collections import defaultdict
    adj = {}
    for side,col in (('image','original'),('port','native')):
        for entry,r in rows.items():
            adj[side,entry] = [(side,t) for t in r[col] if t!='0x0']
    colors = {v:int('0x0' in rows[v[1]]['original' if v[0]=='image' else 'native']) for v in adj}
    for _ in range(len(mapping)):
        shapes = {v:(colors[v],tuple(sorted(colors[t] for t in tos)),
                     tuple(sorted(colors[u] for u,edges in adj.items() if v in edges)))
                  for v,tos in adj.items()}
        palette = {s:i for i,s in enumerate(sorted(set(shapes.values())))}
        colors = {v:palette[s] for v,s in shapes.items()}
    groups = defaultdict(set)
    for v,k in colors.items():
        groups[k].add(v)
    for e,r in rows.items():
        r['unique_by_graph'] = groups[colors['image',e]] == {('image',e),('port',e)}
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--export',action='store_true')
    parser.add_argument('--profile',choices=profiles,action='append')
    args = parser.parse_args()
    DEST.mkdir(exist_ok=True)
    reports = {}
    old = {r['profile']:r for r in read('exports')}
    evidence = read('page-write-evidence')
    for name, profile in read('menu-slot-variants').items():
        if args.profile and name not in args.profile:
            continue
        blob = Path(old[name]['image']).read_bytes()
        assert hashlib.sha256(blob).hexdigest()==profiles[name]['image_sha256']
        if name=='s2':
            stores, kinds = s2_stores(blob,json.loads(Path(old[name]['layout']).read_text()),int(profile['slot'],16))
            seeds = sorted(set(stores.values())-{0})
        else:
            stores = {int(r['site'],16):int(r['expected'],16) for r in evidence[name]['entries']}
            seeds = sorted({int(p['entry'],16) for p in profile['page_pointer_correspondences'].values()} |
                           {int(x,16) for x in evidence[name]['extra_owner_seeds']})
        if args.export:
            export(name,old[name],seeds)
        rows = json.loads((DEST/(name+'-functions.json')).read_text())
        report = summarize(name,rows,seeds,stores)
        if name=='s2':
            report['literal_accesses'] = kinds
            report['port_pages'] = s2_port_graph(report['stores'])
        else:
            for r in evidence[name]['entries']:
                v = report['stores'][r['site']]
                if v['owner'] is None and len(r['owners']) == 1:
                    [pc] = r['owners']
                    assert pc in {f['entry'] for f in rows}
                    v.update(owner=pc, owner_evidence='prior independent Ghidra page export')
            report['owned_stores_with_prior_export'] = sum(bool(v['owner']) for v in report['stores'].values())
        report['award_return'] = award_return(name,blob,profile,stores)
        if name=='rally-3dfx':
            site=next(r['site'] for r in evidence[name]['entries'] if r['base_site']=='0x39082')
            report['stores'][site].update(owner=report['award_return']['owner'], owner_evidence='direct CFG path and executed branch')
            report['owned_stores_with_prior_export'] = sum(bool(v['owner']) for v in report['stores'].values())
        reports[name] = report
        (DEST/(name+'-routes.json')).write_text(json.dumps(report,indent=2)+'\n')
        print(name, report['functions_before'],report['functions_after'],report['page_targets'],
              report['owned_stores'],report['total_stores'],flush=True)


if __name__=='__main__':
    main()
