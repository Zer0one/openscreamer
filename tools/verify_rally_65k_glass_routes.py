"""Replay Rally glass pixels from day, night and fog against both DOS high-colour writers."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_FS, UC_X86_REG_GS, UC_X86_REG_ES, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_EIP, UC_X86_REG_EAX, UC_X86_REG_ESP, UC_X86_REG_GDTR
from rally_f0_page_routes import profiles, stack
from rally_f0_replays import Original, STOP
from verify_rally_indexed_routes import BUILD, DATA, BUNDLE
from verify_rally_spring_reach import link_probe
from verify_rally_visibility import descriptor


def instrument(tmp):
    src=Path('port/src/main.c').read_text()
    read='            if (keyed && idx == 0) continue;       /* routine 64: 0 = nothing */'
    half='fb[pi] = high_fade(os_half565(under, pm->palette[idx]), fade);'
    opaque='fb[pi] = pm->highcolor ? high_fade(flat >= 0 ? (uint16_t)flat : pm->palette[idx], fade) : tiewon ? pal_near(0xff00ff) : (uint8_t)idx;'
    assert all(src.count(marker)==1 for marker in (read,half,opaque))
    hook='glass_pixel(idx, pm->palette[idx], beneath, os_pack565(os_pixel_rgb(fb[pi], g_pal)), fade, g_dpt)'
    src=src.replace(read,'''            unsigned beneath=0;
            if(m->type==256 && pm->highcolor) {
                beneath=os_pack565(os_pixel_rgb(fb[pi],g_pal));
                if(!idx)'''+hook+''';
            }
'''+read).replace(half,half+'\n                '+hook+';').replace(opaque,opaque+'\n            if(m->type==256 && pm->highcolor)'+hook+';')
    # The original vehicle column writer bypasses the general triangle loop.
    # Record the index and backdrop at the actual store in both paths.
    marker='            uint16_t colour = map->palette[index];'
    half_column='fb[pixel] = high_fade(os_half565(under,colour),j->fade);'
    opaque_column='fb[pixel] = high_fade(colour,j->fade);'
    assert all(src.count(m)==1 for m in (marker,half_column,opaque_column))
    sample='glass_pixel(index,colour,back,os_pack565(os_pixel_rgb(fb[pixel],g_pal)),j->fade,g_dpt);'
    src=src.replace(marker,marker+'\n            unsigned back=os_pack565(os_pixel_rgb(fb[pixel],g_pal));'
                         +'\n            if(glass && !index)'+sample)
    src=src.replace(half_column,half_column+'\n                    '+sample)
    src=src.replace(opaque_column,opaque_column+'\n            if(glass)'+sample)
    preamble=r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t buckets[3][2][32];
struct sample {uint32_t row,index,palette,before,after,count;};
static struct sample sample[3][2][32];
static unsigned char depth_palette[196608];
static void glass_pixel(unsigned idx,unsigned colour,unsigned under,unsigned out,const unsigned char *fade,const unsigned char *depth){
    unsigned group=idx==0?0:idx<240?1:2, f=fade!=NULL;
    unsigned row=fade?(unsigned)(fade-depth)/256:256, bin=(idx^colour^under^row)&31;
    static int copied;
    if(fade && !copied){memcpy(depth_palette,depth,sizeof depth_palette);copied=1;}
    if(!buckets[group][f][bin]++)sample[group][f][bin]=(struct sample){row,idx,colour,under,out,0};
}
__attribute__((destructor)) static void save_glass(void){
    FILE *f=fopen(getenv("RALLY_GLASS_SAMPLES"),"wb");
    if(!f || fwrite(depth_palette,sizeof depth_palette,1,f)!=1)abort();
    for(unsigned i=0;i<3;i++)for(unsigned j=0;j<2;j++)for(unsigned k=0;k<32;k++)if(buckets[i][j][k]){
        sample[i][j][k].count=buckets[i][j][k];if(fwrite(&sample[i][j][k],sizeof(struct sample),1,f)!=1)abort();
    }
    if(fclose(f))abort();
}
"""
    path=tmp/'glass.c'
    path.write_text(preamble+src)
    return link_probe(BUILD,tmp,'main',path)


class OriginalGlass:
    def __init__(self,edition):
        image=Path(profiles[edition]['image']).read_bytes()
        assert hashlib.sha256(image).hexdigest()==profiles[edition]['image_sha256']
        gen, writer={'START65H':(0x44154,0xda73b),'START65L':(0x43d44,0xdb30b)}[edition]
        def word(pos):
            return struct.unpack_from('<I',image,pos)[0]
        cpu=self.cpu=Original.from_image(image,{}).machine
        sp=stack+0x8000
        cpu.mem_write(sp,struct.pack('<If',STOP,0.5))
        cpu.reg_write(UC_X86_REG_ESP,sp)
        cpu.emu_start(gen,STOP,count=400000)
        assert cpu.reg_read(UC_X86_REG_EIP)==STOP
        channels=[word(word(gen+off)) for off in (12,0x6c,0xcc)]
        gdt=stack+0xe000
        cpu.mem_write(gdt,struct.pack('<6Q',0,0xcf9b000000ffff,descriptor(0),*map(descriptor,channels)))
        cpu.reg_write(UC_X86_REG_GDTR,(0,gdt,47,0))
        for reg,sel in ((UC_X86_REG_FS,24),(UC_X86_REG_GS,32),(UC_X86_REG_ES,40)):
            cpu.reg_write(reg,sel)
        self.quant=word(writer+0x58)
        self.row,self.palette,self.pixel=stack+0x1000,stack+0x2000,stack+0x3000
        cpu.mem_write(word(writer+0x5e),struct.pack('<I',self.row))
        cpu.reg_write(UC_X86_REG_EDI,self.pixel)
        cpu.reg_write(UC_X86_REG_EBP,self.palette)
        self.writer=writer
        # The other span stores the mixed RGB565 value directly. Locate its
        # indexed/opaque split and terminal store in the same material routine.
        sig=image[writer-7:writer-2]
        assert sig==bytes.fromhex('25ff000000')
        candidates=[]
        for at in range(writer-4096,writer):
            if image[at:at+5]==sig and image[at+5]==0x74:
                end=at+7+image[at+6]
                if image[end-5:end]==bytes.fromhex('66890f5e5a') and image[at+7:at+12]==image[writer:writer+5]:
                    candidates.append((at,end))
        self.direct=candidates

    def check(self,payload):
        cpu=self.cpu
        cpu.mem_write(self.quant,payload[:65536])
        samples=struct.iter_unpack('<6I',payload[196608:])
        groups={}
        for row,index,colour,before,after,n in samples:
            cpu.mem_write(self.palette+2*index,struct.pack('<H',colour))
            cpu.mem_write(self.pixel,struct.pack('<H',before))
            cpu.reg_write(UC_X86_REG_EAX,index)
            if row<256:
                p=65536+512*row
                cpu.mem_write(self.row,payload[p:p+512])
                begin,end=self.writer-7,self.writer+0x6d
            else:
                assert len(self.direct)==1,self.direct
                begin,end=self.direct[0]
            cpu.emu_start(begin,end,count=75)
            assert cpu.reg_read(UC_X86_REG_EIP)==end
            result=struct.unpack('<H',cpu.mem_read(self.pixel,2))[0]
            assert result==after,(hex(begin),row,index,colour,before,after,result)
            label=('depth/' if row<256 else 'direct/')+('key' if index==0 else 'opaque' if index<240 else 'half')
            rec=groups.setdefault(label,[0,0])
            rec[0]+=1;rec[1]+=n
        return groups


def main():
    output=Path('build/verification/rally-f5/65k-glass.json')
    results={}
    with tempfile.TemporaryDirectory() as folder:
        tmp=Path(folder)
        measured=instrument(tmp)
        for edition,res in [('START65L','low'),('START65H','high')]:
            oracle=OriginalGlass(edition)
            for condition in range(3):
                for track in (3,6):
                    trace=tmp/'sample'
                    shot=tmp/'last.ppm'
                    hashes=[]
                    for binary in (measured,BUNDLE):
                        with tempfile.TemporaryDirectory() as home:
                            env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                                     OS_RALLY_RUN='320',OS_RALLY_RACE='1',OS_CAR='2',OS_COND=str(condition),RALLY_GLASS_SAMPLES=str(trace))
                            cmd=[binary,'-game','3','-data',DATA,'-home',home,'-res',res,'-colors','65k',
                                 f'build/dec/MAP{track}',str(track),'--shot',shot,'10','850','0']
                            subprocess.run(cmd,env=env,check=True,capture_output=True,timeout=90)
                            hashes.append(hashlib.sha256(shot.read_bytes()).hexdigest())
                    assert hashes[0]==hashes[1]
                    groups=oracle.check(trace.read_bytes())
                    results[f'{edition}/{track}/{condition}']=dict(groups=groups,frame=hashes[0])
                    print(edition,track,condition,groups,flush=True)
            all_groups=set().union(*(r['groups'] for k,r in results.items() if k.startswith(edition+'/')))
            # Only require the two visible material classes. The separate
            # 256-index oracle exercises index zero even when no visible
            # texel of these particular car faces uses it.
            assert {'depth/half','depth/opaque','direct/half','direct/opaque'}<=all_groups,all_groups
    output.write_text(json.dumps(results,indent=2)+'\n')

if __name__=='__main__':
    main()
