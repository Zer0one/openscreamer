"""Read the near-block visibility decisions from a ranked DOS race before rasterization."""
import hashlib
import json
from pathlib import Path
import re
import struct
import tempfile

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import run
from rally_f0_page_routes import profiles
from verify_rally_fog_sequence import fixtures
from verify_rally_visibility import ROOT, TABLE


def observe(args,out,tmp,base,cmd,arm,wait,read,word,fetch,index,car):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    sites=json.loads((ROOT/'visibility-decisions.json').read_text())[name]
    start,keep,discard=(int(sites[k],16) for k in ('entry','retain','discard'))
    facts=json.loads((ROOT/'original-render-tables.json').read_text())['profiles'][name]
    expected=TABLE.read_bytes()
    address=int(facts['destination'],16)
    table=read(base+address,len(expected))
    assert table==expected
    def segment(reg):
        result=cmd('EXEC SELINFO '+reg)
        match=re.search(r'\bb:([0-9a-f]{8})',result,re.I)
        assert match,(reg,result)
        return int(match[1],16)
    if args.prefix:
        # The indexed reader has no lower-bound check. Sample both the
        # executable and the live data immediately preceding the table.
        prefix=read(base+address-args.prefix,args.prefix)
        (out/'before-vis.bin').write_bytes(prefix)
        info=dict(executable=args.exe,load_base=base,table=address,
                  bytes=len(prefix),sha256=hashlib.sha256(prefix).hexdigest(),
                  table_sha256=hashlib.sha256(table).hexdigest())
        (out/'before-vis.json').write_text(json.dumps(info,indent=2)+'\n')
        if not args.faces:return
    cmd('EXEC REFKEY F4 1')
    while word(index)<24:
        arm(fetch)
        wait([fetch])
    cmd('EXEC REFKEY F4 0')
    arm(start)
    wait([start])
    depth,coord=segment('FS'),segment('GS')
    rows=[]
    for i in range(args.faces):
        face=int(cmd('EXEC EV EBP').strip().splitlines()[-1],16)
        raw=read(face,36)
        radi=struct.unpack_from('<i',raw,32)[0]
        offset=struct.unpack_from('<4H',raw,8)
        points=[]
        for v in offset:
            x,y=struct.unpack('<ii',read(coord+2*v,8))
            z,=struct.unpack('<i',read(depth+2*v,4))
            points.append((x,y,z))
        arm(keep,discard)
        decision=wait([keep,discard])==keep
        rows.append(dict(record=word(index),material=struct.unpack_from('<h',raw,4)[0],
                         count=struct.unpack_from('<h',raw,6)[0],radius=radi,points=points,keep=decision))
        if i+1<args.faces:
            arm(start)
            wait([start])
    result=dict(executable=args.exe,image_sha256=profiles[name]['image_sha256'],
                table_sha256=hashlib.sha256(table).hexdigest(),faces=rows)
    (out/'faces.json').write_text(json.dumps(result)+'\n')
    print(args.exe,len(rows),sum(row['keep'] for row in rows),'retained',flush=True)


if __name__=='__main__':
    p=arguments()
    for arg in ('choice','recording'):
        p.add_argument('--'+arg,type=Path,required=True)
    p.add_argument('--faces',type=int,default=32)
    p.add_argument('--prefix',type=int,default=0,help='Capture this many bytes preceding VIS.TAB')
    p.set_defaults(pro_track=None,profile=None,menu_team=None,ghost=False,traffic=False,observe=False,timeout=70)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        choice,files=fixtures(Path(d),args.choice,args.recording,(0,))
        args.replay=files[0]
        run(args,choice=choice,sample=lambda *data:observe(args,*data))
