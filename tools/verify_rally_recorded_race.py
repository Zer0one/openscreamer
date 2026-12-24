"""Drive a complete local ranked race with digital inputs and reopen its DOS recording after restart."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from verify_rally_dos_profile_routes import MENU, crypt, rows
from verify_rally_ranked_replay import original_file


def race_profile(raw, team=0, fifth=False, championship=False, custom=False):
    choice=bytearray(crypt(raw,False))
    for offset,value in [(0,team),(0xc4+392*team,0),(0xc8+392*team,int(fifth)),
                         (0x1c,0),(0x40,0),(0x44,2 if fifth else 1),(12,0),(0x50,0),
                         (0x58,0),(0x5c,int(championship)),(0x60,0),(0x64,0)]:
        struct.pack_into('<I',choice,offset,value)
    if custom:
        struct.pack_into('<6i',choice,0xcc+392*team,1,3,1,4,0,1)
    return crypt(choice,True)


def run(binary,media,home,flags,script,trace,controls=None,utility=False):
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
             OS_NOINTRO='1',OS_RALLY_NAME_TRACE='1',OS_RALLY_FAST_RACE='1',
             OS_RALLY_MENU_SCRIPT=script,OS_RALLY_SESSION_TRACE=str(trace))
    if controls is not None:
        env['OS_RALLY_REPLAY']=str(controls)
    if utility:
        env['OS_RALLY_UTILITY_FIXTURE']='1'
    proc=subprocess.run([binary,'-game','3','-home',home,'-data',media,*flags],
                        env=env,capture_output=True,text=True,timeout=120)
    assert proc.returncode==0,proc.stderr[-1200:]+proc.stdout[-1200:]
    return proc.stdout


def main(args):
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        media=root/'media'
        media.mkdir()
        for child in args.data.resolve().iterdir():
            if child.name.upper() not in ('CONFIG','REPLAYS'):
                (media/child.name).symlink_to(child)
        cfg=media/'CONFIG'
        cfg.mkdir()
        for child in (args.data/'CONFIG').resolve().iterdir():
            if child.name.upper()!='CHOICE.DAT':
                (cfg/child.name).symlink_to(child)
        profile=race_profile(args.choice.read_bytes(),args.team,args.fifth,args.championship,args.custom)
        category=0 if args.championship else 1
        race_keys=('DEEEEDEEQ' if args.custom else 'DEEEEEQ') if args.championship else 'EEEERREQ'
        basename=f'REP0{category}2B.RPL'
        (cfg/'CHOICE.DAT').write_bytes(profile)
        routes={}
        raw=None
        digital=args.controls.resolve()
        for res,col,backend in [(r,c,'metal') for c in ('256','65k') for r in ('low','high')]+[('high','3dfx',b) for b in ('metal','opengl')]:
            home=root/f'{res}-{col}-{backend}';home.mkdir()
            flags=['-res',res,'-backend',backend,*(['-renderer',col] if col=='3dfx' else ['-colors',col])]
            race=run(args.binary,media,home,flags,race_keys,root/'live.csv',digital)
            [saved]=home.glob('openscreamer.rally.replays/*/*.RPL')
            raw=saved.read_bytes()
            count,pilot=struct.unpack_from('<II',raw)
            assert saved.name==basename and pilot==0 and len(raw)==724+count*32
            assert all(struct.unpack_from('<i', raw, 344+16+44*i)[0]==0 for i in range(6))
            assert (struct.unpack_from('<i',raw,344+20+44*5)[0]==4)==(args.fifth and not args.championship)
            assert struct.unpack_from('<I',raw,344+0x120)[0]==(2 if args.championship else 1)
            assert struct.unpack_from('<I',raw,344+0x158)[0]==1
            assert struct.unpack_from('<6i',raw,344+36)==((1,3,1,4,0,1) if args.custom else (2,2,-1,2,2,2))
            private=(home/'openscreamer.rally.replay3.osr').read_bytes()
            assert struct.unpack_from('<I',private,8)[0]==12 and (private[7]>>1)==args.fifth
            assert f'{saved.name} rank=1 records={count}' in race
            with digital.open() as control:
                for at in range(count):
                    frame,gas,brake,steer,analog,up,down,ai=map(float,control.readline().split(','))
                    assert frame==at and not ai and not analog
                    step,elapsed,*keys=struct.unpack_from('<2f6I',raw,724+32*at)
                    assert keys==[round(gas*1023),round(brake*1023),1023*int(steer>.3),
                                  1023*int(steer<-.3),1023*int(up),1023*int(down)]
            disk=home/'openscreamer.rally.profile'
            before=disk.read_bytes()
            # New results belong to the fifteen-place DOS score tables. Only
            # old standalone profiles can supply a legacy single-place record.
            assert before[224:224+3*7*4*24]==bytes(3*7*4*24)
            assert struct.unpack_from('<I',crypt(before[6140:-4],False))[0]==args.team
            total=rows(crypt(before[6140:-4],False),(7*category+2)*4)[0]
            assert total[2]==1 and rows(crypt(before[6140:-4],False),84+7*category+2)[0][2]==0
            out=run(args.binary,media,home,flags,MENU+'RRRREQ',root/'replay.csv')
            assert f'{saved.name} consumed={count-1} records={count}' in out and out.count('Rally name route: page=4 ')==2
            assert disk.read_bytes()==before
            with (root/'live.csv').open() as live,(root/'replay.csv').open() as played:
                for line in range((count-1)*6):
                    a,b=live.readline(),played.readline()
                    assert a and a==b,(home.name,line,a,b)
                assert not played.readline()
            if args.fifth:
                private_log=run(args.binary,media,home,flags,'DDDEDDEQ',root/'private.csv',utility=True)
                private_frames=struct.unpack_from('<I',private,72)[0]
                assert f'Rally replay: verified=1 frames={private_frames} ' in private_log,private_log[-1500:]
                assert disk.read_bytes()==before
            digest=hashlib.sha256(raw).hexdigest()
            routes[home.name]=dict(records=count,drivers=6,matching_ticks=count-1,rank=1,
                                   race_time=total[0],sha256=digest)
            print(home.name,count,digest,flush=True)
        assert len({r['sha256'] for r in routes.values()})==1
        if args.sample:
            args.sample.mkdir(parents=True,exist_ok=True)
            (args.sample/basename).write_bytes(raw)
            (args.sample/'openscreamer.rally.profile').write_bytes(before)
        originals={n:hashlib.sha256(original_file(n,raw)).hexdigest() for n in
                   ('rally','STARTH','START65L','START65H','rally-3dfx')}
        args.output.write_text(json.dumps(dict(mode="Championship" if args.championship else "Arcade",custom=args.custom,garage_team=args.team,fifth=args.fifth,source_inputs=hashlib.sha256(digital.read_bytes()).hexdigest(),
                                               routes=routes,original_readers_writers=originals),indent=2)+'\n')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('binary','data','choice','controls','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    parser.add_argument('--team',type=int,choices=range(4),default=0)
    parser.add_argument('--fifth',action='store_true',help='Unlock the fifth model for the active garage and use the Pro opponent grid')
    parser.add_argument('--championship',action='store_true')
    parser.add_argument('--custom',action='store_true',help='Select the first saved setup in the Championship garage')
    parser.add_argument('--sample',type=Path,help='Retain the generated DOS replay and its isolated profile for DOSBox-X')
    args=parser.parse_args()
    if args.custom and not args.championship:parser.error('--custom requires --championship')
    main(args)
