"""Run Free Driving from its garage and replay its observed track crossings through the DOS HUD."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_ESP,UC_X86_REG_EIP
from rally_f0_page_routes import profiles,stack
from rally_f0_replays import indexed,match,u32
from verify_rally_clock_pixels import reference
from verify_rally_free_sectors import original_board,sentinel,F
from verify_rally_race import race_addresses


def compare(name,root):
    base=indexed('rally')
    board=original_board(name,base)
    o=board.original;u=o.machine;car=board.vehicle
    addr=race_addresses(name,profiles[name]['image_sha256'])
    fields={}
    clock=match(o,base,0x15628,fields)
    timer_end=clock+0x156a9-0x15628
    def word(at):return struct.unpack('<i',u.mem_read(at,4))[0]
    def val(at):return struct.unpack('<f',u.mem_read(at,4))[0]
    board.reset([sentinel]*5,b'--:--:--')
    for at in (car+0xc44,*range(car+0xc5c,car+0xc70,4),addr['lap_record'],addr['race_record']):
        board.put(at,sentinel)
    for at,value in ((car+0xb4,stack+0x4500),(addr['entrants'],1),(addr['laps'],3)):
        u.mem_write(at,u32(value))
    for k in ('camera_1','camera_2','camera_3'):u.mem_write(addr[k],b'\xc3')
    nodes=struct.unpack_from('<i',Path('build/assessment/series/rally-dec/MAP3/MAP3OPP.SPL').read_bytes())[0]
    crossings=0;lap_crossings=0;draw_count=0
    signs=set()
    with (root/'tracking').open() as tracking,(root/'rank').open() as ranking:
        for row,rank in zip(csv.reader(tracking),csv.reader(ranking),strict=True):
            frame=int(rank[0])
            assert frame==int(row[0])+1 and int(row[1])==int(rank[2])==0
            board.put(fields[0x135d14],.04)
            u.mem_write(fields[0x1207d0],u32(32 if float(rank[1])>3 else 0))
            u.reg_write(UC_X86_REG_ESP,stack+0x8000);u.reg_write(UC_X86_REG_EAX,car)
            u.emu_start(clock,timer_end,count=150)
            assert u.reg_read(UC_X86_REG_EIP)==timer_end
            old=word(car+0x4b0)
            assert old==int(row[8]) and word(car+0x4a8)==int(row[9])
            sector=int(F(float(row[13])).value*5/nodes)
            if sector!=old:
                board.put(addr['player_time'],val(board.lap))
                o.run(addr['split'],car,sector-old)
                crossings+=1
            by=int(row[18])
            if by:
                o.run(addr['lap'],car,by)
                lap_crossings+=1
            if frame%2==0:
                draws=board.draw(val(board.lap),F(.08).value)
                for x,y,text,_,_,_ in draws:
                    if x==266*board.scale and text[1:2] in (b'+',b'-'):signs.add(text[1:2].decode())
                draw_count+=1
    assert crossings>=10 and word(car+0x4ac)>=2 and signs
    low=name in ('rally','START65L');high=name not in ('rally','STARTH');glide=name=='rally-3dfx'
    pixels=reference(name,1 if low else 2,high,glide,False,race_lines=draws)
    frame=(root/'race.ppm').read_bytes().split(b'\n',3)[3]
    missed=[i for i,rgb in pixels if frame[3*i:3*i+3]!=rgb]
    assert not missed,(name,len(missed),missed[:10],draws)
    return dict(original_presentations=draw_count,lap_crossings=lap_crossings,sector_crossings=crossings,
                laps=word(car+0x4ac),signs=sorted(signs),pixels=len(pixels),
                final_columns=[a[2].decode('latin1') for a in draws if a[0] in (18*board.scale,266*board.scale)],
                frame_sha256=hashlib.sha256(frame).hexdigest())


def collect(binary,data,root,name,backend):
    low=name in ('rally','START65L')
    args=['-res','low' if low else 'high','-backend',backend]
    args+=['-renderer','3dfx'] if name=='rally-3dfx' else ['-colors','256' if name in ('rally','STARTH') else '65k']
    with tempfile.TemporaryDirectory() as home:
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1',
                 OS_RALLY_AUTOPILOT='1',OS_RALLY_CAPTURE_BATCH='1',OS_RALLY_MENU_SCRIPT='abcEDDEEEEREQ',
                 OS_RALLY_FRAMES='3400',OS_RALLY_TRACK_TRACE=str(root/'tracking'),
                 OS_RALLY_COMPETITION_TRACE=str(root/'rank'),OS_RALLY_RACE_CAPTURE=str(root/'race.ppm'))
        proc=subprocess.run([binary,'-game','3','-home',home,'-data',data,*args],env=env,
                            capture_output=True,timeout=360)
        assert proc.returncode==0,(name,proc.stderr[-800:])


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,default=Path('/Users/andrea/Retro/Apps/OpenScreamer/OpenScreamer.app/Contents/MacOS/openscreamer'))
    p.add_argument('--data',type=Path,default=Path('build/assessment/series/rally-cd'))
    p.add_argument('--output',type=Path,default=Path('build/verification/rally-f2/free-sectors/live-laps.json'))
    a=p.parse_args();rows={}
    for name in ('rally','STARTH','START65L','START65H','rally-3dfx'):
        for backend in (('metal','opengl') if name=='rally-3dfx' else ('metal',)):
            with tempfile.TemporaryDirectory() as t:
                root=Path(t)
                collect(a.binary.resolve(),a.data.resolve(),root,name,backend)
                key=name+'-'+backend
                rows[key]=compare(name,root)
                print(key,rows[key],flush=True)
    a.output.write_text(json.dumps(rows,indent=2)+'\n')
