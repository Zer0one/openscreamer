"""Compare the high score selectors and both fifteen-place tables in each original."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP,UC_X86_REG_EBP,UC_X86_REG_EIP
from rally_f0_page_routes import decode,read,profiles,stack
from rally_f0_replays import Original,u32
from verify_rally_solo_finish import entries
from verify_rally_attack_board import CB
from source_tree import code

shim=r"""
#include <stdio.h>
#include <string.h>
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_save_choice.h"
static int g_s,g_rally_glide_hud,FB_H,g_clip[4],rally_track_order[7]={2,3,4,5,1,0,6};
static char rally_strings[260][40];
static void (*send)(int,int,int,int,int,int,const char*);
static uint32_t rally_ui_get32(const unsigned char *p){uint32_t n;memcpy(&n,p,4);return n;}
static void s2_sprite_centred(int y,int id){send(0,id,y,0,0,0,"");}
static int s2_text_wide(const char*t,int font,int gap){return 0;}
static void s2_text(int x,int y,const char*t,int f,int colour,int gap){send(1,x,y,f,colour,g_clip[2]/g_s,t);}
static void hud_sprite_draw(int x,int y,int id){send(2,x,y,id,g_clip[2]/g_s,0,"");}
static void rally_hud_shade(int x,int y,int w,int h){send(3,x,y,w,h,0,"");}
"""+code('screamerrally/sr_menu_records')+r"""
void frame(rally_choice_disk *disk,int field,int row,int event,int stadium,unsigned blink,int scale,int *res,void *cb){
    send=cb;g_s=scale;FB_H=200*scale;g_clip[2]=0;
    for(int i=142;i<=158;i++)snprintf(rally_strings[i],40,"T%d",i);
    rally_record_page page;rally_records_load(&page,disk);page.field=field;page.row=row;
    unsigned r=rally_records_event(&page,event,stadium,disk);
    if(page.field!=field)blink=32;
    rally_records_draw(&page,disk,blink);memcpy(res,page.filter,16);res[4]=page.field;res[5]=page.row;res[6]=r;
}
"""
def compare(name,lib):
    pages=read('menu-slot-variants')[name]['page_pointer_correspondences']
    pc,end=[int(pages[k]['entry'],16) for k in ('0x37944','0x382d8')]
    raw=Path(profiles[name]['image']).read_bytes()
    orig=Original(name);u=orig.machine
    ins=list(decode.disasm(raw[pc:end],pc))
    calls=[(i,x.operands[0].imm) for i,x in enumerate(ins) if x.mnemonic=='call']
    assert len(calls)==39
    start=next(i for i,x in enumerate(ins) if x.mnemonic=='cmp' and x.op_str=='eax, 4')-1
    event_at=ins[start].operands[1].mem.disp
    field,row,prev=[ins[i].operands[0].mem.disp for i in (11,12,ins.index(next(x for x in ins[13:] if x.mnemonic=='mov' and x.op_str.startswith('dword ptr [ebp +'))))]
    settings=next(x.operands[1].mem.disp for x in ins[start:] if x.mnemonic=='mov' and x.op_str.startswith('ebx, dword ptr [0x'))
    # The first absolute EBX load on Enter reads filter 1 (game mode).
    settings-=4
    stadium=next(x.operands[0].mem.disp for x in ins[start:] if x.mnemonic=='cmp' and x.op_str.startswith('dword ptr [0x') and x.op_str.endswith(', 4'))
    blink=next(x.operands[0].mem.disp for x in ins[start:] if x.mnemonic=='mov' and x.op_str.startswith('dword ptr [0x') and x.op_str.endswith(', edx') and x.operands[0].mem.disp<pc+0x30000)
    texts=next(x.operands[1].mem.disp for x in ins[calls[12][0]:] if x.mnemonic=='mov' and x.op_str.startswith('eax, dword ptr [eax*4 +'))
    cfg=settings-0x58
    low=name in ('rally','START65L');scale=1 if low else 2
    bp=stack+0x8000;sp=bp-0x150
    disk=C.create_string_buffer(34048);lib.rally_choice_disk_init(disk)
    for g in range(105):
        for i in range(15):
            at=0x9f4+300*g+i*4
            for off,val in enumerate((struct.pack('<f',50+2*g+i+.25),f'{g:03}'.encode()+b'\0',u32(0),u32(i%4),u32(i%5))):
                disk[at+60*off:at+60*off+4]=val
    u.mem_write(cfg,disk.raw)
    for i in range(17):
        p=stack+0x1200+i*16;u.mem_write(p,f'T{i+142}'.encode()+b'\0');u.mem_write(texts+i*4,u32(p))
    expected=[];actual=[];clip=[0,0]
    @CB
    def collect(*args):actual.append(args)
    def hook(uc,at,length,kind):
        a,d,b,c,s=[uc.reg_read(reg) for reg in (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP)]
        def arg(i):return int.from_bytes(u.mem_read(s+4*i,4),'little')
        if kind=='title':expected.append((0,a,d,0,0,0,b''))
        elif kind=='half':expected.append((1,c+b//2,d,arg(1),arg(2),0,orig.string(a)))
        elif kind=='centre':expected.append((1,160,d,b,c,0,orig.string(a)))
        elif kind=='textclip':clip[0]=b//scale
        elif kind=='spriteclip':clip[1]=b//scale
        elif kind=='shade':
            rect=(a,d,b,c) if name.startswith('START65') else (d,b,c,arg(1))
            expected.append((3,*(v//scale for v in rect),0,b''))
        elif kind=='text':expected.append((1,d//scale,b//scale,arg(1),arg(2),clip[0],orig.string(c)))
        elif kind=='sprite':expected.append((2,d//scale,b//scale,c,clip[1],0,b''))
        elif kind=='format':
            fmt=orig.string(arg(2))
            vals=tuple(orig.string(arg(i)) for i in (3,4,5)) if b'%s' in fmt else tuple(arg(i) for i in (3,4,5))
            u.mem_write(arg(1),fmt%vals+b'\0')
    for idx,k,pop in [(12,'title',0),(13,'half',8),(17,'centre',4),(18,'textclip',4),(19,'spriteclip',4),(20,'shade',0 if name.startswith('START65') else 4),(11,'format',0),(30 if low else 32,'text',12),(31 if low else 33,'sprite',4)]:
        at=calls[idx][1];u.mem_write(at,b'\xc2'+struct.pack('<H',pop));u.hook_add(UC_HOOK_CODE,hook,k,begin=at,end=at)
    total=0
    for mode in range(3):
        for lap in range(2):
            for pos in (0,2,5,8,12,13,14):
                for tab in range(5):
                    for event in (0,1,2,4,8,16):
                        vals=(lap,mode,1 if mode==2 else pos%4,(5+tab)% (7 if pos%2 else 6))
                        cfgraw=struct.pack('<4I',*vals);disk[0x58:0x68]=cfgraw
                        u.mem_write(settings,cfgraw);u.mem_write(stadium,u32(4 if pos%2 else 3))
                        flash=32 if pos%2 else 0
                        for addr,v in ((event_at,event),(blink,flash),(bp+field,tab),(bp+row,pos),(bp+prev,stack+0x340)):
                            u.mem_write(addr,u32(v))
                        u.reg_write(UC_X86_REG_ESP,sp);u.reg_write(UC_X86_REG_EBP,bp)
                        expected.clear();actual.clear();clip[:]=[0,0]
                        stop=ins[calls[24][0]+1].address;u.emu_start(ins[start].address,stop,count=30000)
                        assert u.reg_read(UC_X86_REG_EIP)==stop
                        out=(C.c_int*7)();lib.frame(disk,tab,pos,event,pos%2,flash,scale,out,collect)
                        want=list(struct.unpack('<4I',u.mem_read(settings,16)))+[int.from_bytes(u.mem_read(bp+offset,4),'little') for offset in (field,row)]
                        assert list(out[:6])==want,(name,tab,pos,event,list(out),want)
                        assert expected==actual,(name,vals,tab,pos,event,[(a,b) for a,b in zip(expected,actual) if a!=b][:3],len(expected),len(actual))
                        total+=1
    return dict(entry=hex(pc),cases=total)
if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        src=Path(tmp)/'records.c';dylib=src.with_suffix('.dylib');src.write_text(shim)
        subprocess.run(['cc','-dynamiclib','-Iport/src',src,'port/src/screamerrally/sr_save_choice.c','-o',dylib],check=True)
        lib=C.CDLL(str(dylib));result={n:compare(n,lib) for n in entries}
    out=Path('build/verification/rally-f2/solo-results/records-page.json');out.parent.mkdir(parents=True,exist_ok=True)
    out.write_text(json.dumps(result,indent=2)+'\n');print(sum(v['cases'] for v in result.values()),'original/native records screens')
