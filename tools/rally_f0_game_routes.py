"""Recover cross-edition game roles from the original resources, calls and operands."""
import json
from rally_f0_page_routes import directory, profiles, read


def audit(name):
    census=read(name+'-census')
    functions={f['entry']:f['instructions'] for f in read('direct-closure/'+name+'-facts')['functions']}
    roles={}

    def resources(role, literals):
        [row]=[r for r in census if set(literals)<={s['text'] for s in r['original_strings']}]
        roles[role]=dict(entry=row['entry'],resource_references=literals)

    resources('race settings and tables',['CAR_PARAMS','CRUSCOTTI','CD_TRACKS'])
    resources('race loading screen',['load_%c%c.bkk',r'gfx\graf%c.dat'] if name=='s2' else ['load_%c%c.bkk','--:--:--','%02d:%02d:%02d'])
    acquisition = next(r for r in census if {'menu%c.fnt','menu%c.spr'} <= {s['text'] for s in r['original_strings']})
    release = next(r for r in census if r['entry']==acquisition['calls'][0])
    assert {'map%c','auto%c',r'%s\gfx\plates%c.dat'} <= {s['text'] for s in release['original_strings']}
    roles['menu bank release'] = dict(entry=release['entry'],caller=acquisition['entry'])
    tables=read('original-render-tables')['profiles'][name]
    [reader]=tables['recorded_readers']
    roles['original visibility table reader']=dict(entry=reader,source='VIS.TAB destination reference')
    page=read('multiplayer-transports')['profiles'][name]['page']
    ops=functions[page]
    found={}
    for j,i in enumerate(ops):
        if not i['text'].startswith('CALL ') or ops[j+1]['text']!='TEST EAX,EAX':
            continue
        pre=[v['text'] for v in ops[max(j-10,0):j]]
        if 'MOV EAX,0xdef0' not in pre[-4:]:
            continue
        kind='LAN' if 'MOV EDX,0x3344' in pre[-4:] else 'serial'
        assert kind not in found
        found[kind]=hex(int(i['text'].split()[1],16))
        roles[kind+' exchange']=dict(entry=found[kind],page=page,call=i['at'],tag='0xdef0')
    assert set(found)=={'LAN','serial'}
    if name!='s2':
        roster=read('../rally-f2/battle-grid/results')[name]['entry']
        for kind,t in found.items():
            calls=[]
            for j,i in enumerate(functions[roster]):
                if i['text'].startswith('CALL ') and hex(int(i['text'].split()[1],16))==t:
                    previous=[v['text'] for v in functions[roster][j-6:j]]
                    assert 'MOV EAX,0x2468' in previous
                    assert 'MOV EDX,0xefdc' in previous if kind=='LAN' else 'MOV EDX,EBX' in previous
                    calls.append(i['at'])
            assert len(calls)==3
            roles[kind+' exchange'].update(roster=roster,roster_calls=calls)
        # Ghidra records the cutoff gate within the larger HUD owner.
        [hud]=[ent for ent,ins in functions.items()
               if any(i['text']=='ADD EAX,0x2f' and j>=15 and j+2<len(ins)
                      and ins[j+1]['text'].startswith('CALL ') and ins[j+2]['text'].startswith('CALL ')
                      and ins[j-15]['text'].startswith('FLD float ptr [0x')
                      for j,i in enumerate(ins))]
        ins=functions[hud]
        [j]=[k for k,i in enumerate(ins) if i['text']=='ADD EAX,0x2f' and k>=15
              and ins[k-15]['text'].startswith('FLD float ptr [0x')]
        roles['race countdown']=dict(entry=ins[j-15]['at'],owner=hud,sprite_offset=47)
    return roles


if __name__=='__main__':
    report={n:audit(n) for n in profiles}
    (directory/'game-routes.json').write_text(json.dumps(report,indent=2)+'\n')
    for n,r in report.items():
        print(n,{k:s['entry'] for k,s in r.items()})
