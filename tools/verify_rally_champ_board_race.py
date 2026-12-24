"""Compare live and recalled Championship draw calls to the original with the same finishers."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

from compare_rally_ranked_driver import ROSTER
from verify_rally_champ_board import verify
from verify_rally_solo_finish import entries
from verify_rally_spring_reach import link_probe, source_copy

# Capture only commands issued by the results page, forwarding each call to
# the real renderer. Normalize button anchors to the centre expected by DOS.
PROBE = r'''
static FILE *board_log;
static void board_begin(int saved,int circuit,int replay,int choice,unsigned ticks){
    if(!board_log)board_log=fopen(getenv("RALLY_BOARD_LOG"),"a");
    if(!board_log)abort();
    fprintf(board_log,"F %d %d %d %d %u\n",saved,circuit,replay,choice,ticks&32);
    for(int i=0;i<rally_race_session.count;i++){
        const unsigned char *row=rally_ui->last_settings+16+44*i;
        fprintf(board_log,"R %u %u %.3s\n",rally_dos_word(row),rally_dos_word(row+4),row+8);
        fprintf(board_log,"S %d %d %a\n",rally_race_session.place[i],
                rally_race_session.timing[i].laps>=rally_race_session.rules.target_laps,(double)rally_race_session.timing[i].race_time);
    }
}
static void board_sprite(int y,int id){
    fprintf(board_log,"D 0 %d %d 0 0 0 \n",id,y);
    s2_sprite_centred(y,id);
}
static void board_panel(int x,int y,int w,int h){
    fprintf(board_log,"D 1 %d %d %d %d 0 \n",x*g_s,y*g_s,w*g_s,h*g_s);
    rally_hud_shade(x,y,w,h);
}
static void board_text(int x,int y,const char *s,int font,int colour,int gap){
    int anchor=x+(y==184?(s2_text_wide(s,font,gap)+1)/2:0);
    fprintf(board_log,"D 2 %d %d %d %d 0 %s\n",anchor,y,font,colour,s);
    s2_text(x,y,s,font,colour,gap);
}
static void board_emblem(int x,int y,int id){
    fprintf(board_log,"D 3 %d %d %d 0 0 \n",x,y,id);
    hud_sprite_draw(x,y,id);
}
'''


def instrument(build, tmp):
    source_copy(tmp)
    src=Path('port/src')
    for name in ('main.c','screamerrally/sr_race.h','screamerrally/sr_draw_effects.h'):
        shutil.copyfile(src/name,tmp/name)
    prefix,body=(src/'screamerrally/sr_hud_scores.h').read_text().split('static void rally_champ_score_board(')
    for normal,wrapped in [('s2_sprite_centred','board_sprite'),('rally_hud_shade','board_panel'),
                           ('s2_text','board_text'),('hud_sprite_draw','board_emblem')]:
        body=body.replace(normal+'(',wrapped+'(')
    body=body.replace('    static const int points','    board_begin(saved,circuit,replay,choice,ticks);\n    static const int points')
    (tmp/'screamerrally/sr_hud_scores.h').write_text(prefix+PROBE+'\nstatic void rally_champ_score_board('+body)
    return link_probe(build,tmp,'main',tmp/'main.c')


def read_frames(path):
    frames=[]
    for line in path.read_bytes().decode('latin1').split('\n'):
        if line.startswith('F '):
            saved,circuit,replay,choice,ticks=map(int,line[2:].split())
            frames.append(dict(saved=saved,circuit=circuit,replay=replay,choice=choice,ticks=ticks,state=[],roster=[],draw=[]))
        elif line.startswith('S '):
            rank,done,time=line[2:].split()
            frames[-1]['state'].append((int(rank),int(done),float.fromhex(time)))
        elif line.startswith('R '):
            team,model,driver=line[2:].split(' ',2)
            frames[-1]['roster'].append((int(team),int(model),driver))
        elif line.startswith('D '):
            *args,string=line[2:].split(' ',6)
            frames[-1]['draw'].append([*map(int,args),string])
    return frames


def dos_finishes(field):
    raw=field.read_bytes()
    stride=6*ROSTER.size
    assert len(raw)%stride==0
    times={}
    for offset in range(0,len(raw),stride):
        for i in range(6):
            state=ROSTER.unpack_from(raw,offset+i*ROSTER.size)
            if state[5]&1:
                times.setdefault(i,state[7])
    assert len(times)==6
    order=sorted(times,key=times.get)
    return [(order.index(i)+1,1,times[i]) for i in range(6)]


def trial(args,binary,tmp,profile,flags):
    home=tmp/profile
    home.mkdir()
    trace=home/'board.log'
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_RALLY_FAST_RACE='1',
             OS_NOINTRO='1',OS_ONETHREAD='1',OS_RALLY_NAME_TRACE='1',RALLY_BOARD_LOG=str(trace))
    if args.controls:
        env['OS_RALLY_REPLAY']=str(args.controls.resolve())
    env['OS_RALLY_MENU_SCRIPT']=args.menu+'.'*args.wait+'E...REQ'
    proc=subprocess.run([binary,'-game','3','-data',args.data.resolve(),'-home',home,*flags],
                        env=env,capture_output=True,timeout=150)
    assert proc.returncode==0 and b'Rally Championship result: exit_flags=3' in proc.stdout,proc.stdout[-2500:]
    assert b'Rally replay: verified=1' in proc.stdout,proc.stdout[-2500:]
    frames=read_frames(trace)
    assert {f['saved'] for f in frames}=={0,1},([f['saved'] for f in frames],proc.stdout[-2500:])
    if args.reference:
        [recording]=home.glob('openscreamer.rally.replays/*/*.RPL')
        raw=recording.read_bytes()
        metadata=json.loads((args.reference/'result.json').read_text())
        assert hashlib.sha256(raw).hexdigest()==metadata['sha256']
        expected=dos_finishes(args.reference/'field.dat')
    else:
        expected=None
    roster=frames[0]['roster']
    if args.reference:
        for i,(team,model,name) in enumerate(roster):
            assert struct.unpack_from('<II4s',raw,360+44*i)==(team,model,name.encode().ljust(4,b'\0'))
    for frame in frames:
        if not frame['saved']:
            state=frame['state']
            if expected is not None:
                assert state==expected,(state,expected)
        frame['drivers']=[(rank,done,team,model,name,time)
                          for (rank,done,time),(team,model,name) in zip(state,roster,strict=True)]
    return frames


def main(args):
    labels=[s for s in args.text.read_bytes().splitlines() if not s.startswith(b'*')]
    report={}
    with tempfile.TemporaryDirectory() as folder:
        tmp=Path(folder)
        binary=instrument(args.build.resolve(),tmp)
        profiles=[('low','256','metal','rally'),('high','256','metal','STARTH'),
                  ('low','65k','metal','START65L'),('high','65k','metal','START65H'),
                  ('high','3dfx','metal','rally-3dfx'),('high','3dfx','opengl','rally-3dfx')]
        for res,color,backend,name in profiles:
            key=f'{res}-{color}-{backend}'
            flags=['-res',res,'-backend',backend,'-renderer' if color=='3dfx' else '-colors',color]
            frames=trial(args,binary,tmp,key,flags)
            count=verify(name,entries[name][1],None,frames,{i:labels[i] for i in (13,17,18)})
            report[key]=dict(frames=count,commands=sum(len(f['draw']) for f in frames),
                             live_finishers=sorted({sum(r[1] for r in f['drivers']) for f in frames if not f['saved']}),
                             restored=next(f['drivers'] for f in frames if f['saved']))
            print(key,report[key]['live_finishers'],count,flush=True)
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('build','data','text','output'):
        p.add_argument('--'+key,type=Path,required=True)
    p.add_argument('--wait',type=int,default=3,help='Frames to remain on the live results page before replay')
    p.add_argument('--controls',type=Path)
    p.add_argument('--reference',type=Path,help='Full DOS replay capture of this exact live race')
    p.add_argument('--menu',required=True,help='Original menu inputs up to the race start')
    main(p.parse_args())
