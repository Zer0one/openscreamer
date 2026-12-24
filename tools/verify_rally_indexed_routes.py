"""Replay SR indexed pixels captured from real race draws through the DOS span dispatch."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDI, UC_X86_REG_FS, UC_X86_REG_GDTR
from rally_f0_page_routes import decode, profiles, read, stack
from rally_f0_replays import Original
from verify_rally_indexed_208 import dispatch_probe
from verify_rally_spring_reach import link_probe
from verify_rally_visibility import descriptor

BUILD = Path('build/macos-arm64').resolve()
DATA = Path('build/assessment/series/rally-cd').resolve()
BUNDLE = Path('/Users/andrea/Retro/Apps/OpenScreamer/OpenScreamer.app/Contents/MacOS/openscreamer')
EVIDENCE = Path('build/verification/rally-f5/indexed-races.json')


def instrument(tmp):
    source = Path('port/src/main.c').read_text()
    site = 'fb[pi] = rally_indexed_208(idx, (uint8_t)fb[pi], key_zero_208, g_smg);'
    assert source.count(site) == 1
    probe = tmp/'indexed.c'
    prelude = r'''
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
struct witness {uint32_t phase,src,dst,key,out;};
static struct witness samples[4][2][3][8];
static uint32_t counts[4][2][3][8];
static unsigned char palette_rows[112*256];
static int captured_table;
static void sample_span(uint32_t phase,int depth,int src,int dst,int key,int out,const void *table){
    if(!captured_table){memcpy(palette_rows,table,sizeof palette_rows);captured_table=1;}
    int f=phase>>17&3, kind=src==0?0:src<112?1:2, bucket=(src^dst)&7;
    if(!counts[f][depth][kind][bucket]++)
        samples[f][depth][kind][bucket]=(struct witness){phase,src,dst,key,out};
}
__attribute__((destructor)) static void save_span_samples(void){
    const char *path=getenv("RALLY_SPAN_SAMPLE");
    if(!path)return;
    FILE *f=fopen(path,"wb");
    if(!f || fwrite(palette_rows,sizeof palette_rows,1,f)!=1)abort();
    for(int flag=0;flag<4;flag++)for(int depth=0;depth<2;depth++)
        for(int kind=0;kind<3;kind++)for(int b=0;b<8;b++){
            uint32_t n=counts[flag][depth][kind][b];
            if(!n)continue;
            uint32_t d=depth;
            if(fwrite(&d,4,1,f)!=1 || fwrite(&n,4,1,f)!=1 ||
               fwrite(&samples[flag][depth][kind][b],sizeof(struct witness),1,f)!=1)abort();
        }
    if(fclose(f))abort();
}
'''
    probe.write_text(prelude+source.replace(site,'uint8_t under = (uint8_t)fb[pi];\n                '+site+
        '\n                sample_span(j->tex_phase,fade!=NULL,idx,under,key_zero_208,fb[pi],g_smg);'))
    return link_probe(BUILD,tmp,'main',probe)


class Spans:
    def __init__(self,edition):
        image=Path(profiles[edition]['image']).read_bytes()
        assert hashlib.sha256(image).hexdigest()==profiles[edition]['image_sha256']
        self.machine=uc=Original.from_image(image,{}).machine
        self.table,self.pixel=stack+0x1000,stack+0xd000
        gdt=stack+0xe000
        uc.mem_write(gdt,struct.pack('<4Q',0,0xcf9b000000ffff,descriptor(0),descriptor(self.table)))
        uc.reg_write(UC_X86_REG_GDTR,(0,gdt,31,0))
        uc.reg_write(UC_X86_REG_FS,24)
        start=int(read('original-render-tables')['profiles'][edition]['consecutive_fixup_slots'][52]['initial_target'],16)
        self.pick=dispatch_probe(image,start,uc)
        self.writers=[]
        for key in ('normal','keyed'):
            begin=int(read('indexed-208')['originals'][edition][key]['at'],16)
            ops=decode.disasm(image[begin:begin+45],begin)
            store=next(op for op in ops if op.op_str=='byte ptr [edi], al')
            self.writers.append((begin,store.address+store.size))

    def compare(self,raw):
        self.machine.mem_write(self.table,raw[:112*256])
        stats={}
        for depth,n,phase,src,dst,key,out in struct.iter_unpack('<7I',raw[112*256:]):
            actual=self.pick(phase,depth)
            assert actual==key,(phase,depth,key,actual)
            begin,end=self.writers[actual]
            self.machine.reg_write(UC_X86_REG_EAX,src<<8)
            self.machine.reg_write(UC_X86_REG_EDI,self.pixel)
            self.machine.mem_write(self.pixel,bytes([dst]))
            self.machine.emu_start(begin,end,count=12)
            assert self.machine.mem_read(self.pixel,1)[0]==out,(phase,src,dst,out)
            tag=f'{phase>>17&3}/{depth}/{key}/'+('zero' if not src else 'shade' if src<112 else 'direct')
            stats[tag]=stats.get(tag,0)+n
        return stats


def main():
    rows={}
    with tempfile.TemporaryDirectory() as folder:
        tmp=Path(folder)
        measured=instrument(tmp)
        for name,res in [('rally','low'),('STARTH','high')]:
            oracle=Spans(name)
            for track in range(1,8):
                cases=[(0,220),(0,1550),(1,310)]
                if track==6:
                    # MAP6 has mixed surface-11 contacts. Only the alternate
                    # vehicle bank contains material 208 on the cars.
                    cases.extend((1,n) for n in (595,650,775,897,1000,1150,3596))
                for condition,steps in cases:
                    key=f'{name}/{track}/{condition}/{steps}'
                    shot,trace=tmp/'race.ppm',tmp/'samples.bin'
                    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
                             OS_RALLY_RUN=str(steps),OS_RALLY_RACE='1',OS_ONETHREAD='1',
                             RALLY_SPAN_SAMPLE=str(trace),OS_COND=str(condition))
                    hashes=[set(),set()]
                    # The best-lap caption blinks on the host clock: accept the
                    # picture both programs give within a few runs.
                    for _ in range(6):
                        for found,binary in zip(hashes,(BUNDLE,measured)):
                            with tempfile.TemporaryDirectory() as home:
                                command=[binary,'-game','3','-data',DATA,'-home',home,'-res',res,'-colors','256',
                                         f'build/dec/MAP{track}',str(track),'--shot',shot,'10','850','0']
                                proc=subprocess.run(command,env=env,capture_output=True,timeout=80)
                                assert proc.returncode==0,(key,proc.stderr[-600:])
                                found.add(hashlib.sha256(shot.read_bytes()).hexdigest())
                        same=hashes[0]&hashes[1]
                        if same:break
                    assert same,(key,hashes)
                    classes=oracle.compare(trace.read_bytes())
                    rows[key]=dict(classes=classes,frame_sha256=min(same))
                    print(key,sum(classes.values()),flush=True)
    for name in ('rally','STARTH'):
        tags={s for k,v in rows.items() if k.startswith(name+'/') for s in v['classes']}
        assert {'0/0/0/zero','0/1/1/zero','0/0/0/shade','0/1/1/shade','1/1/1/zero','1/1/1/shade'}<=tags,tags
    EVIDENCE.parent.mkdir(parents=True,exist_ok=True)
    EVIDENCE.write_text(json.dumps(rows,indent=2)+'\n')


if __name__=='__main__':
    main()
