"""Identify imported game contracts by their original caller or machine instruction."""
import json
from collections import defaultdict
from rally_f0_page_routes import directory, profiles, read


def classify(name):
    rows={r['entry']:r for r in read('callback-closure/'+name+'-functions')}
    facts=read('callback-closure/'+name+'-facts')['functions']
    by_owner=defaultdict(list)
    def add(owner,role,proof):
        if owner in rows:
            by_owner[owner].append(dict(role=role,evidence=proof))
    setup=read('startup-profiles')[name]
    controls=rows[setup['controls']]['calls']
    for target,role in [(controls[0],'format config path'),(controls[1],'open DOS file'),(controls[2],'read DOS file records'),(controls[-1],'close DOS file')]:
        add(target,role,'control-file fixtures and caller '+setup['controls'])
    catalog = read('callback-catalog')[name]['calls']
    for pc,info in catalog.items():
        if info.get('sinks'):
            for caller,target in info['sinks'].items():
                add(target,'formatted character output sink',caller+' supplies callback at '+pc)
    for pc,info in read('callback-sources')[name].items():
        for caller,target in info.get('suppliers',{}).items():
            add(target,'formatted input '+('read' if '[EDX]' in catalog[pc]['instruction'] else 'pushback'),
                caller+' supplies callback at '+pc)
    for pc,r in read('record-callbacks')[name].items():
        for tag,data in r.get('registration',{}).items():
            add(data['target'],f'Watcom type {tag} method '+r['operand'],data['initializer']+' supplies callback at '+pc)
    material=read('material-selectors')['profiles'].get(name,{}).get('initial_dispatch',{})
    for selector,targets in material.items():
        for idx,target in enumerate(targets):
            add(target,'raster material '+selector+' slot '+str(idx),'installed material table and mesh library record')
    for r in facts:
        ops=r['instructions']
        text=[v['text'] for v in ops]
        if len(text)==4 and text[0] in ('FSIN','FCOS') and text[-1]=='RET' and text[2].startswith('JNC '):
            add(r['entry'],text[0]+' with range handling',text[2])
        if 'FRNDINT' in text and 'FSTCW word ptr [ESP]' in text and text.count('FLDCW word ptr [ESP + 0x4]')==1:
            add(r['entry'],'round x87 value with scoped control word',r['entry'])
        for i in ops:
            service={'INT 0x21':'DOS system call','INT 0x31':'DPMI call',
                     'INT 0x10':'BIOS video call','INT 0x2f':'DOS multiplex call',
                     'INT 0x4b':'interrupt 4Bh'}.get(i['text'])
            if service:
                add(r['entry'],service,i['at'])
    return by_owner


if __name__=='__main__':
    result={n:classify(n) for n in profiles}
    (directory/'host-service-owners.json').write_text(json.dumps(result,indent=2)+'\n')
    for n,r in result.items():
        print(n,len(r))
