"""Match the name-keyboard release in the standalone to five unmodified DOS games."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from verify_rally_secondary_fades import PROFILES
from verify_rally_spring_reach import link_probes, source_copy


def generator_layout(image):
    constant=bytes.fromhex('6d4ec641')
    assert image.count(constant)==1
    entry=image.index(constant)-12
    getter=entry-6
    setter=entry+0x24
    assert image[getter]==0xb8 and image[getter+5:entry+2]==bytes.fromhex('c352e8')
    assert image[setter:setter+4]==bytes.fromhex('5289c2e8')
    seed=struct.unpack_from('<I',image,getter+1)[0]
    assert struct.unpack_from('<I',image,seed)[0]==1
    return entry,getter,setter,seed


def instrument(build,root):
    source_copy(root)
    source=Path('port/src/screamerrally/sr_menu_scene.c').read_text()
    at=' if(!tokens || !seed)return 0;'
    assert source.count(at)==1
    source=source.replace(at,at+'\n uint32_t first=*seed;')
    at=' for(int i=28;i<31;i++){tokens[i].target[0]=2000;'
    assert source.count(at)==1
    source=source.replace(at,''' FILE *audit=fopen(getenv("RALLY_RANDOM_AUDIT"),"ab");
 if(!audit)abort();
 fwrite(&first,4,1,audit);fwrite(seed,4,1,audit);
 for(int i=0;i<28;i++)fwrite(tokens[i].velocity,sizeof(float),3,audit);
 fclose(audit);
'''+at)
    test=root/'screamerrally/sr_menu_scene.c'
    test.write_text('#include <stdio.h>\n#include <stdlib.h>\n'+source)
    sparks=Path('port/src/screamerrally/sr_sim_sparks.c').read_text()
    hook=' *state=seed;'
    assert sparks.count(hook)==1
    sparks=sparks.replace(' for(int i=0;i<count;i++)',' uint32_t first=seed;\n for(int i=0;i<count;i++)').replace(hook,hook+'''
 const char *path=getenv("RALLY_SPARK_AUDIT");
 if(path){
  FILE *audit=fopen(path,"ab");if(!audit)abort();
  uint32_t words[]={first,count,seed};fwrite(words,sizeof words,1,audit);fclose(audit);
 }''')
    particle=root/'screamerrally/sr_sim_sparks.c'
    particle.write_text('#include <stdio.h>\n#include <stdlib.h>\n'+sparks)
    return link_probes(build.resolve(),root,{'screamerrally/sr_menu_scene':test,'screamerrally/sr_sim_sparks':particle})



def after_contact(root,observed,data,report,reference,exe,res,flags,backend):
    from rally_f0_page_routes import profiles
    from verify_rally_car import Original
    from unicorn.x86_const import UC_X86_REG_EAX
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(exe,exe)
    image=Path(profiles[name]['image']).read_bytes()
    generator,_,_,slot=generator_layout(image)
    dos=Original(image)
    home=root/(exe+'-'+backend+'-after-contact')
    home.mkdir()
    particles=home/'sparks.bin'
    letters=home/'letters.bin'
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',OS_ONETHREAD='1',
             OS_RALLY_FAST_RACE='1',OS_RALLY_ATTRACT_TRACE='1',OS_RALLY_MENU_SCRIPT='.'*650+'X'+'.'*15+'abcEQ',
             RALLY_SPARK_AUDIT=str(particles),RALLY_RANDOM_AUDIT=str(letters))
    subprocess.run([observed,'-game','3','-data',data.resolve(),'-home',home,'-res',res,
                    '-backend',backend,*flags],env=env,check=True,capture_output=True,timeout=120)
    events=list(struct.iter_unpack('<3I',particles.read_bytes()))
    assert events and any(count>0 for _,count,_ in events)
    for clock,count,reported in events:
        dos.u.mem_write(slot,struct.pack('<I',clock))
        for _ in range(6*count):dos.run(generator)
        assert dos.geti(slot)&0xffffffff==reported
    raw=letters.read_bytes()
    before,after=struct.unpack_from('<2I',raw)
    assert before==events[-1][2],(exe,events[-1],before)
    velocities=list(struct.iter_unpack('<3f',raw[8:]))
    assert len(velocities)==28
    for v,original in zip(velocities,reference['velocity'],strict=True):
        expected=[]
        for mod in (10000,15000,2000):
            dos.run(generator)
            expected.append(dos.u.reg_read(UC_X86_REG_EAX)%mod)
        if original[0]<0:expected[0]*=-1
        expected[2]*=-1
        assert tuple(expected)==v,(exe,v,expected)
    assert after==dos.geti(slot)&0xffffffff
    report.update(contact_events=len(events),contact_name_seed=before,contact_name_final=after,
                  matched_after_contact=3*len(velocities))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','build','data','reference','output'):
        parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--after-contact',action='store_true',help='continue the same stream from a collision in attract mode into name entry')
    opt=parser.parse_args()
    report={}
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        observed=instrument(opt.build,root)
        for exe,res,colour,backend in PROFILES:
            reference=json.loads((opt.reference/exe/'name-random.json').read_text())
            tag=f'{exe}-{backend}'
            audit=root/(tag+'.bin')
            for n,app in enumerate((opt.binary.resolve(),observed)):
                home=root/f'{tag}-{n}'
                home.mkdir()
                wav=home/'menu.wav'
                env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',
                         OS_ONETHREAD='1',OS_RALLY_MENU_SCRIPT='abcEQ',OS_SNDWAV=str(wav),RALLY_RANDOM_AUDIT=str(audit))
                flags=['-renderer','3dfx'] if colour=='3dfx' else ['-colors',colour]
                subprocess.run([app,'-game','3','-data',opt.data.resolve(),'-home',home,'-res',res,
                                '-backend',backend,*flags],env=env,check=True,capture_output=True,timeout=60)
                digest=hashlib.sha256(wav.read_bytes()).hexdigest()
                if n==0:release=digest
                else:assert digest==release
            packet=audit.read_bytes()
            assert len(packet)==8+28*12
            before,after=struct.unpack_from('<2I',packet)
            velocity=list(struct.iter_unpack('<3f',packet[8:]))
            assert (before,after)==(reference['release_seed'],reference['final_seed']),(tag,before,after,reference)
            assert [list(v) for v in velocity]==reference['velocity'],(tag,velocity,reference)
            report[tag]=dict(seed=before,final=after,matched_components=84,release_pcm=release)
            if opt.after_contact:after_contact(root,observed,opt.data,report[tag],reference,exe,res,flags,backend)
    opt.output.write_text(json.dumps(report,indent=2)+'\n')
    print(report)


if __name__=='__main__':
    main()
