"""Compare the Rally game and SOS driver voice allocator, including a stop with the bank full."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP
from rally_f0_page_routes import directory, profiles, read
from rally_f0_replays import Original, STOP, u32
from verify_rally_spring_reach import link_probes


def check(name, meta):
    blob=Path(meta['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest()==meta['image_sha256']
    ops={f['entry']:f['instructions'] for f in read(f'callback-closure/{name}-facts')['functions']}
    entry='0xa8b64' if name=='rally' else read(f'callback-closure/rally--{name}-bodies')['matches']['0xa8b64']['target']
    children=[int(i['text'].split()[1],16) for i in ops[entry] if i['text'].startswith('CALL ')]
    lookup,stop,play,hz,volume=children
    table=int(next(i['text'] for i in ops[hex(play)] if '[EAX + 0x' in i['text']).split('0x')[1][:-1],16)
    game=Original.from_image(blob,{})
    uc=game.machine
    arena=0x900000
    bank=arena+0x10000
    driver=arena+0x20000
    uc.mem_map(arena,0x30000)
    uc.mem_write(table,u32(driver))
    uc.mem_write(driver+0x58,u32(bank))
    uc.mem_write(driver+0x14,u32(32))
    uc.mem_write(arena+0x6264,u32(1))
    uc.mem_write(arena+0xc,u32(2))
    def word(address):
        return struct.unpack('<I',uc.mem_read(address,4))[0]
    def request(slot, sample=9, pitch=0, gain=0, restart=0):
        sp=0x408000
        uc.mem_write(sp,struct.pack('<III',STOP,gain,restart))
        for reg,value in ((UC_X86_REG_ESP,sp),(UC_X86_REG_EAX,arena),(UC_X86_REG_EDX,sample),
                          (UC_X86_REG_EBX,slot),(UC_X86_REG_ECX,pitch)):
            uc.reg_write(reg,value)
        uc.emu_start(int(entry,16),STOP,count=100000)
        assert uc.reg_read(UC_X86_REG_EIP)==STOP and uc.reg_read(UC_X86_REG_ESP)==sp+12
        return word(arena+0x6164+slot*4)
    for i in range(32):
        uc.mem_write(arena+0x6164+i*4,u32(0xffffffff))
    for index,sample in enumerate((7,9)):
        uc.mem_write(arena+0x38+240*index,u32(sample))
    for guard in (0x6264,0x63b4):
        uc.mem_write(arena+guard,u32(int(guard!=0x6264)))
        assert request(0)==0xffffffff and word(driver+0x30)==0
        uc.mem_write(arena+guard,u32(int(guard==0x6264)))
    for i in range(32):
        # Restart a different sample on logical slot 0. Both physical voices remain.
        slot=0 if i<=1 else i
        sample=7 if i==0 else 9
        gain=(0,1,7000,32767)[i%4]
        assert request(slot,sample,8000+i,gain,int(i==1))==i
        assert word(bank+240*i+0x1c)==sample and word(bank+240*i+0x34)==8000+i
        assert word(bank+240*i+0x2c)==(gain if gain>1 else 0)*0x10001
        assert word(arena+0x6064+slot*4)==0xbf800000
    assert request(0,9,restart=1)==0xffffffff
    assert uc.mem_read(bank+240+0x21,1)[0]&0xc0==0xc0
    assert uc.mem_read(bank+0x21,1)[0]&0xc0==0x80
    assert request(0)==0xffffffff
    return dict(image_sha256=meta['image_sha256'],game=entry,lookup=hex(lookup),stop=hex(stop),play=hex(play),
                frequency=hex(hz),gain=hex(volume),allocated=32,full_rejections=2,guards=2)


NATIVE = r'''
#include "common/sound.h"
#include <assert.h>
int main(int argc,char **argv){
    if(argc!=2 || snd_init_rally(argv[1])<0 || !snd_open())return 1;
    int sample=snd_add("M_PORSCH",1,-1,0,0),handles[32];
    for(int i=0;i<32;i++){handles[i]=snd_play(sample);assert(handles[i]>=0);}
    for(int i=0;i<32;i+=2)snd_stop(handles[i]);
    assert(snd_play(sample)==-1);
    snd_render(.05f);
    for(int i=0;i<32;i++){
        assert(!!snd_playing(handles[i])==i%2);
        if(i%2==0)assert(snd_play(sample)>=0);
    }
    assert(snd_play(sample)==-1);
    snd_close();
    return 0;
}
'''


if __name__=='__main__':
    report={name:check(name,meta) for name,meta in profiles.items()}
    captured=read('sb16-stop/driver')['stop_voice']
    assert captured['active_before']==captured['active_pending'] and captured['handle'] not in captured['active_after']
    with tempfile.TemporaryDirectory() as work:
        root=Path(work)
        source=root/'slots.c'
        # The release build disables assertions. Keep fixture checks active.
        source.write_text('#define main standalone_main\n#include "main.c"\n#undef main\n#undef NDEBUG\n'+NATIVE)
        probe=link_probes(Path('build/macos-arm64').resolve(),root,{'main':source})
        subprocess.run([probe,Path('build/assessment/series/rally-dec/SOUND').resolve()],
                       env=dict(os.environ,OS_SNDWAV=str(root/'mix.wav')),check=True)
    (directory/'sb16-voice-slots.json').write_text(json.dumps(report,indent=2)+'\n')
    print({name:r['allocated'] for name,r in report.items()})
