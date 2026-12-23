#!/usr/bin/env python3
"""Render the fixed R3/R4 acceptance scope; percentages count closed gates only."""
import argparse,json
from pathlib import Path
from decimal import Decimal,ROUND_HALF_UP
def percentage(value):return str(Decimal(str(value)).quantize(Decimal("0.01"),rounding=ROUND_HALF_UP))
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--scope',type=Path,default=Path('docs/assessment/SCREAMER_RALLY_SCOPE.json'));p.add_argument('--output',type=Path,default=Path('docs/assessment/SCREAMER_RALLY_PROGRESS.md'));a=p.parse_args();d=json.loads(a.scope.read_text());assert len(d['groups'])==8;assert [g['id'] for g in d['groups']]==[f'G{i}' for i in range(1,9)]
for g in d['groups']:assert [x['id'] for x in g['gates']]==list('ABCD') and all(type(x['closed']) is bool for x in g['gates'])
closed=sum(x['closed'] for g in d['groups'] for x in g['gates']);total=32;percent=closed*100/total
review=d.get('coverage_review',{})
status=f'Scope version **{d["version"]}**. Current acceptance: **{percentage(percent)}% ({closed}/{total} closed acceptance gates)**.'
if review.get('status')=='open':
 status=f'Overall audit **open**. Overall completion percentage is undetermined. Historical checklist v{d["version"]} retains {closed}/{total} recorded gates.\n\n'+review['reason']+' See [coverage reconciliation](SCREAMER_RALLY_COVERAGE.md).'
text=['# Rally R3/R4: fixed scope and progress','',status,'',d['percentage_rule'],'','The group percentages below describe the historical checklist. Overall routine and behavioral coverage remains subject to the scope review.','', '## Scope','',d['scope'],'','Historical exclusions from this denominator: '+ '; '.join(d['excluded'])+'.','','A = S2/Rally comparison and reuse decision; B = implementation; C = scoped original/numeric/contract verification; D = integrated acceptance. Each group has equal weight in the historical checklist.','','| Group | Work | A | B | C | D | Historical checklist completion |','| --- | --- | --- | --- | --- | --- | --- |']
for g in d['groups']:
 n=sum(x['closed'] for x in g['gates']);text.append('| '+' | '.join([g['id'],g['name']]+['closed' if x['closed'] else 'open' for x in g['gates']]+[f'{n*25}%'])+' |')
text+=['','## Acceptance details','']
for g in d['groups']:
 text += [f'### {g["id"]}: {g["name"]}','']
 for x in g['gates']:
  text.append(f'- [{"x" if x["closed"] else " "}] **{x["id"]}** — {x["criterion"]}.')
  if x.get('evidence'):text.append('  Evidence: '+', '.join(f'`{v}`' for v in x['evidence'])+'.')
 text.append('')
text+=['## Activity history','','| Activity | Closed / total | Historical checklist | Evidence/qualification |','| --- | --- | --- | --- |']
for h in d['history']:text.append(f'| {h["activity"]} | {h["closed_gates"]}/{h["total_gates"]} | {percentage(h["percent"])}% | {h.get("note","")} |')
text+=['','Update the owning group after each activity, preserving the denominator and recording which evidence changed. Gate changes require evidence, not an estimate of remaining effort.']
a.output.write_text('\n'.join(text)+'\n')
print(f'R3/R4 overall audit {review.get("status","not reviewed")}; historical checklist {closed}/{total}')
