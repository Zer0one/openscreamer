"""Compare live DOS road events and the wheel requests reaching a real standalone race mixer."""
import argparse
from collections import Counter
import ctypes
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

from verify_rally_race_sound import Cue, Road
from verify_rally_spring_reach import link_probes, source_copy

PROFILES = [('rally','low','256','metal'),('STARTH','high','256','metal'),
            ('START65L','low','65k','metal'),('START65H','high','65k','metal'),
            ('rally-3dfx','high','3dfx','metal'),('rally-3dfx','high','3dfx','opengl')]


def native_cue(root):
    path=root/'cue.c'
    path.write_text('#include "screamerrally/sr_sim_drive.h"\nrally_tyre_sound calc(float g,float w,float v,int r,int s){'
                    'rally_surface surface={.rolling_sound=r,.skid_sound=s};return rally_tyre_cue(g,w,v,&surface);}\n')
    lib=path.with_suffix('.dylib')
    subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',path,'-o',lib],check=True)
    cue=ctypes.CDLL(str(lib)).calc
    cue.argtypes=[ctypes.c_float]*3+[ctypes.c_int]*2
    cue.restype=Cue
    return cue


def instrument(build,root):
    source_copy(root)
    src=Path('port/src')
    for name in ('main.c','screamerrally/sr_race.h','screamerrally/sr_race_host.h'):
        (root/name).write_bytes((src/name).read_bytes())
    drive=(src/'screamerrally/sr_sim_drive.c').read_text()
    at=' frame->audio.tyre=rally_tyre_cue('
    assert drive.count(at)==1
    drive=drive.replace(at,''' printf("TYRE %a %a %a %d %d\\n",r.grip,r.suspension.grounded,b->speed,
        r.track.surface[r.contact[2].kind].rolling_sound,r.track.surface[r.contact[2].kind].skid_sound);
'''+at)
    (root/'screamerrally/sr_sim_drive.c').write_text('#include <stdio.h>\n'+drive)
    audio=(src/'screamerrally/sr_sound.h').read_text()
    at=' for(int i=0;i<roads;i++)rally_road_voice(i,s->surface_audio[i].tyre);'
    assert audio.count(at)==1
    audio=audio.replace(at,''' printf("TICK %u %d %u %d\\n",s->frames,s->count,s->audio_retry_mask,roads);
'''+at)
    at='  if(!cue.sample || (unsigned)cue.sample>=128)return;'
    assert audio.count(at)==1
    audio=audio.replace(at,'''  if(!cue.sample){printf("ROAD %d 0 0 - 0\\n",entrant);return;}
'''+at)
    at=' snd_volume(voice->handle,cue.volume/32767.f);'
    assert audio.count(at)==1
    audio=audio.replace(at,at+'''
 printf("ROAD %d %d %d ",entrant,voice->sample,cue.volume);
 audit_road(voice->handle);''')
    (root/'screamerrally/sr_sound.h').write_text('void audit_road(int);\n'+audio)
    sound=(src/'common/sound.c').read_text()+'''
void audit_road(int h){
    voice *v=voice_of(h);
    if(!v)abort();
    printf("%s %d\\n",v->s->name,(int)lroundf(v->gain*32767.f));
}
'''
    (root/'common/sound.c').write_text(sound)
    return link_probes(build.resolve(),root,{n:root/(n+'.c') for n in ('main','screamerrally/sr_sim_drive','common/sound')})


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','build','assets','data','reference','output'):
        parser.add_argument('--'+key,type=Path,required=True)
    args=parser.parse_args()
    bank={}
    for line in (args.assets/'SOUND/GAME.DTR').read_text().splitlines():
        if line.startswith('s'):
            sample,idx,*_=line.split()
            bank[int(idx[1:],16)]=sample[1:-4]
    report={'dos':{},'installed':{}}
    with tempfile.TemporaryDirectory() as work:
        root=Path(work)
        cue=native_cue(root)
        for file in sorted(args.reference.glob('*/driver.json')):
            data=json.loads(file.read_text())
            rows=data['road']
            for row in rows:
                v=cue(row['grip'],row['ground'],row['speed'],row['rolling'],row['skid'])
                assert (v.sample,v.volume)==(row['sample'],row['volume']),(file,row,v.sample,v.volume)
                assert row['slot']==7+(row['entrant'] if data['mode']&64 else 0)
            report['dos'][file.parent.name]=dict(updates=len(rows),max_speed=max(r['speed'] for r in rows),
                samples=dict(Counter(r['sample'] for r in rows)),entrants=sorted({r['entrant'] for r in rows}))
        assert report['dos'] and any(r['max_speed']>0 for r in report['dos'].values())
        probe=instrument(args.build,root)
        for name,res,col,gpu in PROFILES:
            original=Road(name)
            counts=Counter()
            checks={}
            for track in (3,7):
                flags=['-renderer','3dfx'] if col=='3dfx' else ['-colors',col]
                env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                         OS_RALLY_RACE='1',OS_RALLY_ENTRANTS='6',OS_RALLY_LAPS='3',OS_CAR='4',OS_COND='0',
                         OS_DIFF='0',OS_RALLY_RUN='1210',OS_SNDWAV=str(root/'sound.wav'))
                for attempt,app in enumerate((probe,args.binary.resolve())):
                    home=root/f'{name}-{gpu}-{track}-{attempt}';home.mkdir()
                    shot=home/'scene.ppm'
                    proc=subprocess.run([app,'-game','3','-data',args.data.resolve(),'-home',home,
                                         '-res',res,'-backend',gpu,*flags,f'build/dec/MAP{track}',str(track),
                                         '--shot',shot,'10','850','0'],env=env,capture_output=True,text=True,check=True)
                    hashes=[hashlib.sha256(path.read_bytes()).hexdigest() for path in (root/'sound.wav',shot)]
                    if attempt:
                        assert hashes==control
                        break
                    control=hashes
                    pending=[];selected=[]
                    for line in proc.stdout.splitlines():
                        fields=line.split()
                        if not fields:continue
                        if fields[0]=='TYRE':
                            pending.append(tuple(map(float.fromhex,fields[1:4]))+tuple(map(int,fields[4:])))
                        elif fields[0]=='TICK':
                            frame,count,mask,roads=map(int,fields[1:])
                            assert not selected and roads==1 and len(pending)==count+mask.bit_count(),(frame,pending,selected)
                            selected=[pending[0]]
                            if mask&1:selected.append(pending[count])
                            pending=[]
                        elif fields[0]=='ROAD':
                            entrant,sample,gain=map(int,fields[1:4])
                            assert entrant==0
                            inputs=selected.pop(0)
                            if inputs not in checks:checks[inputs]=original.request(*inputs,1,entrant)
                            events=checks[inputs]
                            if sample:
                                assert events==[(0x19a25,7,sample),(0x19a35,gain,7)]
                                assert fields[4]==bank[sample] and int(fields[5])==gain
                            else:assert len(events)==1 and events[0][0]==0x19b11
                            counts[sample]+=1
                    assert not pending and not selected
            assert len(counts)>1 and sum(counts.values())>=2420
            report['installed'][f'{name}-{gpu}']=dict(requests=sum(counts.values()),samples=dict(counts))
            print(name,gpu,dict(counts),flush=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
