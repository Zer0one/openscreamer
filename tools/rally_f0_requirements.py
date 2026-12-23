"""Link each observable requirement to the best available original address evidence."""
import json
import re
from collections import Counter,defaultdict
from pathlib import Path

from rally_f0_page_routes import directory, profiles, read

assessment=Path('docs/assessment')


def requirements():
    fields=('id','finding','anchor','acceptance','status','evidence')
    items=[]
    scope = None
    sections = {'## Required features': 'required', '## Optional features': 'optional'}
    for line in (assessment/'SCREAMER_RALLY_REQUIREMENTS.md').read_text().splitlines():
        if line.startswith('## '):
            scope = sections.get(line)
        if not line.startswith('| F'):
            continue
        r=dict(zip(fields,[v.strip() for v in line.strip('|').split('|')],strict=True))
        assert re.fullmatch(r'F[1-5]\.\d{2}',r['id'])
        assert r['status'] in ('accepted','compared','partial','missing','open')
        for source in r['evidence'].split(', '):
            assert any((p/source).is_file() for p in (Path('tools'),assessment)), (r['id'],source)
        assert scope is not None, r['id']
        r['scope'] = scope
        items.append(r)
    assert len({r['id'] for r in items})==len(items)
    return items


def ownership(rows,addr):
    key=hex(addr)
    if key in rows:
        return key
    found={r['entry'] for r in rows.values() for s in r['body_ranges']
           if int(s['start'],16)<=addr<=int(s['end'],16)}
    return next(iter(found)) if len(found)==1 else None


def build():
    items=requirements()
    reviewed=json.loads((assessment/'SCREAMER_RALLY_RECOMP_REVIEW.json').read_text())
    assert {r['id'] for r in reviewed['findings']}<={r['finding'] for r in items}
    manifest=json.loads((assessment/'rally_routine_manifest.json').read_text())['routines']
    tables=read('menu-slot-variants')
    per_game={n:{r['entry']:r for r in read('page-catalog/'+n+'-functions')} for n in profiles}
    old={r['entry']:r for r in read('rally-census')}
    special=defaultdict(dict)
    evidence_paths = {
        'race-instruments': ('entry',),
        'original-clocks': ('menu.entry', 'race.entry'),
        'replay-original': ('reader', 'writer'),
        'choice-roundtrip': ('load', 'save'),
        'setup-original': ('entry', 'garage'),
        'starting-grid': ('grid','attack'),
        'startup-profiles': ('entry', 'controls', 'setup', 'path_config'),
        'pause-selection': ('entry',),
        'menu-slot-variants': ('dispatcher',),
        'page-routes': ('attract_setup.race',),
        '../rally-f2/battle-results/routines': ('entry',),
        '../rally-f2/battle-grid/results': ('entry',),
        '../rally-f2/direction-signs/routines': ('entry',),
        'original-render-tables': ('file_loader',),

    }
    for report, keys in evidence_paths.items():
        evidence = read(report)
        data = evidence.get('profiles', evidence)
        for key in keys:
            def get_address(name):
                value = data[name]
                for field in key.split('.'):
                    value = value[field]
                return value
            for name in profiles:
                if name not in data or key.split('.')[0] not in data[name]:
                    continue
                special[name][get_address('rally')] = (get_address(name), report)
    cameras = read('../scope-reconciliation/camera-variants')['variants']
    for name, row in cameras.items():
        assert row['image_sha256']==profiles[name]['image_sha256']
        special[name]['0x12874']=(row['dispatcher'],'camera dispatcher and executed helper fixtures')
    routes = read('game-routes')
    for name, game in routes.items():
        for role, row in game.items():
            special[name][routes['rally'][role]['entry']] = (row['entry'], 'original game route: '+role)
    finish = read('../rally-f2/solo-results/opening')
    for name, rows in finish.items():
        for left, right in zip(finish['rally'],rows,strict=True):
            special[name][left['entry']] = (right['entry'],'original solo finish fixture')
    replays = read('replay-original')
    for name, src in replays.items():
        for left,right in zip(replays['rally']['ticks']['routines'],src['ticks']['routines'],strict=True):
            special[name][left] = (right,'replay tick fixture')
    for name,r in read('indexed-208')['originals'].items():
        special[name]['0xbda22'] = (r['normal']['at'],'indexed material 208 fixture')
    for name, r in read('depth-glass-65k').items():
        special[name]['0xda73b'] = (r['writer'],'65K depth/glass writer fixture')
    for name in profiles:
        for entry,details in tables[name].get('page_pointer_correspondences',{}).items():
            special[name].setdefault(entry,(details['entry'],'original page registrations'))
        for entry in ('ambient-slots','multiplayer-transports'):
            r=read(entry)
            key='0x28b1c' if entry=='ambient-slots' else '0x314f8'
            value=r[name]['entry'] if entry=='ambient-slots' else r['profiles'][name]['page']
            special[name][key]=(value,entry)
        for e,r in read('control-flow-review')[name]['register_calls'].items():
            if r['contract'].startswith('MSCDEX'):
                owner=ownership(per_game[name],int(e,16))
                special[name]['0x403e8']=(owner,'MSCDEX request construction')
    by_build={m['reference_build']:n for n,m in profiles.items()}
    base_roles = {r['role']: r['rally_entry'] for r in manifest
                  if ' [' not in r['role'] and r.get('reference_build') in (None,profiles['rally']['reference_build'])}
    for r in manifest:
        base = r.get('base_role_entry') or base_roles.get(r['role'].split(' [')[0])
        s2 = r.get('s2_reference_entry')
        if base and s2 and re.fullmatch(r'0x[0-9a-f]+',s2) and s2 in per_game['s2']:
            special['s2'].setdefault(base,(s2,'S2 reference role in manifest'))
        name=by_build.get(r.get('reference_build'))
        if base and name:
            special[name].setdefault(base,(r['rally_entry'],'routine manifest: '+r['classification_evidence_level']))
    bodies = {n:read('callback-closure/rally--'+n+'-bodies')['matches'] for n in profiles if n!='rally'}
    s2_pages = read('page-catalog/s2-routes')['port_pages']
    # S2 can implement the related choice in a different page. A comparison
    # role is recorded separately from an aligned requirement address.
    s2_comparisons = {
        'F1.01':('0x3c90b','attract startup; S2 has its own panels and demo'),
        'F1.02':('0x3c90b','attract startup; original S2 roster differs'),
        'F1.07':('0x39831','two-player teams and names'),
        'F2.03':('0x3a814','two-player car selection'),
        'F2.04':('0x409bb','single-player car selection'),
        'F2.05':('0x42014','options page'),
        'F2.15':('0x424a3','records page'),
        'F2.19':('0x3bb68','new league presentation'),
        'F2.20':('0x3ed08','track preview'),
        'F2.21':('0x417f3','Arcade track selection'),
        'F3.12':('0x43868','league report'),
        'F3.24':('0x43107','championship selection'),
    }
    maps={}
    for r in items:
        indexed = {'rally','STARTH','s2'}
        valid = {'F5.07': {'START65L','START65H'}, 'F5.08': indexed, 'F5.18': indexed}
        fx=r['anchor'].startswith('FX ')
        addr=r['anchor'].split()[-1]
        base='rally-3dfx' if fx else 'START65H' if r['anchor'].startswith('65H ') else 'rally'
        owner=ownership(per_game[base],int(addr,16))
        mapping={}
        for name in profiles:
            if r['id'] in valid and name not in valid[r['id']]:
                mapping[name]=dict(evidence='outside colour profile')
            elif name==base:
                mapping[name]=dict(at=addr,owner=owner,evidence='review anchor')
            elif fx:
                mapping[name]=dict(evidence='different renderer' if name!='s2' else 'Italian reference is software')
            elif addr in special[name]:
                target,level=special[name][addr]
                mapping[name]=dict(at=target,evidence=level)
            elif name in old.get(owner,{}).get('matches',{}):
                guess=old[owner]['matches'][name]['unique_candidate']
                mapping[name]=dict(candidate_owner=guess,evidence='structural owner candidate' if guess else 'open')
            else:
                mapping[name]=dict(evidence='open')
        for name, m in mapping.items():
            if name in bodies and m.get('candidate_owner'):
                paired=bodies[name].get(owner,{})
                if paired.get('target')==m['candidate_owner']:
                    m.update(evidence='complete rebased owner body',body=paired)
                    # Exact byte layout permits carrying the instruction offset
                    # inside this body, including the case of a secondary block.
                    m['at']=hex(int(paired['target'],16)+int(addr,16)-int(owner,16))
        if r['id'] in s2_comparisons:
            dest,relation=s2_comparisons[r['id']]
            info=s2_pages[dest]
            assert info['same_targets'] and info['unique_by_graph']
            mapping['s2'].update(comparison_page=dest,compiled_page=info['source_entry'],relation=relation)
        maps[r['id']]=mapping
    summary={}
    for phase in ('F1','F2','F3','F4','F5'):
        rows = [r for r in items if r['id'].startswith(phase+'.')]
        counts = Counter(r['status'] for r in rows if r['scope'] == 'required')
        summary[phase]=dict(total=sum(counts.values()), optional_ids=[r['id'] for r in rows if r['scope']=='optional'], counts=dict(counts),
                            compared_or_accepted=counts['accepted']+counts['compared'],accepted=counts['accepted'])
    return dict(revision=3,global_denominator_frozen=False,summary_scope='required',summary=summary,
                original_addresses=maps,builds={n:m['image_sha256'] for n,m in profiles.items()})


if __name__=='__main__':
    report=build()
    (directory/'requirement-coverage.json').write_text(json.dumps(report,indent=2)+'\n')
    for name,s in report['summary'].items():
        print(name,s['total'],s['compared_or_accepted'],s['accepted'])
