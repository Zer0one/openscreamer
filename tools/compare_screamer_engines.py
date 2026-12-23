#!/usr/bin/env python3
"""Structural SR/S2 inventory, not a semantic-equivalence certificate.
Consumes Ghidra FunctionCandidates exports. Those mask only LE fixups/direct
branch displacements and retain branch structure, callees and relocated targets.
Unknown/indirect calls and build differences remain explicit.
"""
import argparse,collections,hashlib,json
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
for name in ['s2','rally']:p.add_argument('--'+name,type=Path,required=True);p.add_argument('--'+name+'-image',type=Path,required=True)
p.add_argument('--manifest',type=Path,required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
s,r=[json.loads(getattr(a,n).read_text()) for n in ['s2','rally']];indexes=[{f['entry']:f for f in rows} for rows in [s,r]];groups=[]
for rows in [s,r]:
 d=collections.defaultdict(list)
 for f in rows:d[f['candidate_sha256']].append(f)
 groups.append(d)
pairs={}
for h,left in groups[0].items():
 right=groups[1].get(h,[])
 if len(left)==len(right)==1:pairs[left[0]['entry']]=right[0]['entry']
exact=[]
for left,right in pairs.items():
 x,y=indexes[0][left],indexes[1][right];calls=[]
 for i in range(max(len(x['calls']),len(y['calls']))):
  old=x['calls'][i] if i<len(x['calls']) else None;new=y['calls'][i] if i<len(y['calls']) else None;calls.append(dict(s2=old,rally=new,corresponding=pairs.get(old)==new if old in pairs else None))
 exact.append(dict(s2=left,rally=right,bytes=x['bytes'],status='normalized_candidate_only',calls=calls,relocated_operand_counts=[len(x['relocated_operands']),len(y['relocated_operands'])]))
manifest=json.loads(a.manifest.read_text());rows=[]
for role in manifest['routines']:
 row = dict(role)
 identifiers = {
     's2': role.get('s2_reference_entry') if role.get('s2_reference_build', 's2_italian_reference') == 's2_italian_reference' else None,
     'rally': role['rally_entry'] if role.get('reference_build', 'rally_italian_software') == 'rally_italian_software' else None,
 }
 x, y = (idx.get(identifiers[name]) for name, idx in zip(('s2', 'rally'), indexes))
 row['export_present'] = {'s2': x is not None, 'rally': y is not None}
 row['normalized_equal'] = x['candidate_sha256'] == y['candidate_sha256'] if x and y else None
 row['calls'] = {'s2': x['calls'] if x else None, 'rally': y['calls'] if y else None}
 row['closure'] = role.get('closure', 'open')
 row['callers'] = {name: [f['entry'] for f in functions if identifiers[name] in f['calls']]
                   if identifiers[name] else None for name, functions in [('s2', s), ('rally', r)]}
 row['unique_structural_candidate'] = next((left for left, right in pairs.items() if right == identifiers['rally']), None)
 rows.append(row)
report={'scope':'decoded-function inventory plus explicit closure manifest; no whole-engine equivalence claim','images':{n:{'sha256':hashlib.sha256(getattr(a,n+'_image').read_bytes()).hexdigest(),'path':str(getattr(a,n+'_image'))} for n in ['s2','rally']},'exported_functions':{'s2':len(s),'rally':len(r)},'unique_normalized_candidates':exact,'routines':rows,'unresolved_direct_calls':{n:sorted({c for f in rows for c in f['calls'] if c not in idx}) for n,rows,idx in zip(['s2','rally'],[s,r],indexes)},'limits':['Function boundaries depend on Ghidra analysis and may be incomplete','Equal masked bytes do not establish equivalent callees or data','S2 reference executable differs from the build documented by the native port; native entries must not be used as executable offsets without alignment','Indirect/data-driven dispatch needs explicit page/state inventory']}
(a.output/'comparison.json').write_text(json.dumps(report,indent=2)+'\n')
lines=['# SR/S2 routine comparison inventory','','Structural candidates are not equivalence proofs. Live integration is a separate gate.','',f"Exported functions: S2 {len(s)}, Rally {len(r)}; unique normalized candidates: {len(exact)}.",'','| Role | S2 native source entry | S2 supplied reference | Rally reference | Alignment evidence | Closure |','| --- | --- | --- | --- | --- | --- |']
for row in rows:lines.append('| '+' | '.join([row['role'],row.get('s2_port_entry') or 'unmapped',row.get('s2_reference_entry') or 'not aligned',row['rally_entry'],row.get('alignment_evidence','Pinned Rally entry; S2 correspondence not classified'),row['closure']])+' |')
lines+=['','## Reuse decisions','','Classification describes the reviewed algorithm/adapter boundary. Dynamic equivalence is claimed only by the referenced fixtures.','','| Group | Role | Classification | Decision |','| --- | --- | --- | --- |']
for row in rows:lines.append('| '+' | '.join([row.get('group','pending'),row['role'],row.get('comparison_class','unclassified'),row.get('reuse_decision','pending')])+' |')
lines+=['','S2 executable-build alignment and missing function boundaries are explicit blockers for automatic reuse, not permission to assume equality.']
(a.output/'comparison.md').write_text('\n'.join(lines)+'\n');print('Inventoried',len(s),len(r),'functions;',len(exact),'unique structural candidates;',len(rows),'closure roles')
