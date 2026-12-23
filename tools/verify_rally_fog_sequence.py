"""Compare fog state in two consecutive original and native Rally High Scores replays."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import time

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture
from verify_rally_dos_profile_routes import crypt, MENU, TABLES
from verify_rally_fog_routes import instrument


def fixtures(root, choice, recording, conditions, records=96):
    raw = bytearray(recording.read_bytes()[:724 + 32 * records])
    assert len(raw) == 724 + 32 * records
    assert struct.unpack_from('<I', raw, 344 + 0x120)[0] == 1
    struct.pack_into('<I', raw, 0, records)
    circuit = struct.unpack_from('<I', raw, 348)[0]
    length = (1, 3, 5, 10).index(struct.unpack_from('<I', raw, 344 + 0x158)[0])
    options = bytearray(crypt(choice.read_bytes(), False))
    for off, val in [(0, 0), (0x58, 0), (0x5c, 0), (0x60, length),
                     (0x64, (2,3,4,5,1,0,6).index(circuit))]:
        struct.pack_into('<I', options, off, val)
    struct.pack_into('<2I', options, TABLES + ((7+circuit)*4+length)*300 + 120, 1, 2)
    files = []
    for index, condition in enumerate(conditions):
        struct.pack_into('<I', raw, 352, condition)
        path = root / f'REP{length}1{circuit}{"BC"[index]}.RPL'
        path.write_bytes(raw)
        files.append(path)
    return crypt(options, True), files


def dos_sequence(args, choice, files):
    demo, name, main, active_op, options, scores, reader = SITES['STRT3FX']
    def observe(out, tmp, base, cmd, arm, wait, read, word, key, active):
        (tmp / 'writes/SR/REPLAYS' / files[1].name).write_bytes(files[1].read_bytes())
        end=time.monotonic()+30
        while word(active)!=4 and time.monotonic()<end:
            key('RIGHT')
        assert word(active)==4,('main menu',word(active))
        def enter(site, button='ENTER'):
            cmd('BREAK')
            arm(site)
            key(button)
            wait([site])
        enter(options)
        arm()
        time.sleep(.7)
        for _ in range(8):
            key('DOWN')
        enter(scores)
        data = []
        for i, file in enumerate(files):
            ready=0x48c8d
            arm(ready)
            wait([ready])
            bp=int(cmd('EXEC EV EBP').strip().splitlines()[-1],16)
            for _ in range(18):
                field,row=word(bp+0x46),word(bp+0x7e)
                if (field,row)==(4,i):
                    break
                arm()
                time.sleep(.18)
                key('RIGHT' if field!=4 else 'DOWN')
                cmd('BREAK')
                arm(ready)
                wait([ready])
            assert (field,row)==(4,i),(field,row,i)
            print('DOS selected column and row',field,row,flush=True)
            arm()
            time.sleep(.9)
            fetch=reader+0x74
            sites=[0x5527a,0x54e99,fetch]
            cmd('BREAK')
            arm(*sites)
            for _ in range(8):
                key('ENTER')
                if any(f'\n160 {base+pc:x}\n' in cmd('EXEC EV CS EIP') for pc in sites):
                    break
            calls=[]
            for _ in range(100):
                at=wait(sites)
                if at==fetch:
                    break
                regs=cmd('EXEC EV EAX EDX ESP').strip().splitlines()[-1]
                eax,edx,esp=(int(s,16) for s in regs.split())
                calls.append(dict(site=hex(at),caller=hex(word(esp)-base),eax=eax,edx=edx))
                arm(*sites)
            assert at==fetch,calls
            condition = word(word(base+0x23b4f+1))
            assert condition == struct.unpack_from('<I',file.read_bytes(),352)[0], condition
            tint = word(word(base+0x54eb6+1))
            far, near = struct.unpack('<2i', read(word(base+0x5528e),8))
            # Table is 196 bytes before the adjacent range registers in all
            # runtime instances of this pinned image.
            table = read(word(base+0x5528e)-0xc4,64)
            data.append(dict(condition=condition,colour=tint,near=-near,far=-far,
                             table=table.hex(),sha256=hashlib.sha256(table).hexdigest(),calls=calls))
            assert word(word(base+reader+0x1b)) == 96
            arm(scores)
            wait([scores],45)
            print('DOS returned to High Scores', data[-1], flush=True)
        (out/'dos-fog.json').write_text(json.dumps(data,indent=2)+'\n')
        return data
    return capture(args,main_probe=observe,choice=choice,replay=files[0],
                   menu_sites=(demo,name,main,active_op,reader+0x52))


def replay_media(root, data, choice, files):
    media = root/'media'
    media.mkdir()
    for child in data.resolve().iterdir():
        if child.name.upper() not in ('CONFIG','REPLAYS'):
            (media/child.name).symlink_to(child)
    cfg=media/'CONFIG'
    cfg.mkdir()
    for child in (data.resolve()/'CONFIG').iterdir():
        if child.name.upper()!='CHOICE.DAT':
            (cfg/child.name).symlink_to(child)
    (cfg/'CHOICE.DAT').write_bytes(choice)
    recordings=media/'replays'
    recordings.mkdir()
    for path in files:
        (recordings/path.name.lower()).write_bytes(path.read_bytes())
    return media


def native_sequence(args, root, choice, files, dos):
    media=replay_media(root,args.data,choice,files)
    binary=instrument(args.build.resolve(),root)
    report={}
    for backend in ('metal','opengl'):
        home=root/backend
        home.mkdir()
        trace=home/'draws'
        shot=home/'race.ppm'
        env=dict(os.environ, OS_ONETHREAD='1', SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_NOINTRO='1',
                 OS_RALLY_NAME_TRACE='1', RALLY_FOG_TRACE=str(trace), OS_RALLY_RACE_CAPTURE=str(shot))
        cmd=[binary,'-game','3','-data',media,'-home',home,'-res','high','-renderer','3dfx','-backend',backend]
        subprocess.run(cmd,env=dict(env,OS_RALLY_MENU_SCRIPT=MENU+'XQ'),capture_output=True,timeout=90,check=True)
        keys=MENU+'RRRRE'+'RRRRDEQ'
        run=subprocess.run(cmd,env=dict(env,OS_RALLY_MENU_SCRIPT=keys),capture_output=True,timeout=90,text=True)
        (args.output/(backend+'.log')).write_text(run.stdout+run.stderr)
        assert run.returncode==0 and all(f'{file.name} consumed=95 records=96' in run.stdout for file in files),run.stdout[-1400:]
        installed_home=root/(backend+'-installed')
        installed_home.mkdir()
        installed=[args.binary.resolve(),*cmd[1:]]
        installed[installed.index('-home')+1]=installed_home
        for keys in (MENU+'XQ', keys):
            run=subprocess.run(installed,env=dict(env,OS_RALLY_MENU_SCRIPT=keys,OS_RALLY_CAMERA_LOG='1'),
                               capture_output=True,text=True,timeout=90,check=True)
        assert all(f'{file.name} consumed=95 records=96' in run.stdout for file in files)
        initial=[line for line in run.stdout.splitlines() if 'Rally camera: view=' in line and 'snap=1' in line]
        assert len(initial)>=2 and all('view=1 ' in line for line in initial),initial
        (args.output/(backend+'-installed.log')).write_text(run.stdout+run.stderr)
        rows=[]
        for kind,glow,mode,colour,near,far,table in struct.iter_unpack('<6I64s',trace.read_bytes()):
            if not mode:
                continue
            key=(colour&0xffffff,near,far,table.hex())
            if not rows or key!=previous:
                expected=dos[len(rows)]
                assert key==(expected['colour'],expected['near'],expected['far'],expected['table']),(backend,key,expected)
                rows.append(dict(condition=expected['condition'],draws=0,different_entries=0,table=key[3]))
                previous=key
            rows[-1]['draws']+=1
        assert len(rows)==len(files)
        report[backend]=rows
        print(backend,rows,flush=True)
    (args.output/'native-fog.json').write_text(json.dumps(report,indent=2)+'\n')
    assert all(all(not row['different_entries'] for row in rows) for rows in report.values()), report


if __name__=='__main__':
    p=arguments()
    for name in ('choice','recording','data','build','binary'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--reuse-dos',action='store_true')
    p.set_defaults(pro_track=None,fresh_profile=False)
    args=p.parse_args()
    assert args.exe=='STRT3FX'
    args.output.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as t:
        root=Path(t)
        choice,files=fixtures(root,args.choice,args.recording,(2,1))
        dos=json.loads((args.output/'dos-fog.json').read_text()) if args.reuse_dos else dos_sequence(args,choice,files)
        native_sequence(args,root,choice,files,dos)
