"""Measure active tyre smoke slots for two drivers through camera changes in a ranked replay."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

from verify_rally_fog_sequence import fixtures, MENU, replay_media
from verify_rally_spring_reach import link_probes, source_copy

PROFILES = [('low','256','metal'),('high','256','metal'),('low','65k','metal'),
            ('high','65k','metal'),('high','3dfx','metal'),('high','3dfx','opengl')]


def clock_table(reference):
    # Index counts completed controls. A physics call consuming record N
    # sees the incremented index N+1, the presentation afterwards sees N+1 too.
    rows = {}
    wheel_ticks = {}
    with reference.with_name('events.csv').open() as stream:
        for kind,index,car,wheel,word in csv.reader(stream):
            frame, driver, wheel, word = map(int,(index,car,wheel,word))
            if driver >= 6 or frame >= 144:
                continue
            data = rows.setdefault((frame,driver),[0,0,0])
            if kind=='pose':
                data[:2] = [1,word]
            else:
                assert kind=='wheel'
                wheel_ticks[frame,driver,wheel] = word
                data[2] = word
    ticks_split = sum((tick&126)!=(wheel_ticks.get((frame,car,1),tick)&126)
                      for (frame,car,wheel),tick in wheel_ticks.items() if wheel==0)
    assert ticks_split==0, 'This capture has separate random timer bits at the two wheels'
    return rows


def probe(build, root, reference):
    source_copy(root)
    src = Path('port/src')
    host = (src/'screamerrally/sr_race_host.h').read_text()
    rows = clock_table(reference)
    initializer = ',\n'.join('[%d][%d]={%d,%du,%du}'%(frame,car,*values)
                             for (frame,car),values in rows.items())
    clocks = 'static const struct {int draw;uint32_t fraction,ticks;} original_clock[144][6]={'+initializer+'};\n'
    host = clocks+host
    before = '   car->effect_ticks=effect_ticks;'
    assert host.count(before)==1
    host = host.replace(before,before+'''
   if(getenv("RALLY_REFERENCE_EVENTS") && rally_race_session.frames+1<144){
    unsigned n=rally_race_session.frames;
    if(original_clock[n][i].draw){
     float fraction;memcpy(&fraction,&original_clock[n][i].fraction,4);
     rally_drive_publish_pose(car,fraction);
    }
    car->effect_ticks=original_clock[n+1][i].ticks;
   }''')
    marker = '  if(ok)rally_ui_record_controls'
    assert host.count(marker)==1
    host = host.replace(marker,'''  if(ok && rally_race_session.frames>=75 && rally_ui && rally_ui->replaying){
   for(int car=0;car<2;car++){
    const rally_drive *d=rally_race_session.car+car;
    printf("SMOKE CAR %u %d %d %d %d %d %d %d\\n",rally_race_session.frames,car,chase->view,
           chase->trackside.followed,d->smoke_carried,d->body.position[0],d->body.position[1],d->body.position[2]);
    for(int i=0;i<16;i++){
     const rally_smoke_puff *p=&d->smoke.puff[i];
     if(p->active)printf("SMOKE SLOT %d %d %d %d %d %d %d %d\\n",i,p->phase,p->stored[0],p->stored[1],
                        p->stored[2],p->position[0],p->position[1],p->position[2]);
    }
   }
  }
'''+marker)
    (root/'screamerrally/sr_race_host.h').write_text(host)
    (root/'main.c').write_bytes((src/'main.c').read_bytes())
    viewer=(src/'screamerrally/sr_race.h').read_text()
    marker='for(int i=0;i<rally_race_session.count;i++)rally_drive_publish_pose'
    assert viewer.count(marker)==1
    (root/'screamerrally/sr_race.h').write_text(viewer.replace(marker,'if(!getenv("RALLY_REFERENCE_EVENTS"))'+marker))
    return link_probes(build.resolve(),root,{'main':root/'main.c'})


def collect(stdout):
    samples = {}
    for line in stdout.splitlines():
        if line.startswith('SMOKE CAR '):
            frame,car,view,followed,carried,*body = map(int,line.split()[2:])
            slots = {}
            samples[frame,car] = dict(view=view,followed=followed,carried=carried,body=body,slots=slots)
        elif line.startswith('SMOKE SLOT '):
            slot,phase,*points = map(int,line.split()[2:])
            slots[slot] = dict(phase=phase,stored=points[:3],position=points[3:])
    return samples


def verify(args, root):
    measured = probe(args.build,root,args.reference)
    choice, files = fixtures(root,args.choice,args.recording,(0,),records=144)
    media = replay_media(root,args.data,choice,files)
    dos = json.loads(args.reference.read_bytes())
    # DOS fetch N publishes the camera for update N+1. The stored particles
    # at fetch N still belong to the update that just finished.
    keys = list('.'*144)
    keys[0] = '4'
    for before, after in zip(dos,dos[1:]):
        if before['view']!=after['view']:
            keys[after['frame']] = {1:'9',2:'1',3:'4',4:'2',6:'3'}[after['view']]
        if before['followed']!=after['followed']:
            keys[after['frame']] = 'T'
    report = {}
    profiles = [p for p in PROFILES if args.profiles=='all' or
                (p[1]=='3dfx')==(args.profiles=='3dfx')]
    for res,colors,backend in profiles:
        name = f'{res}-{colors}-{backend}'
        out = args.output/name
        out.mkdir(parents=True,exist_ok=True)
        env = dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',OS_ONETHREAD='1')
        flags = ['-renderer','3dfx'] if colors=='3dfx' else ['-colors',colors]
        for binary, tag in ((measured,'measured'),(args.binary.resolve(),'release'),(measured,'synchronized')):
            if tag=='synchronized':
                env['RALLY_REFERENCE_EVENTS']='1'
            home = root/(name+'-'+tag)
            home.mkdir()
            cmd = [binary,'-game','3','-data',media,'-home',home,'-res',res,'-backend',backend,*flags]
            subprocess.run(cmd,env=dict(env,OS_RALLY_MENU_SCRIPT=MENU+'XQ'),capture_output=True,check=True)
            pic = home/'race.ppm'
            run = subprocess.run(cmd,env=dict(env,OS_RALLY_RACE_KEYS=''.join(keys),OS_RALLY_MENU_SCRIPT=MENU+'RRRREQ',
                                 OS_RALLY_NAME_TRACE='1',OS_RALLY_RACE_CAPTURE=str(pic),OS_RALLY_FRAMES='129'),
                                 check=True,capture_output=True,text=True,timeout=140)
            (out/(tag+'.log')).write_text(run.stdout+run.stderr)
            frame_hash = hashlib.sha256(pic.read_bytes()).hexdigest()
            if tag=='measured':
                native = collect(run.stdout)
                measured_hash = frame_hash
            elif tag=='release':
                assert frame_hash==measured_hash
            else:
                synchronized=collect(run.stdout)
        counts = dict(cars=0,bodies=0,cameras=0,slot_sets=0,phases=0,positions=0,active=0,aligned_stored=0,aligned_positions=0)
        for seq, sample in enumerate(dos):
            camera = dos[max(0,seq-1)]
            for car in sample['cars']:
                row = native[sample['frame'],car['car']]
                counts['cars'] += 1
                counts['cameras'] += (row['view'],row['followed'])==(camera['view'],camera['followed'])
                counts['bodies'] += row['body']==car['body']
                slots = {p['slot']:p for p in car['puffs']}
                counts['slot_sets'] += row['slots'].keys()==slots.keys()
                for index, p in slots.items():
                    counts['active'] += 1
                    if index in row['slots']:
                        n = row['slots'][index]
                        counts['phases'] += n['phase']==p['phase']
                        counts['positions'] += n['position']==p['position']
                    aligned = synchronized[sample['frame'],car['car']]['slots'].get(index)
                    if aligned:
                        counts['aligned_stored'] += aligned['stored']==p['stored']
                        counts['aligned_positions'] += aligned['position']==p['position']
        report[name] = dict(**counts,release_frame_sha256=measured_hash)
        print(name,counts,flush=True)
    (args.output/'comparison.json').write_text(json.dumps(report,indent=2)+'\n')
    assert all(r['bodies']==r['cars'] and r['cameras']==r['cars'] and r['slot_sets']==r['cars']
               and r['phases']==r['aligned_stored']==r['aligned_positions']==r['active'] and r['active'] for r in report.values()),report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--profiles',choices=('all','software','3dfx'),default='all')
    for opt in ('data','choice','recording','build','binary','reference','output'):
        parser.add_argument('--'+opt,type=Path,required=True)
    with tempfile.TemporaryDirectory() as tmp:
        verify(parser.parse_args(),Path(tmp))
