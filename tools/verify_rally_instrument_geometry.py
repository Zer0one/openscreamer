"""Compare Rally's native dial filters and needle endpoints to original x86."""
import ctypes as C
import json
import math
import struct
import subprocess
import tempfile
from pathlib import Path

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
                               UC_X86_REG_EIP, UC_X86_REG_ESP)
from rally_f0_page_routes import decode, directory, hud_entries, memory_operand, original_machine, profiles, read, stack
from rally_f0_instruments import original_fields, run_case
from rally_f0_replays import Original, STOP, indexed, match, u32


def start_sprites(profile, lib):
    blob = Path(profiles[profile]['image']).read_bytes()
    start = hud_entries[profile][0]
    code = list(decode.disasm(blob[start:start+4000],start))
    [index] = [i for i,op in enumerate(code) if op.mnemonic=='add' and op.op_str=='eax, 0x2f'
               and code[i-1].op_str=='edx, 0x3c']
    block = code[index-15:index+3]
    clock = memory_operand(block[0])
    mode = memory_operand(block[5])
    car = block[8].operands[0].mem.disp
    selected = memory_operand(block[7])
    pitch = block[7].operands[-1].imm
    uc = original_machine(blob)
    draw = block[-2].address
    stop = block[-1].address
    draws = []
    def capture(machine,pc,size,user):
        draws.append((machine.reg_read(UC_X86_REG_EAX),machine.reg_read(UC_X86_REG_EDX)))
        machine.reg_write(UC_X86_REG_EIP, stop)
    uc.hook_add(UC_HOOK_CODE,capture,begin=draw,end=draw)
    uc.mem_write(selected,struct.pack('<I',2))
    count = 0
    for time in (0,.99,1,1.99,2,2.99,3,3.99,4,4.01):
        for flags in (0,1,2):
            for bits in (0,4,0x40,0x80):
                draws.clear()
                uc.mem_write(clock,struct.pack('<f',time))
                uc.mem_write(mode,struct.pack('<I',bits))
                uc.mem_write(car+2*pitch,struct.pack('<I',flags))
                uc.emu_start(block[0].address,stop,count=128)
                assert uc.reg_read(UC_X86_REG_EIP)==stop
                sprite=lib.start_sprite(C.c_float(time),bits,flags)
                assert draws==([] if sprite<0 else [(sprite,60)]),(profile,time,bits,flags,draws,sprite)
                count+=1
    return count


def time_strings(original, lib):
    pc = match(original,indexed('rally'),0x2f538,{})
    machine = original.machine
    sp, out = stack+0x8000, stack+0x200
    samples = [i/100 for i in range(201)]+[59.999,60.,60.01,3599.999,3600.,36000.]
    for value in samples:
        we = C.create_string_buffer(32)
        lib.time_string(we,C.c_float(value))
        machine.reg_write(UC_X86_REG_ESP,sp)
        machine.mem_write(sp,u32(STOP)+struct.pack('<f',value))
        machine.reg_write(UC_X86_REG_EAX,out)
        machine.mem_write(out,b'?'*32)
        machine.emu_start(pc,STOP,count=20000)
        assert machine.reg_read(UC_X86_REG_EIP)==STOP,(hex(pc),hex(machine.reg_read(UC_X86_REG_EIP)))
        assert we.value==bytes(machine.mem_read(out,32)).split(b'\0',1)[0],(value,we.value)
    return len(samples)


class Reading(C.Structure):
    _fields_=[(n,C.c_int) for n in ('sprite_y','digits_y','pivot_y','speed','gear')]+[('angle',C.c_float)]


def dial_calls(profile,lib,reference,scale,original):
    blob=Path(profiles[profile]['image']).read_bytes()
    entry=int(reference['entry'],16)
    body=original.functions[entry]
    services={key:int(val,16) for key,val in reference['services'].items()}
    ins=list(decode.disasm(blob[entry:entry+body['bytes']],entry))
    fields=original_fields(profile,ins,blob,services)
    checked=0
    for split in (False,True):
        for view in (0,1,6):
            for miles in (False,True):
                for speed in (0.,17.25,100.):
                    expected=run_case(blob,entry,services,fields,view=view,split=split,miles=miles,speed=speed)
                    actual=[]
                    for player in range(1+split):
                        state=(C.c_float*2)()
                        out=Reading()
                        visible=lib.frame(state,C.byref(out),split,player,view,miles,
                                          C.c_float(speed*(1+player)),C.c_float(50.*(1+player)),2+player)
                        if visible:
                            actual.extend([['sprite',22,238*scale,out.sprite_y*scale],
                                           ['format','%03d',out.speed],['text',267*scale,out.digits_y*scale,2,4,1],
                                           ['format','%d',out.gear],['text',299*scale,out.digits_y*scale,2,4,2*scale],
                                           ['needle',271,out.pivot_y,30,out.angle]])
                    assert actual==expected,(profile,split,view,miles,speed,actual,expected)
                    checked+=1
    return checked


def check(profile,lib):
    original=Original(profile)
    uc=original.machine
    reference=read('race-instruments')['profiles'][profile]
    needle=int(reference['services']['needle'],16)
    target=int(original.functions[needle]['calls'][-1],16)
    scale=2 if profile in ('STARTH','START65H','rally-3dfx') else 1
    glide=profile=='rally-3dfx'
    # The Glide line service also receives the target surface and two stack arguments.
    uc.mem_write(target,b'\xc2'+struct.pack('<H',8 if glide else 0))
    lines=[]
    def capture(machine,pc,size,user):
        regs=[machine.reg_read(r) for r in (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX)]
        if glide:
            y,colour=struct.unpack('<ii',machine.mem_read(machine.reg_read(UC_X86_REG_ESP)+4,8))
            assert colour==91
            regs=regs[1:]+[y]
        lines.append(regs)
    uc.hook_add(UC_HOOK_CODE,capture,begin=target,end=target)
    geometry=0
    for y in (71,168,171):
        for angle in [0.,1.,2.,2.0005]+[i*math.pi/32 for i in range(33)]:
            angle=C.c_float(angle)
            sp=stack+0x8000
            uc.reg_write(UC_X86_REG_ESP,sp)
            uc.mem_write(sp,u32(STOP)+struct.pack('<f',angle.value))
            uc.reg_write(UC_X86_REG_EAX,stack+256)
            uc.mem_write(stack+256,struct.pack('<ii',271,y))
            uc.reg_write(UC_X86_REG_EBX,2)
            uc.reg_write(UC_X86_REG_EDX,30)
            lines.clear()
            uc.emu_start(needle,STOP,count=3000)
            assert uc.reg_read(UC_X86_REG_EIP)==STOP
            points=(C.c_int*8)()
            lib.points(points,scale,y,angle)
            native=[list(points[2*i:2*i+2])+list(points[6:8]) for i in range(3)]
            assert native==lines,(profile,y,angle.value,native,lines)
            geometry+=1
    # Original instrument-to-draw traces use a controlled 0.5 easing sample.
    for name in ('stationary','metric','imperial','view6','overlay','split'):
        state=(C.c_float*2)()
        speed=0. if name=='stationary' else 100.
        lib.update(state,*map(C.c_float,(speed,50.,100.,.5)))
        trace=reference['cases'][name]
        shown=int(state[0]*(.625 if name=='imperial' else 1.))
        needle_angle=C.c_float(state[1]*C.c_float(math.pi).value).value
        assert shown==next(e[2] for e in trace if e[0]=='format')
        assert needle_angle==next(e[-1] for e in trace if e[0]=='needle')
    return dict(dial_layout_cases=dial_calls(profile,lib,reference,scale,original),time_string_cases=time_strings(original,lib),start_sprite_cases=start_sprites(profile,lib),geometry_cases=geometry,filter_cases=6,image_sha256=profiles[profile]['image_sha256'])


def main():
    with tempfile.TemporaryDirectory() as work:
        src=Path(work)/'instrument.c'
        src.write_text('#include "screamerrally/sr_hud_instruments.h"\n'
                       'void time_string(char *s,float t){rally_format_race_time(s,32,t);}\n'
                       'int start_sprite(float t,unsigned m,unsigned f){return rally_start_sprite(t,m,f);}\n'
                       'void points(int p[4][2],int s,int y,float a){rally_needle_points(p,s,y,a);}\n'
                       'int frame(rally_instruments *d,rally_dial_reading *o,int s,int p,int v,int m,float speed,float rpm,int g){return rally_dial_frame(d,o,s,p,v,m,speed,rpm,100,g,.5f); }\n'
                       'void update(rally_instruments *d,float v,float r,float m,float e){rally_instruments_update(d,v,r,m,e);}\n')
        dll=Path(work)/'instrument.dylib'
        subprocess.run(['cc','-O2','-ffp-contract=off','-dynamiclib','-Iport/src',src,'-o',dll],check=True)
        lib=C.CDLL(str(dll))
        cases={n:check(n,lib) for n in profiles if n!='s2'}
    (directory/'instrument-native-geometry.json').write_text(json.dumps(cases,indent=2)+'\n')
    print({n:(v['geometry_cases'],v['filter_cases']) for n,v in cases.items()})


if __name__=='__main__':
    main()
