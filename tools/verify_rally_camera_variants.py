#!/usr/bin/env python3
"""Align and execute Rally camera helpers across all five supplied image profiles.

Entry candidates follow dispatcher call sites, then are checked by executing
original instructions with identical explicit states. Byte-identical poses and
phase values plus the expected viewport scaling are required. This is not
whole-frame or full dispatch equivalence.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from verify_rally_car import Original
from verify_series_camera_modes import fixtures,PAIRS

# Dispatcher order from the decoded exports, independently retaining helper roles.
SLOTS=(1,3,4,5,6,8,10,11)
PROFILES=[('rally','rally_italian_software',0x12874,0x12584c,0x135d10,1),
          ('STARTH','rally_italian_software_high',0x12874,0x125854,0x135d18,2),
          ('START65L','rally_italian_65k_low',0x136d4,0x135f98,0x146474,1),
          ('START65H','rally_italian_65k_high',0x136d4,0x135fb8,0x146494,2),
          ('rally-3dfx','rally_italian_3dfx',0x236dc,0x1364e8,0x1469c4,2)]


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--exports',type=Path,default=Path('build/verification/scope-reconciliation'))
    p.add_argument('--images',type=Path,default=Path('build/assessment/rally-re'))
    p.add_argument('--manifest',type=Path,default=Path('docs/assessment/rally_routine_manifest.json'))
    p.add_argument('--cases',type=int,default=1000)
    p.add_argument('--chase-records',type=Path,help='Directory containing the earlier poses.json and far-poses.json captures')
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args();assert a.cases>0
    pins=json.loads(a.manifest.read_text())['reference_builds'];rows=list(fixtures(a.cases));report={};baseline={}
    for name,ref,dispatcher,table,clock,scale in PROFILES:
        image=(a.images/(name+'-fixed.bin') if name in ('rally','rally-3dfx') else a.exports/(name+'.bin')).read_bytes()
        digest=hashlib.sha256(image).hexdigest();assert digest==pins[ref]['flat_sha256']
        functions=json.loads((a.exports/(name+'-functions.json')).read_text())
        dispatch=next(f for f in functions if f['entry']==hex(dispatcher));o=Original(image);results=[]
        for slot,(role,_,base_entry,kind) in zip(SLOTS,PAIRS):
            entry=int(dispatch['calls'][slot],16);outputs=[]
            if name=='rally':assert entry==base_entry
            for case,(camera,car,body,easing,step) in enumerate(rows):
                o.u.mem_write(o.CAR,bytes(camera));o.u.mem_write(0x260000,bytes(car));o.u.mem_write(0x270000,bytes(body))
                o.u.mem_write(0x280000,easing);o.i(table,0x280000);o.f(clock,step);o.i(o.CAR+0xae4,kind)
                o.run(entry)
                assert bytes(o.u.mem_read(0x260000,len(car)))==bytes(car)
                assert bytes(o.u.mem_read(0x270000,len(body)))==bytes(body)
                pose=bytes(o.u.mem_read(o.CAR+0x48,24));phase=bytes(o.u.mem_read(o.CAR+0x38,8));height=o.geti(o.CAR+0x1c)
                if name=='rally':outputs.append((pose,phase,height))
                else:
                    expected=baseline[role][case]
                    assert (pose,phase,height)==(expected[0],expected[1],expected[2]*scale),(name,role,case,struct.unpack('<3i3f',pose),struct.unpack('<3i3f',expected[0]),height,expected[2]*scale)
            if name=='rally':baseline[role]=outputs
            results.append(dict(role=role,base_entry=hex(base_entry),entry=hex(entry),cases=len(rows),exact=len(rows),viewport_scale=scale))
        chase=[]
        if a.chase_records:
            recorded=json.loads((a.chase_records/'poses.json').read_text())+json.loads((a.chase_records/'far-poses.json').read_text())
            for kind,slot,role in [(6,12,'near_chase'),(3,9,'far_chase')]:
                entry=int(dispatch['calls'][slot],16);count=0
                cam=o.CAR;car=0x260000;body=0x270000
                o.u.mem_write(cam,bytes(0xb00));o.u.mem_write(car,bytes(0xcc8));o.u.mem_write(body,bytes(0x80))
                o.i(cam+0xadc,car);o.i(car+0x990,body);o.i(table,0x280000)
                for row in recorded:
                    if row['kind']!=kind:continue
                    o.u.mem_write(body,struct.pack('<3i',*row['pos']));o.f(body+0x10,row['heading']);o.f(body+0x28,row['speed']);o.f(body+0x30,row['direction']);o.f(car+0x5c,row['top'])
                    o.u.mem_write(0x280000,struct.pack('<100f',*row['weights']));o.i(cam+0x2c,row['old']);o.i(cam+0xae4,kind)
                    o.run(entry)
                    assert bytes(o.u.mem_read(cam+0x48,24))==struct.pack('<3i3f',*row['out']),(name,role,count)
                    assert o.getf(cam+0x34)==row['distance']
                    assert o.geti(cam+0x1c)==200*scale
                    count+=1
                assert count>0
                chase.append(dict(role=role,entry=hex(entry),cases=count,exact=count,viewport_scale=scale))
        report[name]=dict(image_sha256=digest,dispatcher=hex(dispatcher),easing_table=hex(table),clock=hex(clock),helpers=results,chase=chase)
        print(name,len(rows)*len(results),'PASS',flush=True)
    a.output.parent.mkdir(parents=True,exist_ok=True)
    a.output.write_text(json.dumps(dict(scope=__doc__,variants=report),indent=2)+'\n')


if __name__=='__main__':main()
