"""Observe the DOS attract timer, its pending camera request and the actual change of car."""
import json
from pathlib import Path
import struct
from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture
from rally_f0_page_routes import profiles


def run(args):
    profile={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[profile]['image']).read_bytes()
    sig=bytes.fromhex('c780e80a000001000000')
    hand=bytes.fromhex('c786e80a000000000000e9')
    assert image.count(sig)==image.count(hand)==1
    request=image.index(sig)
    switch=image.index(hand)
    def watch(out,tmp,base,cmd,arm,wait,read,word,key):
        cameras=word(base+request-4)
        reports=[]
        arm(request,switch)
        for _ in range(12):
            pc=wait([request,switch],90)
            cam=word(cameras)
            driver=word(word(cam+0xadc))
            idx=struct.unpack('<i',read(cam+0x24,4))[0]
            reports.append(dict(event='request' if pc==request else 'switch',target=driver,row=idx))
            if sum(r['event']=='switch' for r in reports)>=3:
                break
            arm(request,switch)
        taken=[r['target'] for r in reports if r['event']=='switch']
        assert taken==[1,2,3],reports
        (out/'attract-cameras.json').write_text(json.dumps(reports,indent=2)+'\n')
        print(reports)
    demo,name,main,active,_,_,reader=SITES[args.exe]
    capture(args,attract_probe=watch,menu_sites=(demo,name,main,active,reader+0x52))


if __name__=='__main__':
    args=arguments().parse_args()
    args.pro_track=None
    args.fresh_profile=False
    run(args)
