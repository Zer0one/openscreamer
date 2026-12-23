"""Compare Rally's authored and live body-face order with the port's material priorities."""
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
from rally_f0_page_routes import directory, read
from verify_rally_menu_banks import member


def rank(material):
    if material == 128:
        return 0
    if material == 160:
        return 1
    if material in (208,224,256,288):
        return 3
    return 2


def by_face(data, lib, block, offset):
    material = struct.unpack_from('<H',data,block+offset+4)[0]
    return struct.unpack_from('<I',lib,material)[0]


def main():
    index=read('asset-index')['archives']
    stats=Counter()
    archive_stats={}
    contents={}
    for path,archive in index.items():
        if not path.startswith('GFX/CARS'):
            continue
        counts=Counter()
        for entry in archive['entries']:
            name=entry['name']
            if not name.endswith('.3DX'):
                continue
            data=member(path[4:-4],name,index)
            lib=member(path[4:-4],name[:-3]+'MLB',index)
            contents[path+'/'+name]=(data,lib)
            for bank in range(3):
                block=struct.unpack_from('<I',data,24+bank*52)[0]
                for offset in struct.unpack_from('<16I',data,block+40):
                    pos=block+offset
                    types=[]
                    while True:
                        face=struct.unpack_from('<h',data,pos)[0]
                        if face<=0:break
                        types.append(by_face(data,lib,block,face))
                        pos+=2
                    ranks=list(map(rank,types))
                    counts['lists']+=1
                    counts['reordered_by_material_priority']+=int(ranks!=sorted(ranks))
                    alpha=[v==3 for v in ranks]
                    counts['reordered_by_alpha_split']+=int(alpha!=sorted(alpha))
        archive_stats[path]=dict(counts)
        stats.update(counts)
    live=[]
    for r in json.loads((directory/'dos-car-submission/face-rows.json').read_text()):
        # STRT3FX uses CARS102. Some far LOD lists are also shared with CARS101.
        [(name,bank,which)]=[m for m in r['models'] if m[0].startswith('GFX/CARS102.DAT/')]
        data,lib=contents[name]
        block=struct.unpack_from('<I',data,24+bank*52+4*which)[0]
        types=[by_face(data,lib,block,f) for f in r['submitted']]
        live.append(dict(model=name,bank=bank,sector=r['sector'],original=types,
                         would_reorder=types!=sorted(types,key=rank)))
    report=dict(authored=dict(stats),archives=archive_stats,live=live)
    (directory/'body-material-order.json').write_text(json.dumps(report,indent=2)+'\n')
    print(dict(stats),'live sequences reordered:',sum(r['would_reorder'] for r in live),'/',len(live))


if __name__=='__main__':
    main()
