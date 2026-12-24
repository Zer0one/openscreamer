#!/usr/bin/env python3
"""Reproducible F0 census. Structural matches and source mentions are NOT equivalence.
No runtime source or old evidence is modified. Private executable facts stay in build/.
"""
import argparse,bisect,collections,hashlib,itertools,json,re
from pathlib import Path

PROFILES={'rally':('rally_italian_software','rally-fixed.bin','rally-fixed-layout.json'),
 'STARTH':('rally_italian_software_high','STARTH.bin','STARTH-layout.json'),
 'START65L':('rally_italian_65k_low','START65L.bin','START65L-layout.json'),
 'START65H':('rally_italian_65k_high','START65H.bin','START65H-layout.json'),
 'rally-3dfx':('rally_italian_3dfx','rally-3dfx-fixed.bin','rally-3dfx-layout.json'),
 's2':('s2_italian_reference','s2-fixed.bin','s2-fixed-layout.json')}
def sha(b):return hashlib.sha256(b).hexdigest()
def load(p):return json.loads(p.read_text())
def dump(p,v):p.write_text(json.dumps(v,indent=2,ensure_ascii=False)+'\n')
def ranges(values):
 values=sorted(set(values));out=[]
 for x in values:
  if out and x==out[-1][1]+1:out[-1][1]=x
  else:out.append([x,x])
 return out
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--input',type=Path,default=Path('build/verification/rally-f0'));a=p.parse_args()
 root=Path.cwd();out=a.input;manifest=load(root/'docs/assessment/rally_routine_manifest.json');data={};pins={}
 for n,(ref,im,lay) in PROFILES.items():
  folder=root/('build/verification/scope-reconciliation' if n in ['STARTH','START65L','START65H'] else 'build/assessment/rally-re')
  blob=(folder/im).read_bytes();layout=load(folder/lay)
  assert sha(blob)==manifest['reference_builds'][ref]['flat_sha256'],n
  funcs=load(out/(n+'-functions.json'));facts=load(out/(n+'-facts.json'));idx={f['entry']:f for f in funcs};fi={f['entry']:f for f in facts['functions']}
  textobjects=[o for o in layout['objects'] if o['flags']&4 and o['flags']&0x2000]
  def code(x):return any(o['base']<=x<o['base']+o['vsize'] for o in textobjects)
  spans=sorted((int(r['start'],16),int(r['end'],16),f['entry']) for f in funcs for r in f['body_ranges']);starts=[x[0] for x in spans]
  def owner(x):
   i=bisect.bisect_right(starts,x)-1
   return spans[i][2] if i>=0 and x<=spans[i][1] else None
  def string(x):
   if not 0<=x<len(blob):return None
   b=blob[x:x+160].split(b'\0')[0]
   return b.decode('ascii') if len(b)>=4 and all(32<=c<127 or c in [9,10,13] for c in b) else None
  allins={int(i['at'],16):i for f in facts['functions'] for i in f['instructions']};allins.update({int(i['at'],16):i for i in facts['unowned_instructions']})
  decoded=set();owned=set()
  for address,i in allins.items():
   if code(address):decoded.update(range(address,address+i['length']))
  for f in funcs:
   for i in fi[f['entry']]['instructions']:
    if code(int(i['at'],16)):owned.update(range(int(i['at'],16),int(i['at'],16)+i['length']))
  executable={x for o in textobjects for x in range(o['base'],o['base']+o['vsize'])}
  holes=ranges(executable-decoded)
  gaps=[{'start':hex(x),'end':hex(y),'bytes':y-x+1,'nonzero':sum(c!=0 for c in blob[x:y+1]),'status':'unclassified_code_data_or_padding'} for x,y in holes]
  rows=[];roots=[hex(layout['entry_va'])]
  roles=collections.defaultdict(list)
  for role in manifest['routines']:
   if role.get('reference_build','rally_italian_software')==ref:
    own=owner(int(role['rally_entry'],16))
    if own:roles[own].append(role)
   if n=='s2' and role.get('s2_reference_build','s2_italian_reference')==ref and role.get('s2_reference_entry'):
    own=owner(int(role['s2_reference_entry'],16))
    if own:roles[own].append(role)
  for f in funcs:
   e=f['entry'];strings=[]
   for op in f['relocated_operands']:
    s=string(int(op['target'],16))
    if s:strings.append({'address':op['target'],'text':s})
   r=dict(f);r.update(profile=n,executable_32bit=code(int(e,16)),name=fi[e]['name'],roles=[x['role'] for x in roles[e]],
    native_sources=sorted({x['native_source'] for x in roles[e] if x.get('native_source')}),
    semantic_status='curated_role_requires_branch_review' if roles[e] else 'unclassified',
    original_strings=strings,
    direct_dependencies=sorted({owner(int(t,16)) for t in f['calls']+f['external_jumps'] if owner(int(t,16))}),
    unowned_direct_targets=sorted({t for t in f['calls']+f['external_jumps'] if not owner(int(t,16))}),
    matches={})
   for site in r['indirect_flows']:
    ins=site['instruction']
    site['category']=('platform_interrupt' if re.match(r'INT(?:3|O|\s)',ins) else
                      'far_call_service_boundary' if ins.startswith('CALLF') else
                      'jump_table_with_analysis_targets' if ins.startswith('JMP') and site['analysis_targets'] else
                      'unresolved_jump' if ins.startswith('JMP') else 'callback_or_function_pointer')
   rows.append(r)
  data[n]={'rows':rows,'index':idx,'facts':fi,'blob':blob,'layout':layout,'gaps':gaps}
  pins[n]={'reference_build':ref,'image':str(folder/im),'image_sha256':sha(blob),'layout_sha256':sha((folder/lay).read_bytes()),
   'export_sha256':sha((out/(n+'-functions.json')).read_bytes()),'facts_sha256':sha((out/(n+'-facts.json')).read_bytes()),
   'crt_entry':hex(layout['entry_va']),'functions':len(rows),'functions_in_32bit_code':sum(r['executable_32bit'] for r in rows),
   'curated_role_owners':sum(bool(r['roles']) for r in rows),'code32_bytes':len(executable),'decoded_instruction_bytes':len(decoded),
   'function_owned_instruction_bytes':len(owned),'unowned_instruction_bytes':len(decoded-owned),
   'undecoded_bytes':len(executable-decoded),'undecoded_nonzero_bytes':sum(g['nonzero'] for g in gaps),
   'indirect_sites':sum(len(f['indirect_flows']) for f in funcs),
   'indirect_without_analysis_targets':sum(not s['analysis_targets'] for f in funcs for s in f['indirect_flows']),
   'outside32_entries':[f['entry'] for f in rows if not f['executable_32bit']],
   'indirect_categories':dict(collections.Counter(i['category'] for f in rows for i in f['indirect_flows']))}
 # Compare ALL 15 pairs; unique normalized hashes only, never label equivalence.
 pairs=[]
 for left,right in itertools.combinations(PROFILES,2):
  l,r=data[left],data[right];groups=[]
  for side in [l,r]:
   g=collections.defaultdict(list)
   for f in side['rows']:
    if f['executable_32bit']:g[f['candidate_sha256']].append(f)
   groups.append(g)
  matches={a[0]['entry']:groups[1][h][0]['entry'] for h,a in groups[0].items() if len(a)==1 and len(groups[1].get(h,[]))==1}
  detailed=[]
  for x,y in matches.items():
   lf=l['index'][x];rf=r['index'][y]
   def edges(key):
    a,b=lf[key],rf[key]
    return [{'left':u,'right':v,'status':'aligned_candidate' if u in matches and matches[u]==v else 'unresolved_or_different'} for u,v in itertools.zip_longest(a,b)]
   calls=edges('calls');tails=edges('external_jumps')
   reloc=[]
   for u,v in itertools.zip_longest(lf['relocated_operands'],rf['relocated_operands']):
    status='unresolved'
    if u and v and u['at']==v['at']:
     aa,bb=u['target'],v['target'];ia,ib=int(aa,16),int(bb,16)
     if matches.get(aa)==bb:status='function_candidate'
     elif ia+16<=len(l['blob']) and ib+16<=len(r['blob']) and l['blob'][ia:ia+16]==r['blob'][ib:ib+16]:status='equal_16byte_sample_not_data_proof'
    reloc.append({'left':u,'right':v,'status':status})
   rec={'left':x,'right':y,'status':'unique_normalized_candidate_only','calls':calls,'tail_jumps':tails,'relocations':reloc,'indirect_sites':[len(lf['indirect_flows']),len(rf['indirect_flows'])]};detailed.append(rec)
  for a,b in [(left,right),(right,left)]:
   mp=matches if a==left else {v:k for k,v in matches.items()}
   other=groups[1] if a==left else groups[0]
   for f in data[a]['rows']:
    candidates=other.get(f['candidate_sha256'],[]) if f['executable_32bit'] else []
    f['matches'][b]={'unique_candidate':mp.get(f['entry']),'same_hash_candidates':[c['entry'] for c in candidates],
                     'classification':'normalized_candidate' if f['entry'] in mp else 'ambiguous' if candidates else 'no_exact_structural_candidate'}
  pair={'left':left,'right':right,'unique_candidates':len(matches),'calls_all_aligned':sum(all(c['status']=='aligned_candidate' for c in f['calls']+f['tail_jumps']) for f in detailed),
   'left_unmatched':pins[left]['functions_in_32bit_code']-len(matches),'right_unmatched':pins[right]['functions_in_32bit_code']-len(matches),
   'evidence_file':f'{left}--{right}.json'}
  dump(out/pair['evidence_file'],detailed);pairs.append(pair)
 # Strings provide navigation leads for changed code; they NEVER prove equivalence.
 string_indices={}
 for n,d in data.items():
  groups=collections.defaultdict(list)
  for f in d['rows']:
   if f['original_strings']:groups[tuple(x['text'] for x in f['original_strings'])].append(f['entry'])
  string_indices[n]=groups
 for n,d in data.items():
  for f in d['rows']:
   key=tuple(x['text'] for x in f['original_strings'])
   for other,m in f['matches'].items():
    candidates=string_indices[other].get(key,[]) if key else []
    m['unique_string_reference_lead']=(candidates[0] if len(candidates)==1 and len(string_indices[n].get(key,[]))==1 else None)
 # No inferred semantic classes: evidence inherited through a candidate remains a lead.
 for n,d in data.items():
  for f in d['rows']:
   f['role_leads']=[]
   for other,m in f['matches'].items():
    if m['unique_candidate']:
     target=next(x for x in data[other]['rows'] if x['entry']==m['unique_candidate'])
     if target['roles']:f['role_leads'].append({'profile':other,'entry':target['entry'],'roles':target['roles'],'status':'candidate_not_reviewed'})
  dump(out/(n+'-census.json'),d['rows']);dump(out/(n+'-gaps.json'),d['gaps'])
 # Static lower bound of reachability: direct edges only, never infer dead code.
 for n,d in data.items():
  idx={f['entry']:f for f in d['rows']};seen=set();pending=[pins[n]['crt_entry']]
  while pending:
   x=pending.pop()
   if x not in idx or x in seen:continue
   seen.add(x);pending.extend(idx[x]['direct_dependencies'])
  pins[n]['direct_reachable_from_crt']=len(seen)
  dump(out/(n+'-reachability.json'),{'method':'direct-call/tail edges only; omitted indirect paths are NOT unreachable','root':pins[n]['crt_entry'],'entries':sorted(seen)})
 # Lexical native census is a cross-reference aid; definitions are not parity evidence.
 native=[]
 for path in sorted([*(root/'port/src/screamerrally').glob('sr_*'),root/'port/src/common/sound_sb16.h',root/'port/src/common/series/control_sampler.h']):
  if path.suffix not in ['.c','.h']:continue
  text=path.read_text();definitions=[]
  clean=re.sub(r"""/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'""",lambda m:' '*len(m.group()),text,flags=re.S)
  depth=[0]*(len(clean)+1)
  for i,c in enumerate(clean):depth[i+1]=depth[i]+(c=='{')-(c=='}')
  for m in re.finditer(r'\b((?:sr|rally)_\w+)\s*\([^;{}]*\)\s*\{',clean):
   if depth[m.start()]!=0:continue
   line=text.count('\n',0,m.start())+1
   definitions.append({'name':m.group(1),'line':line,'status':'definition_censused_semantics_not_certified'})
  native.append({'path':str(path.relative_to(root)),'sha256':sha(path.read_bytes()),'definitions':definitions})
 dump(out/'native-definitions.json',native)
 summary={'version':1,'scope':'six pinned images, all exported functions, all 15 pairs, explicit unknowns',
  'semantic_perimeter_complete':False,'overall_recomp_percent':None,'profiles':pins,'pairs':pairs,
  'native_files':len(native),'native_definition_candidates':sum(len(x['definitions']) for x in native),
  'limits':['Fresh analysis may split or merge old function bodies; no count is assumed a complete semantic denominator.',
   'Normalized bytes do not prove callees, data, floating point or temporal equivalence.',
   'Unknown code/data regions, indirect targets and native substitutions must be reviewed before F0 closure.']}
 dump(out/'census-summary.json',summary)
 print(json.dumps({'profiles':{n:{k:v for k,v in p.items() if k in ['functions','curated_role_owners','outside32_entries','undecoded_nonzero_bytes','unowned_instruction_bytes']} for n,p in pins.items()},'pairs':pairs,'native_files':len(native),'native_definitions':summary['native_definition_candidates']},indent=2))
if __name__=='__main__':main()
