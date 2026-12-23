"""Capture the rendered car and camera transforms at the original replay record, before projection."""
import json
from pathlib import Path
import struct
import tempfile

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import run
from rally_f0_page_routes import profiles
from verify_rally_fog_sequence import fixtures
from verify_rally_ranked_glass import reflection_loop,read_reflected_vertices


def capture(args,out,tmp,base,cmd,arm,wait,read,word,fetch,index,car):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[name]['image']).read_bytes()
    offset=reflection_loop(image)
    site=offset+0xbb69f
    lookup=bytes.fromhex('f6c780750ef6c7047510')
    camera=word(word(base+image.index(lookup)-6+0x27))
    code=base+offset
    cmd('EXEC REFKEY F4 1')
    arm(fetch)
    wait([fetch])
    while word(index)<65:
        if word(index)==15:cmd('EXEC REFKEY F4 0')
        arm(fetch)
        wait([fetch])
    rows=[]
    reflected=[]
    tables=json.loads(Path('build/verification/rally-f0/original-render-tables.json').read_text())
    slots=tables['profiles'][name]['consecutive_fixup_slots']
    first=int(slots[0]['at'],16)
    values=struct.unpack('<'+'I'*len(slots),read(base+first,4*len(slots)))
    dispatch={hex(4*i):[hex(addr-base) for addr in values[i:i+4]]
              for i in range(0,len(slots)-3,4)}
    (out/'live-material-dispatch.json').write_text(json.dumps(dispatch,indent=2)+'\n')
    while word(index)<92 and len(rows)<3:
        arm(fetch,site)
        if wait([fetch,site])==fetch:continue
        actor=word(word(code+0xbb395)) & 0x3fffffff
        pose=struct.unpack('<16i',read(actor,64))
        body=struct.unpack('<3i',read(car+0x4d8,12))
        if abs(pose[2]-body[0])>100 or abs(pose[4]-body[2])>100:continue
        block=word(word(code+0xbb5f0+0x113))
        normal=word(word(code+0xbb387))
        count=word(normal)
        points=list(struct.iter_unpack('<3i',read(word(code+0xbb59e+2),12*count)))
        publication=word(car+0x990)
        rows.append(dict(record=word(index),pose=pose,body=body,
                         block_lean=struct.unpack('<f4xf',read(car+0xc18,12)),
                         body_height=struct.unpack('<i',read(publication+0x1c,4))[0],
                         # STARTL 0x76ca5 and 0x76f14 select the first
                         # 0x20-byte child in the published actor. The
                         # runtime block reuses its first angle for depth.
                         block_pose=struct.unpack('<6i',read(actor+0x48,24)),
                         camera_draw=struct.unpack('<6i',read(camera+0xa64,24)),
                         camera=struct.unpack('<32i',read(camera,128)),
                         matrix=struct.unpack('<12i',read(block+0x118,48)),
                         points=points))
        if getattr(args,'blocks',False):
            model=Path('build/assessment/series/rally-dec/CARS102/AUTO3.3DX').read_bytes()
            count,=struct.unpack_from('<I',model,20)
            child=read(actor+64,32*count)
            transforms=read(block,500*count)
            rows[-1]['children']=[dict(index=i,pose=struct.unpack_from('<6i',child,32*i+8),
                                      matrix=struct.unpack_from('<12i',transforms,500*i+0x118),
                                      inverse=struct.unpack_from('<12i',transforms,500*i+0x148)) for i in range(count)]
            rows[-1]['eye_to_actor']=struct.unpack_from('<12i',transforms,0xd0)
            driver=read(car,0xcc8)
            published=read(publication,0x2a0)
            rows[-1]['wheel_inputs']=dict(
                steer=struct.unpack_from('<f',driver,0x13c)[0],
                spins=[struct.unpack_from('<f',driver,0x584+0x70*i)[0] for i in range(4)],
                anchors=[struct.unpack_from('<3i',published,0xd4+0x70*i) for i in range(4)],
                bumps=[struct.unpack_from('<i',published,0xe4+0x70*i)[0] for i in range(4)])
        if args.vertices:
            row=read_reflected_vertices(code,read,word)
            row['record']=rows[-1]['record']
            reflected.append(row)
    assert rows and len({r['record'] for r in rows})>=2
    (out/'poses.json').write_text(json.dumps(rows)+'\n')
    if reflected:
        (out/'original-uv.json').write_text(json.dumps(reflected)+'\n')
    if getattr(args,'observe_clip',False):
        types=('0x40','0x80','0xa0')
        sites={int(dispatch[k][2],16):k for k in types}
        visits={}
        while sites and word(index)<94:
            arm(fetch,*sites)
            hit=wait([fetch,*sites])
            if hit!=fetch:
                visits[sites.pop(hit)]=dict(entry=hex(hit),record=word(index))
        (out/'near-walkers-entered.json').write_text(json.dumps(visits,indent=2)+'\n')
    print(args.exe,[(r['record'],r['pose'][2:8],r['matrix'][9:]) for r in rows],flush=True)


if __name__=='__main__':
    p=arguments()
    for arg in ('choice','recording'):p.add_argument('--'+arg,type=Path,required=True)
    p.add_argument('--observe-clip',action='store_true')
    p.add_argument('--blocks',action='store_true',help='Capture every car block matrix and its wheel publication inputs')
    p.add_argument('--vertices',action='store_true')
    p.set_defaults(pro_track=None,profile=None,menu_team=None,ghost=False,traffic=False,observe=False,timeout=70)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        choice,files=fixtures(Path(d),args.choice,args.recording,(0,))
        args.replay=files[0]
        raw=bytearray(args.replay.read_bytes())
        struct.pack_into('<I',raw,344+16+4,2)
        args.replay.write_bytes(raw)
        run(args,choice=choice,sample=lambda *data:capture(args,*data))
