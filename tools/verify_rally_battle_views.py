"""Run the five original frame dispatchers down to camera, car and raster services."""
import json
from pathlib import Path
import struct

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_ESP

from rally_f0_page_routes import decode, profiles, stack
from rally_f0_replays import Original, u32


entries={'rally':0x23b50,'STARTH':0x23b48,'START65L':0x2498c,
         'START65H':0x2498c,'rally-3dfx':0x34af4}


def verify(name, entry):
    original=Original(name)
    uc=original.machine
    blob=Path(profiles[name]['image']).read_bytes()

    def code(pc):
        return list(decode.disasm(blob[pc:pc+original.functions[pc]['bytes']],pc))

    def word(at):
        return struct.unpack('<I',uc.mem_read(at,4))[0]

    def calls(pc):
        return [int(s,16) for s in original.functions[pc]['calls']]

    outer=code(entry)
    outer_calls=calls(entry)
    camera,scene,_,_,line=outer_calls[:5]
    hud=outer_calls[-1]
    solo_overlay=outer_calls[-4]
    inner=code(scene)
    detach,_,set_view,car,window,world,attach,_=calls(scene)
    mode=next(i.operands[0].mem.disp for i in outer if i.mnemonic=='test')
    targets=next(i.operands[1].mem.disp for i in inner if 'eax*4' in i.op_str)
    base=next(i.operands[1].mem.disp for i in outer if i.op_str.startswith('esi, dword ptr ['))
    mirror=next(i.operands[0].mem.disp for i in outer if i.op_str.startswith('dword ptr [0x') and i.mnemonic=='cmp')
    enabled=next(i.operands[0].mem.disp for i in inner if i.mnemonic=='cmp')
    count=next(i.operands[1].mem.disp for i in inner if i.op_str.startswith('ebp, dword ptr ['))
    first_car=next(i.operands[1].imm for i in inner if i.mnemonic=='mov' and i.op_str.startswith('ebx, 0x'))
    scale=2 if name in ('STARTH','START65H','rally-3dfx') else 1
    bytes_per_pixel=1 if name in ('rally','STARTH') else 2
    width=320*scale
    half_offset=width*100*scale*bytes_per_pixel
    base_value=0x300000
    glide=name=='rally-3dfx'
    pointers=[stack+0x1000+i*0x1000 for i in range(3)]
    trace=[]

    def hook(uc,at,size,label):
        a,d,b,c=[uc.reg_read(reg) for reg in (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX)]
        offset=word(base)-base_value
        if label=='camera': args=(pointers.index(a),d)
        elif label=='view': args=(pointers.index(a-0xa64),)
        elif label=='car': args=((a-first_car)//0xcc8,d)
        elif label in ('detach','attach'): args=(b,)
        elif label=='window': args=(d,b)
        elif label=='line':
            if glide:
                y,colour=struct.unpack('<II',uc.mem_read(uc.reg_read(UC_X86_REG_ESP)+4,8))
                args=(d,b,c,y,colour)
            else: args=(a,d,b,c,word(colour_word))
        else: args=()
        trace.append((label,offset,*args))

    if not glide:
        colour_word=next(i.operands[0].mem.disp for i in outer if i.mnemonic=='mov' and i.op_str.endswith('], edi'))
    for at,label in [(camera,'camera'),(set_view,'view'),(car,'car'),(window,'window'),(world,'world'),
                     (attach,'attach'),(detach,'detach'),(line,'line'),(hud,'hud'),(solo_overlay,'overlay')]:
        assert at!=scene
        uc.mem_write(at,b'\xc2\x08\0' if glide and label=='line' else b'\xc3')
        uc.hook_add(UC_HOOK_CODE,hook,label,begin=at,end=at)
    for i,pointer in enumerate(pointers):
        uc.mem_write(targets+4*i,u32(pointer))
        uc.mem_write(pointer+0xadc,u32(pointer))
    uc.mem_write(enabled,u32(1))
    checked=0
    for drivers in (2,6):
        uc.mem_write(count,u32(drivers))
        for split in (False,True):
            uc.mem_write(mode,u32(0x40 if split else 0))
            for show_mirror in (False,True):
                uc.mem_write(mirror,u32(show_mirror))
                for v0 in range(7):
                    views=(v0,(v0+3)%7,5)
                    for pointer,view in zip(pointers,views):
                        uc.mem_write(pointer+0xae4,u32(view))
                    uc.mem_write(base,u32(base_value))
                    trace.clear()
                    original.run(entry,1234,0)
                    expected=[]
                    selected=[0,1] if split else [0,2] if show_mirror and v0!=1 else [0]
                    for player in selected:
                        off=half_offset if player==1 else 0
                        expected.append(('camera',off,player,1234))
                        hidden=views[player] in (2,5)
                        parts=[pointers[player]+offset for offset in (0xbf0,0xbf8)]
                        if hidden: expected.extend(('detach',off,part) for part in parts)
                        expected.append(('view',off,player))
                        expected.extend(('car',off,i,player) for i in range(drivers))
                        expected.append(('window',off,80*scale,14*scale) if views[player]==5 else ('world',off))
                        if hidden: expected.extend(('attach',off,part) for part in parts)
                        if not split and player==0: expected.append(('overlay',0))
                    if split:
                        rows=[99,199] if scale==1 else [198,199,200,201,202,398,399,400]
                        expected.extend(('line',0,0,y,width,y,0) for y in rows)
                    expected.append(('hud',0))
                    assert trace==expected,(name,v0,trace,expected)
                    assert word(base)==base_value
                    checked+=1
    return dict(entry=hex(entry),scene=hex(scene),cases=checked,half_offset_bytes=half_offset,
                divider_rows=rows,sha256=profiles[name]['image_sha256'])


if __name__=='__main__':
    report={name:verify(name,entry) for name,entry in entries.items()}
    out=Path('build/verification/rally-f2/battle-views')
    out.mkdir(parents=True,exist_ok=True)
    (out/'original.json').write_text(json.dumps(report,indent=2)+'\n')
    print(sum(v['cases'] for v in report.values()),'original frame dispatches verified')
