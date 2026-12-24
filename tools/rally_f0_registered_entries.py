"""Read-only Ghidra export seeded by original registrations and initial material records."""
import argparse
import json
import os
import subprocess
from pathlib import Path

from rally_f0_page_routes import directory, profiles, read

def resolved_callbacks(name):
    """Concrete suppliers and initialized targets, preserving site provenance."""
    by_site = {}
    sources = read('callback-sources')[name]
    records = read('record-callbacks')[name]
    for site, row in read('callback-catalog')[name]['calls'].items():
        values = set(row.get('sinks', {}).values())
        if row.get('initial_value', '0x0') != '0x0':
            values.add(row['initial_value'])
        traced = sources.get(site, {})
        values.update(traced.get('targets', []))
        values.update(traced.get('suppliers', {}).values())
        values.update(r['target'] for r in records.get(site, {}).get('registration', {}).values())
        if values:
            by_site[site] = sorted(values)
    return by_site


def run(name, follow_direct, callbacks=False):
    dest=directory/('callback-closure' if callbacks else 'direct-closure' if follow_direct else 'registered-entries')
    dest.mkdir(exist_ok=True)
    page_rows=read('page-catalog/'+name+'-functions')
    baseline={r['entry'] for r in read(name+'-functions')}
    page_roots={r['entry'] for r in page_rows}-baseline
    sources={}
    flow=read('control-flow-review')[name]
    for site,r in flow['register_calls'].items():
        for x in r.get('records',[]):
            if x['target']!='0x0':
                sources.setdefault(x['target'],[]).append('runtime registration '+site)
    mats=read('material-selectors')['profiles'].get(name,{}).get('initial_dispatch',{})
    for sel,targets in mats.items():
        for target in set(targets):
            sources.setdefault(target,[]).append('initial material selector '+sel)
    # Retain the S2 table as structural comparison. The Rally selector census
    # cannot establish which S2 material IDs occur on S2 tracks.
    if name=='s2':
        for row in read('original-render-tables')['profiles'][name]['consecutive_fixup_slots']:
            sources.setdefault(row['initial_target'],['S2 initial dispatch table'])
    if callbacks:
        for site, targets in resolved_callbacks(name).items():
            for target in targets:
                sources.setdefault(target, []).append('callback source at ' + site)
    [prev]=[r for r in read('exports') if r['profile']==name]
    image=Path(prev['image'])
    outputs=dest/(name+'-functions.json')
    args=[prev['command'][0],str((directory/'projects').resolve()),name,'-process',image.name,
          '-readOnly','-noanalysis','-scriptPath',str(Path('tools').resolve())]
    if page_roots:
        args+=['-preScript','SeedFunctions.java',*sorted(page_roots,key=lambda a:int(a,16))]
    args+=['-preScript','F0RegisteredEntries.java',*sorted(sources,key=lambda a:int(a,16))]
    if follow_direct:
        le=json.loads(Path(prev['layout']).read_text())
        [code]=[o for o in le['objects'] if o['base']<=int(profiles[name]['crt_entry'],16)<o['base']+o['vsize']]
        vis=read('original-render-tables')['profiles'][name]
        exclude=[vis['destination'],vis['end_exclusive']]
        for edge in flow['unowned_edges'].values():
            exclude.extend(edge.get('data',[]))
        for at,t in read('raster-callback-routes')[name]['tables'].items():
            exclude.extend([at,t['table_end']])
        args+=['-preScript','F0FollowDirect.java',hex(code['base']),hex(code['base']+code['vsize']),*exclude]
    args+=['-postScript','FunctionCandidates.java',prev['layout'],str(outputs.resolve()),
           '-postScript','F0Facts.java',str((dest/(name+'-facts.json')).resolve()),
           '-max-cpu','2','-log',str((dest/(name+'-ghidra.log')).resolve()),
           '-scriptlog',str((dest/(name+'-script.log')).resolve())]
    env=dict(os.environ,JAVA_HOME=os.environ.get('JAVA_HOME',str(Path(__file__).resolve().parents[2]/'ghidra/jdk-25.0.5+8/Contents/Home')),
             JAVA_TOOL_OPTIONS='-Duser.home='+str((directory/'user-home').resolve()))
    log=dest/(name+'.log')
    with log.open('w') as stream:
        subprocess.run(args,stdout=stream,stderr=subprocess.STDOUT,check=True,env=env)
    transcript=log.read_text()
    assert 'REPORT SCRIPT ERROR' not in transcript and 'decoded function candidates' in transcript,log
    rows=json.loads(outputs.read_text())
    facts=json.loads((dest/(name+'-facts.json')).read_text())
    ins={i['at'] for r in facts['functions'] for i in r['instructions']}
    before={r['entry'] for r in page_rows}
    after={r['entry'] for r in rows}
    assert before<=after
    status={}
    for addr,src in sources.items():
        owners=[r['entry'] for r in rows if any(int(s['start'],16)<=int(addr,16)<=int(s['end'],16)
                                                for s in r['body_ranges'])]
        status[addr]=dict(sources=src,owners=owners,decoded_instruction=addr in ins)
    old_sites={s['address'] for r in page_rows for s in r['indirect_flows']}
    new_sites=[dict(owner=r['entry'],**s) for r in rows for s in r['indirect_flows'] if s['address'] not in old_sites]
    summary=dict(image_sha256=profiles[name]['image_sha256'],before=len(before),after=len(after),
                 new_entries=sorted(after-before),targets=status,additional_indirect_sites=new_sites)
    (dest/(name+'-registered.json')).write_text(json.dumps(summary,indent=2)+'\n')
    print(name,'exports',len(before),len(after),'targets',len(status),
          'unowned',sum(not s['decoded_instruction'] or not s['owners'] for s in status.values()),
          'new indirect sites',len(new_sites),flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('profiles',nargs='*')
    parser.add_argument('--direct',action='store_true',help='Follow direct targets to a fixed point in a separate report')
    parser.add_argument('--callbacks',action='store_true',help='Follow registered callback sources and direct targets in a third export')
    args=parser.parse_args()
    for n in args.profiles or profiles:
        run(n,args.direct or args.callbacks,args.callbacks)
