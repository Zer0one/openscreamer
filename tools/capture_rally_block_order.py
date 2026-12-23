"""Read the original STRT3FX car matrices and signed painter keys from an Arcade race."""
import json
import struct
import time
from capture_rally_attract_reference import arguments
from capture_rally_face_rows import models
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture


def race(out,tmp,base,cmd,arm,wait,read,word,key,selector):
    catalog=models()
    until=time.monotonic()+15
    while word(selector)!=0 and time.monotonic()<until:
        key('RIGHT')
    assert word(selector)==0
    start,sorted_keys=0x34815,0x82659
    cmd('BREAK')
    arm(start)
    for _ in range(60):
        if f'\n160 {base+start:x}\n' in cmd('EXEC EV CS EIP'):
            break
        key('ENTER')
    wait([start])
    samples=[]
    for _ in range(100):
        arm(sorted_keys)
        wait([sorted_keys])
        state=read(base+0x7bab4,16)
        model,count,_,_=struct.unpack('<4I',state)
        if not 2<=count<=13:
            continue
        header=read(model,0xc8)
        block=struct.unpack_from('<I',header,24)[0]
        signature=read(model+block+40,64)
        if signature not in catalog:
            continue
        matches=[row for row in catalog[signature] if row[1:3]==(0,0)]
        if not matches:
            continue
        name,_,_,data,_=matches[0]
        assert count==struct.unpack_from('<I',data,20)[0]
        runtime=read(base+0x7bb9c,500*count)
        blocks=[]
        for i in range(count):
            at=struct.unpack_from('<I',data,24+4*i)[0]
            blocks.append(dict(center=struct.unpack_from('<3h',data,at+4),
                               name=data[at+104:at+108].hex(),
                               matrix=struct.unpack_from('<12i',runtime,500*i+0x118)))
        order=list(struct.iter_unpack('<Hh',read(base+0x81d44,count*4)))
        samples.append(dict(model=name,blocks=blocks,order=order))
        if len(samples)==12:
            break
    assert len(samples)==12,len(samples)
    (out/'cars.json').write_text(json.dumps(samples,indent=2)+'\n')
    print(len(samples),'original cars;',sum(len(s['blocks']) for s in samples),'block keys')


if __name__=='__main__':
    args=arguments().parse_args()
    assert args.exe=='STRT3FX'
    args.pro_track=None
    args.fresh_profile=False
    demo,name,main,active,_,_,reader=SITES[args.exe]
    capture(args,main_probe=race,menu_sites=(demo,name,main,active,reader+0x52))
