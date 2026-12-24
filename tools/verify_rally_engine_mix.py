"""Replay in-game engine and listener state through each original engine sound dispatcher."""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_EDX, UC_X86_REG_ESI
from rally_f0_page_routes import decode, profiles
from verify_rally_car import Original
from verify_rally_dos_profile_routes import crypt
from verify_rally_spring_reach import link_probes, source_copy

PROFILES=[('rally','low','256','metal'),('STARTH','high','256','metal'),
          ('START65L','low','65k','metal'),('START65H','high','65k','metal'),
          ('rally-3dfx','high','3dfx','metal'),('rally-3dfx','high','3dfx','opengl')]


def instrument(build,root):
    source_copy(root)
    src=Path('port/src')
    # The quoted includes of copied translation units resolve in this directory.
    for name in ('main.c','screamerrally/sr_race_host.h','screamerrally/sr_race.h'):
        (root/name).write_bytes((src/name).read_bytes())
    sound=(src/'common/sound.c').read_text()+'''
void audit_engine(int handle){
 voice *v=voice_of(handle);
 if(!v || !g_rally_sb16)abort();
 printf(" %s %d %d %d\\n",v->s->name,(int)lround(v->step*22050),
        (int)lroundf(v->gain*32767.f),32768+(int)lroundf(v->pan*32768.f));
}
'''
    audio=(src/'screamerrally/sr_sound.h').read_text()
    anchor='  rally_audio_position(voice,rally_engine_sample[i],&rally_engine_distance[i],'
    assert audio.count(anchor)==1
    audio=audio.replace(anchor,'''  float previous=rally_engine_distance[i];
'''+anchor)
    end='50000,octaves);'
    assert audio.count(end)==1
    audio=audio.replace(end,end+'''
  printf("ENGINE %u %d %d %d %d %d %d %d %a %d %d %a %d %d %a %a %a",s->frames,s->mode,i,
         rally_entrant_model[i],rally_dos_word(rally_ui->last_settings+16+44*i),kind,
         eye->position[0],eye->position[2],eye->yaw,second->position[0],second->position[2],second->yaw,
         source[0],source[2],d->engine.rpm,d->tuning.spec.max_rpm,previous);
  audit_engine(voice);''')
    (root/'screamerrally/sr_sound.h').write_text('void audit_engine(int);\n'+audio)
    (root/'common/sound.c').write_text(sound)
    return link_probes(build.resolve(),root,{k:root/(k+'.c') for k in ('main','common/sound')})


class Engine:
    def __init__(self,name,bank):
        image=Path(profiles[name]['image']).read_bytes()
        assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
        mark=bytes.fromhex('8b86b006000083f80d7226760c83f8227213760583f82b750cc786f0')
        assert image.count(mark)==1
        self.delta=image.index(mark)-0x1c853
        ops={o.address-self.delta:o for o in decode.disasm(image[0x1c835+self.delta:0x1c972+self.delta],0x1c835+self.delta)}
        self.mode=ops[0x1c835].operands[0].mem.disp
        self.cams=ops[0x1c919].operands[1].mem.disp
        self.team=ops[0x1c8b7].operands[1].mem.disp
        self.model=ops[0x1c8ac].operands[1].mem.disp
        self.mixer=0x218000
        self.bank=bank
        self.dos=d=Original(image)
        d.i(ops[0x1c962].operands[1].mem.disp,self.mixer)
        d.i(self.mixer+0x6264,1)
        d.i(self.mixer+0xc,1)
        d.i(d.CAR+0x990,0x240000)
        for i in range(2):d.i(self.cams+4*i,0x250000+i*0x1000)
        def hook(opcode,callback):
            d.u.hook_add(UC_HOOK_CODE,callback,begin=opcode,end=opcode)
        def switched(u,at,size,ctx):
            self.sample=u.reg_read(UC_X86_REG_EDX)
        stop=ops[0x1c8c7].operands[0].imm
        start=ops[0x1c8f5].operands[0].imm
        d.u.mem_write(stop,b'\xc3')
        d.u.mem_write(start,b'\xc2\x08\x00')
        hook(start,switched)
        pos=ops[0x1c96d].operands[0].imm
        block=[]
        for o in decode.disasm(image[pos:pos+0x500],pos):
            if o.mnemonic=='call':block.append(o.operands[0].imm)
            if o.mnemonic=='ret':break
        lookup=block[0]
        def sample_id(u,at,size,ctx):
            u.reg_write(UC_X86_REG_EAX,self.sample)
        hook(lookup,sample_id)
        d.u.mem_write(lookup,b'\xc3')
        self.values=[]
        def record(u,at,size,ctx):
            self.values.append(u.reg_read(UC_X86_REG_EBX))
        for target in block[-3:]:
            hook(target,record)
            d.u.mem_write(target,b'\xc3')

    def check(self,fields):
        frame,mode,slot,model,team,kind,x,z=map(int,fields[:8])
        yaw=float.fromhex(fields[8])
        x2,z2=map(int,fields[9:11])
        yaw2=float.fromhex(fields[11])
        sx,sz=map(int,fields[12:14])
        rpm,maxrpm,previous=map(float.fromhex,fields[14:17])
        label=fields[17]
        rate,volume,pan=map(int,fields[18:])
        d=self.dos
        d.i(self.mode,mode)
        for i,(cx,cz,angle) in enumerate(((x,z,yaw),(x2,z2,yaw2))):
            a=0x250000+i*0x1000
            d.i(a+0x48,cx);d.i(a+0x50,cz);d.f(a+0x58,angle)
        d.i(0x240000,sx);d.i(0x240008,sz)
        d.i(self.team+44*slot,team);d.i(self.model+44*slot,model)
        d.i(d.CAR,slot);d.i(d.CAR+0x6b0,kind)
        d.i(d.CAR+0x74c,-1)  # exercise original sample selection on every row
        d.f(d.CAR+0xc7c,rpm);d.f(d.CAR+0x60,maxrpm)
        self.sample=-1
        sample=next(k for k,(n,_,_) in self.bank.items() if n==label)
        _,hz,gain=self.bank[sample]
        d.i(self.mixer+0x38,sample);d.i(self.mixer+0x50,hz);d.i(self.mixer+0xc4,gain)
        d.f(self.mixer+0x6064+4*slot,previous)
        self.values.clear()
        d.u.reg_write(UC_X86_REG_ESI,d.CAR)
        d.run(0x1c835+self.delta,0x1c972+self.delta)
        assert self.sample==sample,(frame,slot,self.sample,label)
        freq,packed,original_pan=self.values
        assert (rate,volume,pan)==(ctypes.c_int(freq).value,packed&65535,original_pan),(frame,slot,label,rate,volume,pan,self.values,previous)
        return slot,kind


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','build','choice','data','assets','output'):
        parser.add_argument('--'+key,type=Path,required=True)
    args=parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    bank={}
    for line in (args.assets/'SOUND/GAME.DTR').read_text().splitlines():
        if line.startswith('s'):
            name,id_,_,_,volume=line.split()[:5]
        if line.startswith('d'):
            bank[int(id_[1:],16)]=(name[1:-4],int(line.split()[0][1:]),int(volume[1:],16))
    report={}
    with tempfile.TemporaryDirectory() as work:
        root=Path(work)
        probe=instrument(args.build,root)
        media=root/'media';media.mkdir()
        for file in args.data.resolve().iterdir():
            if file.name.upper()!='CONFIG':(media/file.name).symlink_to(file)
        cfg=media/'CONFIG';cfg.mkdir()
        for file in (args.data.resolve()/'CONFIG').iterdir():
            if file.name.upper()!='CHOICE.DAT':(cfg/file.name).symlink_to(file)
        profile=bytearray(crypt(args.choice.read_bytes(),False))
        for off,val in ((0,0),(0x1c,3),(0x24,4),(0x44,0),(0x48,1),(0x50,0)):
            struct.pack_into('<I',profile,off,val)
        (cfg/'CHOICE.DAT').write_bytes(crypt(profile,True))
        for name,res,col,gpu in PROFILES:
            original=Engine(name,bank)
            for mode,keys in [('arcade','EEEE'),('battle','RRREEEEEEEEE')]:
                tag=f'{name}-{gpu}-{mode}'
                stats=[]
                for idx,binary in enumerate((probe,args.binary.resolve())):
                    home=root/(tag+str(idx));home.mkdir()
                    shot=home/'scene.ppm';wav=home/'mix.wav'
                    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',
                             OS_ONETHREAD='1',OS_RALLY_AUTOPILOT='1',OS_RALLY_FRAMES='120',OS_RALLY_MENU_SCRIPT=keys,
                             OS_SNDWAV=str(wav),OS_RALLY_RACE_CAPTURE=str(shot))
                    if mode=='battle':env['OS_RALLY_BATTLE_CAPTURE']=str(shot)
                    flags=['-renderer','3dfx'] if col=='3dfx' else ['-colors',col]
                    proc=subprocess.run([binary,'-game','3','-data',media,'-home',home,'-res',res,'-backend',gpu,*flags],
                                        env=env,capture_output=True,text=True,check=True,timeout=120)
                    assert 'Rally driving: track=6' in proc.stdout
                    hashes=[hashlib.sha256(p.read_bytes()).hexdigest() for p in (wav,shot)]
                    if idx:
                        assert hashes==control,(tag,hashes,control)
                        continue
                    control=hashes
                    for row in proc.stdout.splitlines():
                        if row.startswith('ENGINE '):stats.append(original.check(row.split()[1:]))
                assert {r[0] for r in stats}==set(range(6)) and len(stats)>=600
                report[tag]=dict(voices=len(stats),surfaces=sorted({r[1] for r in stats}),pcm=hashes[0],frame=hashes[1])
                print(tag,len(stats),flush=True)
                (args.output/'comparison.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
