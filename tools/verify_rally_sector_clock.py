"""Replay an installed Arcade driver's timing and crossings through the original timer, sector and lap code."""
import argparse
import csv
import ctypes as C
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from types import SimpleNamespace

from rally_f0_page_routes import profiles
from rally_f0_replays import indexed, match
from verify_rally_car import Original
from verify_rally_race import Car, race_addresses


def compare(name, assets, home, size):
    original=Path(profiles[name]['image']).read_bytes()
    addr=race_addresses(name,hashlib.sha256(original).hexdigest())
    catalog=SimpleNamespace(functions=indexed(name))
    fields={}
    clock=match(catalog,indexed('rally'),0x15628,fields)
    dos=Original(original)
    dos.CAR=0x280000
    car=dos.CAR
    for key in ('camera_1','camera_2','camera_3','format'):
        dos.u.mem_write(addr[key],b'\xc2\x04\x00' if key=='format' else b'\xc3')
    for off,value in ((0xb4,0x298000),(0xc30,1)):
        dos.i(car+off,value)
    for key,value in (('mode',1),('entrants',1),('laps',1),('player_slot',0)):
        dos.i(addr[key],value)
    for off in [0xc44,*range(0xc5c,0xc70,4)]:
        dos.f(car+off,3599.999)
    for at in [addr['lap_record'],addr['race_record'],*(addr['split_records']+4*j for j in range(5))]:
        dos.f(at,3599.999)
    nodes=struct.unpack_from('<i',(assets/'MAP3/MAP3OPP.SPL').read_bytes())[0]
    dos.f(fields[0x135d14],.04)
    sectors=laps=timed=0
    with (home/'tracking').open() as tracks,(home/'rank').open() as ranks:
        for row,rank in zip(csv.reader(tracks),csv.reader(ranks),strict=True):
            assert int(rank[0])==int(row[0])+1
            assert int(row[1])==0 and int(rank[2])==0
            started=float(rank[1])>3
            timed+=started and not (dos.geti(car+0x4c)&2)
            dos.i(fields[0x1207d0],32 if started else 0)
            dos.run(clock,clock+0x156a9-0x15628)
            old=dos.geti(car+0x4b0)
            assert old==int(row[8]) and dos.geti(car+0x4a8)==int(row[9]),row
            # Native decimal traces store enough digits to round trip float32.
            progress=C.c_float(float(row[13])).value
            sector=int(progress*5/nodes)
            if sector!=old:
                dos.f(addr['player_time'],dos.getf(car+0xc40))
                dos.run(addr['split'],edx=sector-old)
                sectors+=1
            if int(row[18]):
                dos.run(addr['lap'],edx=int(row[18]))
                laps+=1
    raw=(home/'state').read_bytes()
    assert raw.startswith(b'RLYR3V02')
    state=Car.from_buffer_copy(raw,8+6*size)
    for key,off in [('split',0x4b0),('furthest_split',0x4b4),('laps',0x4a8),('furthest_lap',0x4ac),('flags',0x4c)]:
        assert getattr(state,key)==dos.geti(car+off),(key,getattr(state,key),dos.geti(car+off))
    values=[(state.race_time,0xc3c),(state.lap_time,0xc40),(state.best_lap,0xc44),(state.finish_delay,4)]
    values.extend((state.split_time[i],0xc48+4*i) for i in range(5))
    values.extend((state.best_split[i],0xc5c+4*i) for i in range(5))
    for value,off in values:
        assert value==dos.getf(car+off),(hex(off),value,dos.getf(car+off))
    return dict(frames=int(row[0])+1,timed_frames=timed,split_calls=sectors,lap_calls=laps,
                finished=state.flags==3,times=list(state.split_time),race_time=state.race_time)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ('binary','data','assets','output'):
        parser.add_argument('--'+arg,type=Path,required=True)
    args=parser.parse_args()
    results={}
    with tempfile.TemporaryDirectory() as t:
        source=Path(t)/'size.c'
        source.write_text('#include "screamerrally/sr_sim_drive.h"\n#include <stdio.h>\nint main(void){printf("%zu",sizeof(rally_drive));}\n')
        subprocess.run(['cc','-Iport/src',source,'-o',Path(t)/'size'],check=True)
        size=int(subprocess.check_output([Path(t)/'size']))
    for name in profiles:
        if name=='s2':
            continue
        res='low' if name in ('rally','START65L') else 'high'
        options=['-renderer','3dfx'] if name=='rally-3dfx' else ['-colors','256' if name in ('rally','STARTH') else '65k']
        for backend in (('metal','opengl') if name=='rally-3dfx' else ('metal',)):
            rows=[]
            for frames in (64,420,15000):
                with tempfile.TemporaryDirectory() as t:
                    home=Path(t)
                    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                             OS_RALLY_RACE='1',OS_RALLY_ENTRANTS='1',OS_RALLY_LAPS='1',OS_RALLY_RUN=str(frames),
                             OS_RALLY_UNTIL_FINISH='1',OS_RALLY_STATE=str(home/'state'),
                             OS_RALLY_TRACK_TRACE=str(home/'tracking'),OS_RALLY_COMPETITION_TRACE=str(home/'rank'))
                    cmd=[args.binary.resolve(),'-game','3','-home',home,'-data',args.data.resolve(),
                         '-res',res,'-backend',backend,*options,'build/dec/MAP3','3','--shot',home/'snap.ppm','10','850','0']
                    run=subprocess.run(cmd,env=env,capture_output=True,text=True,timeout=180)
                    assert run.returncode==0,run.stderr[-800:]
                    rows.append(compare(name,args.assets,home,size))
            assert not rows[0]['timed_frames'] and rows[1]['times'][0]>0 and rows[-1]['finished'] and rows[-1]['split_calls']==5,rows
            results[name+'-'+backend]=rows
            print(name,backend,[r['timed_frames'] for r in rows],flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(dict(binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(),profiles=results),indent=2)+'\n')


if __name__=='__main__':
    main()
