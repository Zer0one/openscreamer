#!/usr/bin/env python3
"""Rebuild six private F0 inventories in disposable projects; never mutate the game.
Uses the locally installed Ghidra/JDK and archived reviewed seed sets.
See SCREAMER_RALLY_F0.md for limitations of structural correspondence.
"""
from pathlib import Path
import subprocess,os,json,concurrent.futures,argparse
root=Path.cwd();out=root/'build/verification/rally-f0';old=root/'build/verification/scope-reconciliation';images=root/'build/assessment/rally-re'
(out/'projects').mkdir(parents=True,exist_ok=True);(out/'user-home').mkdir(parents=True,exist_ok=True)
names=['rally','STARTH','START65L','START65H','rally-3dfx','s2']
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--profile',action='append',choices=names)
options=parser.parse_args()
if options.profile:names=list(dict.fromkeys(options.profile))
def run(n):
 image=images/(n+'-fixed.bin') if n in ['rally','s2','rally-3dfx'] else old/(n+'.bin')
 layout=images/(n+('-layout.json' if n=='rally-3dfx' else '-fixed-layout.json')) if n in ['rally','s2','rally-3dfx'] else old/(n+'-layout.json')
 env=dict(os.environ,JAVA_TOOL_OPTIONS='-Duser.home='+str(out/'user-home'),JAVA_HOME=os.environ.get('JAVA_HOME',str(Path(__file__).resolve().parents[2]/'ghidra/jdk-25.0.5+8/Contents/Home')))
 args=[str(Path(__file__).resolve().parents[2]/'ghidra/ghidra_12.2_PUBLIC/support/analyzeHeadless'),str(out/'projects'),n,'-import',str(image),'-overwrite','-processor','x86:LE:32:default','-loader','BinaryLoader','-loader-baseAddr','0','-scriptPath',str(root/'tools'),'-preScript','CreateEntry.java',hex(json.loads(layout.read_text())['entry_va']),'-preScript','F0Seeds.java',str(old/(n+'-functions.json')),'-postScript','FunctionCandidates.java',str(layout),str(out/(n+'-functions.json')),'-postScript','F0Facts.java',str(out/(n+'-facts.json')),'-max-cpu','2','-analysisTimeoutPerFile','180','-log',str(out/(n+'-ghidra.log')),'-scriptlog',str(out/(n+'-script.log'))]
 if n=='rally':
  at=args.index('-postScript');args[at:at]=['-preScript','SeedFunctions.java','0x29194','0x29270','0x12460']
 with (out/(n+'-export.log')).open('w') as f: result=subprocess.run(args,env=env,stdout=f,stderr=subprocess.STDOUT)
 print(n,result.returncode,flush=True);return {'profile':n,'exit_code':result.returncode,'command':args,'image':str(image),'layout':str(layout)}
with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool: results=list(pool.map(run,names))
record=out/'exports.json'
previous=json.loads(record.read_text()) if record.exists() else []
previous=[row for row in previous if row['profile'] not in names]
record.write_text(json.dumps(previous+results,indent=2)+'\n')
if any(row['exit_code'] for row in results):raise SystemExit(1)
