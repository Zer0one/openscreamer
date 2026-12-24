"""Run the original Arcade and Time Attack result scenes and compare the native draw commands and scroll."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_ESP

from rally_f0_page_routes import decode,profiles,stack
from rally_f0_replays import Original,u32
from verify_rally_solo_finish import entries
from source_tree import code

CB=C.CFUNCTYPE(None,C.c_int,C.c_int,C.c_int,C.c_int,C.c_int,C.c_int,C.c_char_p)
shim=r'''
#include <stdio.h>
#include "screamerrally/sr_save_choice.h"
#include "screamerrally/sr_hud_instruments.h"
static void (*send)(int,int,int,int,int,int,const char*);
static int g_s,clip;
static char rally_game_text[64][40];
static void s2_sprite_centred(int y,int id){send(0,id,y,0,0,0,"");}
static void rally_hud_shade(int x,int y,int w,int h){send(1,x*g_s,y*g_s,w*g_s,h*g_s,0,"");}
static int s2_text_wide(const char*t,int font,int gap){return 0;}
static void s2_text(int x,int y,const char*t,int font,int colour,int gap){send(2,x,y,font,colour,clip,t);}
static void rally_result_clip(int t,int b){clip=t;}
static void hud_sprite_draw(int x,int y,int id){send(3,x,y,id,clip,0,"");}
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_hud_champ_result.h"
'''+code('screamerrally/sr_hud_scores')+r'''
static rally_choice_disk disk;
void start(int scale,void *out){
    g_s=scale;send=out;
    snprintf(rally_game_text[13],40,"REPLAY");snprintf(rally_game_text[14],40,"AGAIN");snprintf(rally_game_text[15],40,"EXIT");
    rally_choice_disk_init(&disk);
    for(int i=0;i<15;i++){
        rally_score_row r={.time=60+i+.25f,.team=(i+2)%4,.model=(i+1)%5};
        snprintf(r.name,sizeof r.name,"%03d",i);rally_score_insert(&disk,0,&r);
    }
}
void frame(int arcade,int choices,int rank,int choice,int blink,float timer,float dt,int *first,float *phase){
    rally_score_scroll_state s={*phase,*first};clip=0;
    rally_solo_score_board(&disk,0,rank,2,arcade,choices,choice,blink,timer,dt,&s);
    *first=s.first;*phase=s.scroll;
}
'''
def compare(name,pc,lib,arcade):
    orig=Original(name);u=orig.machine;b=Path(profiles[name]['image']).read_bytes()
    ins=list(decode.disasm(b[pc:pc+orig.functions[pc]['bytes']+4],pc))
    calls=[int(v,16) for v in orig.functions[pc]['calls']]
    def find(mnemonic,prefix):
        return next(x for x in ins if x.mnemonic==mnemonic and x.op_str.startswith(prefix))
    timer=find('fld','dword ptr [0x').operands[0].mem.disp
    rank_addr=timer+12
    assert any(f'[eax*4 + {rank_addr:#x}]' in i.op_str for i in ins)
    delta=next(i.operands[0].mem.disp for i in ins if i.mnemonic=='fld' and i.operands[0].mem.disp!=timer)
    game_text=find('mov','eax, dword ptr [0x').operands[1].mem.disp-(7 if arcade else 23)*4
    course=next(i.operands[1].mem.disp for i in ins if i.mnemonic=='imul' and i.op_str.endswith(', 0x4b0') and i.op_str.startswith('eax,'))
    times=next(i.operands[0].mem.disp for i in ins if i.mnemonic=='push' and i.op_str.startswith('dword ptr [edi + eax +'))
    # The left/right menu edge reloads the original blink register.
    key_at=next(i for i,x in enumerate(ins) if x.mnemonic=='call' and x.operands[0].imm==calls[10])
    blink=ins[key_at+1].operands[0].mem.disp
    scale=2 if name in ('STARTH','START65H','rally-3dfx') else 1
    rgb=name.startswith('START65')
    u.mem_write(course,u32(2))
    for idx,txt in [(13,b'REPLAY'),(14,b'AGAIN'),(15,b'EXIT')]:
        p=stack+0x100+idx*32;u.mem_write(p,txt+b'\0');u.mem_write(game_text+idx*4,u32(p))
    table=times+2*1200
    for i in range(15):
        for col,payload in enumerate((struct.pack('<f',60+i+.25),f'{i:03d}'.encode()+b'\0',u32(0),u32((i+2)%4),u32((i+1)%5))):
            u.mem_write(table+col*60+4*i,payload)
    expected=[];actual=[];clips={}
    @CB
    def emit(*args):actual.append(args)
    lib.start(scale,emit)
    def hook(uc,at,size,k):
        a,d,bv,c,sp=[uc.reg_read(r) for r in (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP)]
        def arg(i):return int.from_bytes(u.mem_read(sp+i*4,4),'little')
        if k=='format':
            fmt=orig.string(arg(2))
            vals=[orig.string(arg(i)) for i in (3,4,5)] if b'%s' in fmt else [arg(i) for i in (3,4,5)]
            u.mem_write(arg(1),fmt%tuple(vals)+b'\0')
        elif k=='title':expected.append((0,a,d,0,0,0,b''))
        elif k=='shade':expected.append((1,*( (a,d,bv,c) if rgb else (d,bv,c,arg(1)) ),0,b''))
        elif k=='half':expected.append((2,c+bv//2,d,arg(1),arg(2),0,orig.string(a)))
        elif k.startswith('clip'):clips[k]=bv//scale
        elif k=='text':expected.append((2,d//scale,bv//scale,arg(1),arg(2),clips['clip_text'],orig.string(c)))
        elif k=='sprite':expected.append((3,d//scale,bv//scale,c,clips['clip_sprite'],0,b''))
    indexes=(7,15,20,21,23,24,25) if arcade else (8,14,16,17,20,21,22)
    audio,half,clip_text,clip_sprite,fmt,text,sprite=indexes
    for idx,kind,pop in [(0,'key',0),(audio,'audio',0),(12,'title',0),(13,'shade',0 if rgb else 4),
                         (half,'half',8),(clip_text,'clip_text',4),(clip_sprite,'clip_sprite',4),(fmt,'format',0),(text,'text',12),(sprite,'sprite',4)]:
        at=calls[idx];u.mem_write(at,b'\xc2'+struct.pack('<H',pop));u.hook_add(UC_HOOK_CODE,hook,kind,begin=at,end=at)
    count=0
    for rank in (-1,0,2,9,14):
        for first,phase,seconds in ((0,0.,4.),(0,.5,4.5),(2,1.,5.5),(10,.75,8.25)):
            for choices in ((2,3) if arcade else (2,)):
                if arcade:
                    for addr in (timer+0x6c,timer+0x88):u.mem_write(addr,u32(choices==3))
                for select in range(choices):
                    for flash in (0,32):
                        for addr,v in [(timer,seconds),(delta,.125),(timer+40,phase)]:u.mem_write(addr,struct.pack('<f',v))
                        for addr,v in [(timer+4,1),(timer+8,0),(rank_addr,rank),(timer+36,select),(timer+44,first),(blink,flash)]:u.mem_write(addr,u32(v&0xffffffff))
                        expected.clear();actual.clear()
                        orig.run(pc,0,0)
                        row=C.c_int(first);fraction=C.c_float(phase)
                        lib.frame(arcade,choices,rank,select,flash,seconds,.125,C.byref(row),C.byref(fraction))
                        assert actual==expected,(name,rank,first,[(a,b)for a,b in zip(actual,expected) if a!=b][:3])
                        assert row.value==int.from_bytes(u.mem_read(timer+44,4),'little') and fraction.value==struct.unpack('<f',u.mem_read(timer+40,4))[0]
                        count+=1
    return dict(entry=hex(pc),cases=count)

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as t:
        src=Path(t)/'board.c';dll=Path(t)/'board.dylib';src.write_text(shim)
        subprocess.run(['cc','-dynamiclib','-Iport/src',src,'port/src/screamerrally/sr_save_choice.c','-o',dll],check=True)
        lib=C.CDLL(str(dll));lib.frame.argtypes=[C.c_int]*5+[C.c_float]*2+[C.POINTER(C.c_int),C.POINTER(C.c_float)]
        result={name+'-'+label:compare(name,pcs[index],lib,index==0) for name,pcs in entries.items() for index,label in [(0,'arcade'),(2,'attack')]}
    out=Path('build/verification/rally-f2/solo-results');out.mkdir(parents=True,exist_ok=True)
    (out/'solo-standings.json').write_text(json.dumps(result,indent=2)+'\n')
    print(sum(x['cases'] for x in result.values()),'original/native Arcade and Time Attack result boards')
