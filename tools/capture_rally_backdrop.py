"""Read the original backdrop inputs at the stationary China grid in each edition."""
import json
import re
from pathlib import Path
import struct
import tempfile

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import run
from rally_f0_page_routes import decode, profiles
from verify_rally_fog_sequence import fixtures


def capture(args,out,tmp,base,cmd,arm,wait,read,word,fetch,index,car):
    profile={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[profile]['image']).read_bytes()
    signature=bytes.fromhex('60b8782cfffff72d')
    assert image.count(signature)==1
    entry=image.index(signature)
    ops=list(decode.disasm(image[entry:entry+100],entry))
    top_store=next(i for i in ops if i.mnemonic=='mov' and i.op_str.endswith('], eax'))
    column_store=next(i for i in ops if i.address>top_store.address and i.mnemonic=='mov' and i.op_str.endswith('], eax'))
    camera=next(i for i in ops if i.mnemonic=='mov' and i.op_str.startswith('esi, dword ptr [0x'))
    cmd('EXEC REFKEY F4 1')
    for _ in range(75):
        arm(fetch)
        wait([fetch])
        if word(index)==15:
            cmd('EXEC REFKEY F4 0')
    if args.mirror:
        assert args.exe=='STRT3FX'
        # Temporarily select the original mirror preference in the isolated replay.
        outer=decode.disasm(image[0x34af4:0x34af4+400],0x34af4)
        switch=next(i for i in outer if i.mnemonic=='cmp' and i.op_str.startswith('dword ptr [0x'))
        address=word(base+switch.address+switch.disp_offset)
        cmd(f'EXEC SMP {address:x} d:1')
        arm(0x78eb0)
        wait([0x78eb0])
    arm(column_store.address+column_store.size)
    wait([column_store.address+column_store.size])
    def value(operand):
        return struct.unpack('<i',read(base+operand.mem.disp,4))[0]
    state=dict(executable=args.exe,entry=hex(entry),record=word(index),
               projection=value(ops[2].operands[0]),centre=value(ops[7].operands[1]),
               top=value(top_store.operands[0]),column=value(column_store.operands[0]),
               camera=list(struct.unpack('<6i',read(value(camera.operands[1]),24))))
    if args.exe=='STRT3FX':
        calls=[i for i in decode.disasm(image[entry:0x7b3cd],entry) if i.mnemonic=='call']
        call=calls[int(args.condition==2)]
        arm(call.address)
        wait([call.address])
        target=word(base+call.operands[0].mem.disp)
        state['service']=hex(target-base)
        state['arguments']=list(struct.unpack('<5i',read(base+0xaa5b8,20)))
        state['height']=word(base+0x81e24)
        state['mirror']=word(base+0xaa5b0)
        state['x_offset']=word(base+0xaa6b8)
        state['y_offset']=word(base+0xaa6bc)
        assert bool(state['mirror'])==args.mirror
        state['service_prefix']=read(target,64).hex()
        assert target-base==0xcb6b0
        solid=state['arguments'][4]==9
        draw=0xcbb72 if solid else 0xcb99a
        arm(draw)
        wait([draw])
        state['vertices']=[struct.unpack('<15f',read(word(base+push+1),60))
                           for push in ((0xcbb6d,0xcbb68,0xcbb63,0xcbb77) if solid else (0xcb937,0xcb907,0xcb8ee,0xcb99f))]
        assert all(abs(v[j])<1024 for v in state['vertices'] for j in (0,1,9,10))
        xs=word(word(base+0xcb859+1))
        ys=word(base+0xcb835+3)
        state['axes']={k:[struct.unpack('<f',read(ptr+4*i,4))[0] for i in indices]
                       for k,ptr,indices in [('x',xs,(0,1,319,639)),('y',ys,(0,1,100,267,399))]}
        after=call.address+call.size
        arm(after)
        wait([after])
        surface=cmd('EXEC REFVOODOOSURFACE')
        target=re.search(r'Voodoo surfaces 640 480 \d+ \d+ ([01])',surface)
        assert target,surface
        raster=re.search(r'Voodoo raster ([0-9a-f ]+) ([0-9-]+ [0-9-]+ [0-9-]+ [0-9-]+ [0-9-]+ [0-9-]+)',surface)
        if raster:
            state['raster_registers']=[int(v,16) for v in raster[1].split()]
            state['raster_vertices_12_4']=[int(v) for v in raster[2].split()]
        pixels=(tmp/('BACK.565' if target[1]=='1' else 'FRONT.565')).read_bytes()
        assert len(pixels)==640*480*2
        (out/'before-scenery.rgb565').write_bytes(pixels)
    (out/'backdrop.json').write_text(json.dumps(state,indent=2)+'\n')
    print(state,flush=True)


if __name__=='__main__':
    p=arguments()
    p.add_argument('--condition',type=int,choices=(0,1,2),default=0)
    p.add_argument('--mirror',action='store_true')
    for arg in ('choice','recording'):
        p.add_argument('--'+arg,type=Path,required=True)
    p.set_defaults(pro_track=None,profile=None,menu_team=None,ghost=False,traffic=False,observe=False,timeout=70)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        choice,files=fixtures(Path(d),args.choice,args.recording,(args.condition,))
        args.replay=files[0]
        run(args,choice=choice,sample=lambda *data:capture(args,*data))
