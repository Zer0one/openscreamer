#!/usr/bin/env python3
"""Replay race ranking and handicap inputs from the installed game in the matching DOS executable."""
import argparse
from collections import Counter
import csv
import hashlib
import itertools
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from verify_rally_car import Original
from verify_rally_collision_sweep import collision_profiles


class RaceReference:
    def __init__(self, image, fields, data):
        self.dos = Original(image)
        self.pc = lambda a: fields[a] if fields else a
        self.base = self.pc(0x1190b8)-0x4c
        self.sha = hashlib.sha256(image).hexdigest()
        text = re.sub(r'\*[^\n]*','',(data/'GAME/MISC.DTR').read_text(encoding='latin1'))
        for name, field, count in [('SKILLS',0x12081c,21),('DISTANCER',0x120870,3)]:
            section = re.search(r'\b'+name+r'\b(.*?)\bEND_LIST\b',text,re.S)[1]
            values = [float(v[1:]) for v in section.split()]
            assert len(values)==count
            for i,value in enumerate(values):
                self.dos.f(self.pc(field)+i*4,value)

    def compare(self, path, mode, level, sample):
        dos = self.dos
        dos.i(self.pc(0x132a28),mode)
        dos.i(self.pc(0x132a64),level)
        totals = Counter()
        max_error = 0
        previous = None
        with path.open() as source:
            for frame, group in itertools.groupby(csv.reader(source),key=lambda row:row[0]):
                rows = list(group)
                # Include changes in finish/control flags, rank, handicap, and every 23rd steady frame.
                signature = [(r[5:9]) for r in rows]
                totals['frames'] += 1
                if sample and signature == previous and int(frame)%23:
                    continue
                previous = signature
                count = len(rows)
                if mode==0x80:
                    assert count==6 and all(int(r[6])==0 and abs(float(r[7])-.2)<1e-6 for r in rows)
                dos.i(self.pc(0x132908),count)
                dos.f(self.pc(0x135d1c),float(rows[0][1]))
                for i,row in enumerate(rows):
                    assert len(row)==11 and int(row[2])==i
                    rec = bytearray(0xcc8)
                    for off,idx in [(0x4b8,3),(0x4bc,4),(0x48,9)]:
                        struct.pack_into('<f',rec,off,float(row[idx]))
                    for off,idx in [(0x4c,5),(0xb4,6),(0xc30,10)]:
                        struct.pack_into('<i',rec,off,int(row[idx]))
                    dos.u.mem_write(self.base+i*0xcc8,bytes(rec))
                dos.run(self.pc(0x25764),max_instructions=200000)
                totals['compared_frames'] += 1
                for i,row in enumerate(rows):
                    rec = self.base+i*0xcc8
                    err = abs(float(row[7])-dos.getf(rec+0x48))
                    assert err<.00001 and int(row[8])==dos.geti(rec+0xc30),(frame,mode,level,i,row,err)
                    max_error = max(max_error,err)
                    totals['entrants_compared'] += 1
                    totals['altered_handicaps'] += float(row[7])!=float(row[9])
                    totals['altered_ranks'] += int(row[8])!=int(row[10])
                    totals['finished_entrants'] += bool(int(row[5])&2)
        assert totals['compared_frames']
        return dict(counts=totals,maximum_handicap_error=max_error,trace_sha256=hashlib.sha256(path.read_bytes()).hexdigest())


def installed(ref, binary, cd, res, colors, backend):
    options = ['-renderer','3dfx'] if colors=='3dfx' else ['-colors',colors]
    rows = {}
    for case,mode,level in [('arcade-0',1,0),('arcade-1',1,1),('arcade-2',1,2),
                             ('demo',128,0),('battle',64,2)]:
        with tempfile.TemporaryDirectory() as tmp:
            trace=Path(tmp)/'competition.csv'
            cmd=[binary,'-game','3','-data',cd,'-home',tmp,'-res',res,'-backend',backend,*options]
            env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                     OS_NOINTRO='1',OS_RALLY_COMPETITION_TRACE=str(trace))
            if case.startswith('arcade'):
                env.update(OS_RALLY_RACE='1',OS_RALLY_ENTRANTS='6',OS_RALLY_RUN='12000',OS_RALLY_LAPS='1',
                           OS_RALLY_UNTIL_FINISH='1',OS_DIFF=str(level))
                cmd.extend(['build/dec/MAP3','3','--shot',Path(tmp)/'race.ppm','10','850','0'])
            elif case=='demo':
                env.update(OS_RALLY_ATTRACT_TRACE='1',OS_RALLY_MENU_SCRIPT='.'*680+'X'+'.'*10+'Q')
            else:
                env.update(OS_RALLY_ATTRACT_TRACE='1',OS_RALLY_NAME_TRACE='1',OS_RALLY_FAST_RACE='1',
                           OS_RALLY_FRAMES='2',OS_RALLY_MENU_SCRIPT='XERRREEEEEEEEE',
                           OS_RALLY_BATTLE_CAPTURE=str(Path(tmp)/'result.ppm'))
            msg=subprocess.check_output(cmd,env=env,stderr=subprocess.STDOUT,text=True,timeout=180)
            marker = 'Rally race: frames=' if case.startswith('arcade') else 'end=1 entrants=6 mode=80' if case=='demo' else 'Rally Battle finish:'
            assert marker in msg and 'physics: rejected' not in msg,(case,msg[-650:])
            row=ref.compare(trace,mode,level,True)
            counts=row['counts']
            if case.startswith('arcade'):
                assert counts['finished_entrants'] and counts['altered_handicaps'] and counts['altered_ranks'],row
            if case=='battle':
                assert counts['finished_entrants'] and counts['altered_handicaps']==0,row
            rows[case]=row
    return rows


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ('image','data'):
        p.add_argument('--'+arg,required=True,type=Path)
    group=p.add_mutually_exclusive_group(required=True)
    group.add_argument('--traces',type=Path)
    group.add_argument('--installed',type=Path)
    p.add_argument('--cd',type=Path,default=Path('build/assessment/series/rally-cd'))
    p.add_argument('--difficulty',type=int,default=2,choices=range(3))
    p.add_argument('--mode',type=lambda v:int(v,0),default=0)
    p.add_argument('--output',type=Path,default=Path('build/verification/rally-live-competition.json'))
    args=p.parse_args()
    names=['STARTH','START65L','START65H','rally-3dfx'] if args.installed else []
    result={}
    for name,image,fields in collision_profiles(args.image,names,(0x25764,)):
        ref=RaceReference(image,fields,args.data)
        if args.traces:
            paths=sorted(args.traces.glob('*/competition.csv'))
            assert paths
            result[name]={str(path):ref.compare(path,args.mode,args.difficulty,False) for path in paths}
            continue
        res='low' if name in ('STARTL','START65L') else 'high'
        colors='3dfx' if name=='rally-3dfx' else '256' if name in ('STARTL','STARTH') else '65k'
        for backend in (('metal','opengl') if colors=='3dfx' else ('metal',)):
            result[name+'-'+backend]=dict(image_sha256=ref.sha,races=installed(
                ref,args.installed.resolve(),args.cd.resolve(),res,colors,backend))
            print(name,backend,'race results verified',flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(dict(binary_sha256=hashlib.sha256(args.installed.read_bytes()).hexdigest()
                                           if args.installed else None,profiles=result),indent=2)+'\n')


if __name__=='__main__':
    main()
