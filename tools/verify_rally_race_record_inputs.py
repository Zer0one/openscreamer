"""Compare the five DOS race descriptors and the saved records displayed by the native HUD."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from rally_f0_replays import Original,indexed,u32
from verify_rally_battle_grid import entries
from verify_rally_clock_pixels import reference
from verify_rally_dos_profile_routes import crypt, OFFSET, SIZE


def seed(blob):
    buf=bytearray(blob)
    for group in range(105):
        struct.pack_into('<f',buf,0x9f4+group*300,20.+group)
    return bytes(buf)


def originals():
    base=indexed('rally')[entries['rally']]
    routes={}
    for name,pc in entries.items():
        o=Original(name);fn=o.functions[pc]
        rel={}
        for src,dst in zip(base['relocated_operands'],fn['relocated_operands'],strict=True):
            assert src['at']==dst['at']
            old,new=int(src['target'],16),int(dst['target'],16)
            assert rel.setdefault(old,new)==new
        u=o.machine
        u.mem_write(int(fn['calls'][0],16),b'\xc3')
        cfg=rel[0x12a388]
        u.mem_write(cfg,seed(bytes(SIZE)))
        u.mem_write(rel[0x13495c],u32(0))
        u.mem_write(rel[0x134960],u32(0xffffffff))
        cases={}
        for mode in range(5):
            for circuit in range(7):
                for length in range(4):
                    u.mem_write(rel[0x134954],u32(mode))
                    u.mem_write(cfg+0x1c,u32(circuit))
                    u.mem_write(cfg+0x40,u32(length))
                    u.mem_write(rel[0x132a2c],struct.pack('<7f',*([745.]*7)))
                    o.run(pc,0,0)
                    track=struct.unpack('<I',u.mem_read(rel[0x13290c],4))[0]
                    distance=struct.unpack('<I',u.mem_read(rel[0x132a60],4))[0]
                    total,lap,*splits=struct.unpack('<7f',u.mem_read(rel[0x132a2c],28))
                    assert splits==[745.]*5
                    if mode<3:
                        assert total==20.+(mode*7+track)*4+length
                        assert lap==20.+84+mode*7+track
                        assert distance==(3 if mode==2 else (1,3,5,10)[length])
                    else:assert (total,lap)==(745.,745.)
                    cases[f'{mode}/{circuit}/{length}']=(track,lap,total,distance)
        routes[name]=cases
    return routes


def run_game(binary,data,refs):
    rows={}
    with tempfile.TemporaryDirectory() as t:
        root=Path(t)
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1')
        def run(cmd,opts):
            proc=subprocess.run(cmd,env=dict(env,**opts),capture_output=True,check=True,timeout=90)
            return proc.stdout.decode()+proc.stderr.decode()
        home=root/'prime';home.mkdir()
        run([binary,'-game','3','-home',home,'-data',data],dict(OS_RALLY_MENU_SCRIPT='abcEQ'))
        base=seed(crypt((home/'openscreamer.rally.profile').read_bytes()[OFFSET:OFFSET+SIZE],False))
        media=root/'media';media.mkdir()
        for f in data.iterdir():
            if f.name.upper()!='CONFIG':(media/f.name).symlink_to(f)
        config=media/'CONFIG';config.mkdir()
        for f in (data/'CONFIG').iterdir():
            if f.name.upper()!='CHOICE.DAT':(config/f.name).symlink_to(f)
        for variant in refs:
            low=variant in ('rally','START65L')
            indexed=variant in ('rally','STARTH')
            glide=variant=='rally-3dfx'
            flags=['-res','low' if low else 'high']
            flags+=['-renderer','3dfx'] if glide else ['-colors','256' if indexed else '65k']
            for backend in (('metal','opengl') if glide else ('metal',)):
                for mode,keys in [(0,'DEEEEE'),(1,'EEEE'),(2,'DDEEEEE')]:
                    for length in range(4):
                        key=f'{variant}/{backend}/{mode}/{length}'
                        settings=bytearray(base)
                        struct.pack_into('<I',settings,0x40,length)
                        (config/'CHOICE.DAT').write_bytes(crypt(settings,True))
                        with tempfile.TemporaryDirectory() as h:
                            h=Path(h);shot=h/'race.ppm'
                            log=run([binary,'-game','3','-home',h,'-data',media,'-backend',backend,*flags],
                                dict(OS_RALLY_MENU_SCRIPT=keys,OS_RALLY_FRAMES='1',OS_RALLY_RACE_CAPTURE=str(shot),
                                     OS_RALLY_GRID_TRACE='1'))
                            raw=shot.read_bytes().split(b'\n',3)[3]
                        track,lap,total,distance=refs[variant][f'{mode}/0/{length}']
                        assert track==2
                        assert f'Rally race distance: laps={distance}\n' in log,(key,distance,log[-1200:])
                        def clock(v):return f'{int(v)//60:02}:{int(v)%60:02}:00'.encode()
                        pixels=reference(variant,1 if low else 2,not indexed,glide,True,
                                         regular_times=(clock(lap),clock(total)))
                        bad=[i for i,rgb in pixels if raw[i*3:i*3+3]!=rgb]
                        assert not bad,(key,len(bad),bad[:4],lap,total)
                        rows[key]=dict(lap=lap,total=total,distance=distance,checked_pixels=len(pixels))
                print(variant,backend,'12 records screens',flush=True)
    return rows


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'))
    p.add_argument('--data',type=Path,default=Path('build/assessment/series/rally-cd'))
    p.add_argument('--output',type=Path,default=Path('build/verification/rally-f2/race-records.json'))
    a=p.parse_args();refs=originals()
    result=run_game(a.binary.resolve(),a.data.resolve(),refs)
    a.output.write_text(json.dumps(dict(originals=refs,installed=result),indent=2)+'\n')
