"""Capture the sorted scene list before DOS dispatches the first object of a race view."""
from array import array
import hashlib
import json
import re
from pathlib import Path
import struct
import tempfile
import zlib

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import run
from rally_menu_fixups import decoder, profiles
from verify_rally_fog_sequence import fixtures


def sites(image):
    signature = bytes.fromhex('c1f802f7d866894502')
    assert image.count(signature) == 1
    key = image.index(signature)
    builder = key - (0x82226-0x82130)
    calls = [i for i in range(len(image)-5) if image[i] == 0xe8
             and i+5+struct.unpack_from('<i',image,i+1)[0] == builder]
    caller, = calls
    ops = list(decoder.disasm(image[caller:caller+48],caller))
    assert [op.mnemonic for op in ops[:7]] in (
        ['call','lea','mov','or','jle','call','mov'],
        ['call','lea','mov','test','jle','call','mov'])
    return builder,key,ops[6].address


def observe(args,out,tmp,base,cmd,arm,wait,read,word,fetch,index,car):
    profile = {'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image = Path(profiles[profile]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[profile]['image_sha256']
    builder,key,after = sites(image)
    cmd('EXEC REFKEY F4 1')
    while word(index)<24:
        arm(fetch)
        wait([fetch])
    cmd('EXEC REFKEY F4 0')
    while word(index)<args.at_record:
        arm(fetch)
        wait([fetch])
    arm(after)
    wait([after])
    count = word(word(base+builder+0x2c))
    table = word(base+builder+0x1a)
    keys = word(base+builder+0x20)
    catalog = word(word(base+key+0x28))
    assert 0 < count < 2048
    records = read(table,count*20)
    ordered = list(struct.unpack(f'<{count}i',read(keys,count*4)))
    assert ordered == sorted(ordered)
    assert sorted(k & 65535 for k in ordered)==list(range(0,20*count,20))
    cache = {}
    def field(address,fmt):
        size=struct.calcsize(fmt)
        page=address & ~4095
        if address-page+size>4096:
            return struct.unpack(fmt,read(address,size))
        if page not in cache:
            cache[page]=read(page,4096)
        return struct.unpack_from(fmt,cache[page],address-page)
    camera = word(word(base+builder+2))
    eye = list(field(camera+12,'<3i'))
    ops = list(decoder.disasm(image[key:key+270],key))
    # Relocated absolute operands in the original visibility tests.
    def relocated(op):
        return word(word(base+op.address+op.size-4))
    cuts=[relocated(op) for op in ops if op.mnemonic in ('cmp','add') and op.op_str.startswith('eax, dword ptr [0x')]
    far,cx,cx2,right,cy,cy2,bottom = cuts[:7]
    assert cx==cx2 and cy==cy2
    far=struct.unpack('<i',struct.pack('<I',far))[0]
    viewport=dict(far=far,center=[cx,cy],last=[right,bottom])
    axes=field(camera+0x48,'<9i')
    smoke_slots={}
    if args.coverage or args.particles:
        from verify_rally_collision_sweep import collision_profiles
        _,_,addresses=list(collision_profiles(Path('build/assessment/rally-re/rally-fixed.bin'),
                                              [] if profile=='rally' else [profile],(0x1cf74,)))[-1]
        bank=word(base+addresses.get(0x1cf74,0x1cf74)+0x1d00a-0x1cf74)
        pilot=struct.unpack_from('<I',args.replay.read_bytes(),4)[0]
        roster=car-pilot*0xcc8
        for driver in range(6):
            for slot in range(16):
                obj,=field(roster+driver*0xcc8+0x228+40*slot,'<I')
                ptr,=field(bank+obj*28,'<I')
                assert ptr not in smoke_slots
                smoke_slots[ptr]=(driver,slot)
    objects=[]
    for k in ordered:
        distance,tag,x,y,z=struct.unpack_from('<IIiii',records,k & 65535)
        actor=tag & 0x3fffffff
        model,=field(actor,'<I')
        header,=field(catalog+4*model,'<I')
        bias,=field(header+196,'<i')
        position=field(actor+8,'<3i')
        objects.append(dict(key=k, distance=distance, dynamic=bool(tag&0x40000000),
                            model=model,bias=bias,radius=field(header,'<i')[0],world=position,view=(x,y,z)))
        if actor in smoke_slots:
            objects[-1]['smoke_slot']=smoke_slots[actor]
            objects[-1]['phase']=field(actor+32,'<I')[0]
    (out/'order.json').write_text(json.dumps(dict(edition=args.exe,record=word(index),eye=eye,axes=axes,viewport=viewport,objects=objects),
                                           separators=(',',':'))+'\n')
    if args.far_polygons:
        from verify_rally_far_clip import far_layout
        dispatch=json.loads(Path('build/verification/rally-f0/material-selectors.json').read_text())['profiles'][profile]['initial_dispatch']
        writers={int(dispatch[str(m)][3],16):m for m in (64,128,160)}
        layouts={pc:far_layout(image,pc,m) for pc,m in writers.items()}
        packets=[]
        def registers(*names):
            return [int(v,16) for v in cmd('EXEC EV '+' '.join(names)).strip().splitlines()[-1].split()]
        def segment(name):
            return int(re.search(r'\bb:([0-9a-f]+)',cmd('EXEC SELINFO '+name),re.I)[1],16)
        def read_fields(address,fmt):
            return struct.unpack(fmt,read(address,struct.calcsize(fmt)))
        for _ in range(args.far_polygons):
            arm(*writers)
            pc=wait(writers)
            layout=layouts[pc]
            material=writers[pc]
            face,target,stack=registers('EBP','EDI','ESP')
            caller=word(stack)-base
            mat,count=read_fields(face+4,'<2h')
            indices=read_fields(face+8,f'<{count}h')
            depths,coords=segment('FS'),segment('GS')
            uv=0
            su=sv=0
            if material!=128:
                uv=word(base+layout['uv']) if material==64 else base+layout['uv']
            points=[]
            for idx in indices:
                z=read_fields(depths+2*idx,'<i')[0]
                x,y=read_fields(coords+2*idx,'<2i')
                py,px=read_fields(base+layout['xy']+idx,'<2h')
                tu,tv=read_fields(uv+idx,'<2h') if uv else (0,0)
                points.append([-x,y,-z,tu,tv,px,py])
            packet=dict(material=material,far=-read_fields(base+layout['cutoff'],'<i')[0],
                        mirror=word(base+layout['mode'])&1,centre=word(base+layout['centre']),
                        extent=[su,sv],points=points)
            scratch=word(base+layout['surface'])
            arm(caller)
            wait([caller])
            if material!=128:
                packet['extent']=[word(word(base+at)) for at in layout['scale_operands']]
            packet['output']=[]
            if registers('EDI')[0]==target:
                n=word(scratch+4)
                assert 3<=n<=12,n
                for j in range(n):
                    if material==128:
                        y,x=read_fields(scratch+12+4*j,'<2h')
                        packet['output'].append([x,y])
                    else:
                        z,z2,y,x,u,v=read_fields(scratch+8+16*j,'<2i4h')
                        assert z==z2
                        packet['output'].append([x,y,z,u,v])
            packets.append(packet)
        (out/'far-polygons.json').write_text(json.dumps(packets,separators=(',',':'))+'\n')
    if args.screen_polygons:
        from verify_rally_screen_clip import material_walkers, screen_layout
        entry,_=material_walkers(profile)
        depth_slot,right,lower_operand=screen_layout(image,entry)
        bottom_address=word(base+lower_operand)
        def registers(*names):
            return [int(v,16) for v in cmd('EXEC EV '+' '.join(names)).strip().splitlines()[-1].split()]
        def vertices(address,count):
            assert 0<count<=24
            packed=struct.iter_unpack('<4h',read(address,8*count))
            depths=struct.unpack(f'<{count}i',read(base+depth_slot,4*count))
            return [(x,y,u,v,z) for (y,x,u,v),z in zip(packed,depths,strict=True)]
        packets=[]
        for _ in range(args.screen_polygons):
            arm(entry)
            wait([entry])
            source,count,stack=registers('ESI','ECX','ESP')
            incoming=vertices(source,count)
            dest=word(stack)-base
            test=list(decoder.disasm(image[dest:dest+12],dest))
            assert test[0].mnemonic=='jge' and test[1].mnemonic=='ret'
            ok,empty=int(test[0].op_str,16),test[1].address
            arm(ok,empty)
            hit=wait([ok,empty])
            outgoing=vertices(*registers('ESI','ECX')) if hit==ok else []
            packets.append(dict(right=right,bottom=word(bottom_address),input=incoming,output=outgoing))
        (out/'screen-polygons.json').write_text(json.dumps(packets,separators=(',',':'))+'\n')
    if args.coverage:
        assert args.exe=='STRT3FX' and not args.blocks and len(objects)<255
        stop=0x78e92
        assert image[stop:stop+2]==bytes.fromhex('ff0d')
        remaining=word(base+stop+2)
        def surface():
            reply=cmd('EXEC REFVOODOOSURFACE')
            match=re.search(r'Voodoo surfaces 640 480 \d+ \d+ ([01])',reply)
            assert match,reply
            file=('FRONT.565','BACK.565')[int(match.group(1))]
            raw=array('H')
            raw.frombytes((tmp/file).read_bytes())
            assert len(raw)==640*480
            return raw
        before=surface()
        first=bytearray(len(before))
        last=bytearray(len(before))
        pairs={}
        draws=[]
        for i,record in enumerate(objects,1):
            arm(stop);wait([stop])
            assert word(remaining)==count+1-i
            after=surface()
            changed=0
            bounds=[640,480,-1,-1]
            for j,(old,new) in enumerate(zip(before,after)):
                if old==new:continue
                under=last[j]
                pairs[under,i]=pairs.get((under,i),0)+1
                last[j]=i
                if not first[j]:first[j]=i
                changed+=1
                x,y=j%640,j//640
                bounds=[min(bounds[0],x),min(bounds[1],y),max(bounds[2],x),max(bounds[3],y)]
            draws.append(dict(id=i,model=record['model'],changed=changed,bounds=bounds if changed else None))
            before=after
        (out/'owner-masks.zlib').write_bytes(zlib.compress(first+last))
        (out/'scene.565.zlib').write_bytes(zlib.compress(before.tobytes()))
        (out/'coverage.json').write_text(json.dumps(dict(draws=draws,
            overlaps=[[a,b,n] for (a,b),n in sorted(pairs.items())]),separators=(',',':'))+'\n')
    if args.blocks:
        # Static mesh branch, after composing both view matrices and before
        # publishing the block weight. The first occurrence is the vehicle path.
        signature=bytes.fromhex('8dbd480100008d75588dadd0000000e8')
        matches=[i for i in range(len(image)) if image.startswith(signature,i)]
        assert len(matches)==2
        stop=matches[1]+22
        assert image[stop-2:stop+1]==bytes.fromhex('5d5ae8')
        rows=[]
        while len(rows)<args.blocks:
            arm(stop,fetch)
            if wait([stop,fetch])==fetch:break
            values=cmd('EXEC EV EDX EBP').strip().splitlines()[-1].split()
            context,block=map(lambda v:int(v,16),values)
            data=read(context,0xdc)
            tag=struct.unpack_from('<I',data,0xd8)[0]
            actor=struct.unpack('<8i',read(tag&0x3fffffff,32))
            rec=read(block,0x178)
            hdr=word(struct.unpack_from('<I',data,0x14)[0]+12)
            model=struct.unpack_from('<I',data)[0]
            authored=struct.unpack('<6i',read(model+hdr+4,24))
            rows.append(dict(actor=actor,dynamic=bool(tag&0x40000000),
                             eye=struct.unpack('<6i',read(camera,24)),
                             block=struct.unpack_from('<I',data,8)[0],bind=authored,
                             pose=struct.unpack_from('<6i',rec,0x10),
                             matrix=struct.unpack_from('<12i',rec,0x118),
                             inverse=struct.unpack_from('<12i',rec,0x148)))
        assert rows
        (out/'scenery-blocks.json').write_text(json.dumps(rows,separators=(',',':'))+'\n')
    print(args.exe,len(objects),'objects',sum(o['dynamic'] for o in objects),'dynamic',flush=True)


if __name__=='__main__':
    p=arguments()
    for arg in ('choice','recording'):
        p.add_argument('--'+arg,type=Path,required=True)
    p.add_argument('--blocks',type=int,default=0,help='Capture original scenery block transforms')
    p.add_argument('--coverage',action='store_true',help='record changed Voodoo pixels by original object for one STRT3FX race view')
    p.add_argument('--particles',action='store_true',help='identify DOS driver and slot for every submitted smoke object')
    p.add_argument('--far-polygons',type=int,default=0,help='capture far-plane face inputs and projected outputs in the race')
    p.add_argument('--screen-polygons',type=int,default=0,help='capture complete textured polygons on both sides of the original viewport walker')
    p.add_argument('--at-record',type=int,default=24)
    p.set_defaults(pro_track=None,profile=None,menu_team=None,ghost=False,traffic=False,observe=False,timeout=70)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as work:
        choice,files=fixtures(Path(work),args.choice,args.recording,(0,),max(96,args.at_record+24))
        args.replay=files[0]
        run(args,choice=choice,sample=lambda *params:observe(args,*params))
