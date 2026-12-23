"""Compare installed in-race ambient voices with the DOS emitter dispatcher, including the finish."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_EDX
from rally_f0_page_routes import decode, profiles, stack
from rally_f0_replays import Original, indexed, match, u32
from verify_rally_ambient_routes import reference


class Dispatcher:
    def __init__(self,name,assets,capture):
        self.rows,_=reference(name,assets,capture)
        self.dos=Original(name)
        self.machine=self.dos.machine
        self.fields={}
        self.entry=match(self.dos,indexed('rally'),0x24e38,self.fields)
        self.samples=[]
        blob=Path(profiles[name]['image']).read_bytes()
        for site,pop in ((0x2533e,8),(0x2532a,0),(0x25352,0)):
            pc=self.entry+site-0x24e38
            op=next(decode.disasm(blob[pc:pc+5],pc))
            assert op.mnemonic=='call'
            addr=op.operands[0].imm
            self.machine.mem_write(addr,b'\xc2\x08\x00' if pop else b'\xc3')
            if pop:
                def start(u,addr,size,_):
                    self.samples.append((u.reg_read(UC_X86_REG_EBX)-9,u.reg_read(UC_X86_REG_EDX)))
                self.machine.hook_add(UC_HOOK_CODE,start,begin=addr,end=addr)
        self.put(0x119060,stack+0xa000)
        self.put(0x1207f0,0)

    def put(self,addr,value):
        self.machine.mem_write(self.fields[addr],u32(value & 0xffffffff))

    def track(self,n,detail):
        self.sources=self.rows[f'MAP{n}']
        self.put(0x125994,int(detail==2))
        self.put(0x128450,len(self.sources))
        self.base=self.fields[0x128458]
        for i,(sample,lap,x,y,z) in enumerate(self.sources):
            record=bytearray(76)
            record[0]=ord('@')
            struct.pack_into('<ii',record,0x20,lap,sample)
            struct.pack_into('<iii',record,0x30,x,y,z)
            self.machine.mem_write(self.base+76*i,bytes(record))

    def tick(self,x,z,lap,previous):
        self.put(0x119544,x)
        self.put(0x11954c,z)
        self.put(0x119514,lap)
        for i in range(len(self.sources)):
            self.machine.mem_write(self.base+i*76+0x48,u32((previous>>i)&1))
        self.samples.clear()
        self.dos.run(self.entry,0,0)
        active=0
        for i in range(len(self.sources)):
            state,=struct.unpack('<I',self.machine.mem_read(self.base+76*i+0x48,4))
            assert state in (0,1)
            active|=state<<i
        return active,[sample for _,sample in self.samples]


def route(ref,binary,cd,track,res,col,backend,detail):
    with tempfile.TemporaryDirectory() as tmp:
        cmd=[binary,'-game','3','-home',tmp,'-data',cd,'-res',res,'-backend',backend,
             *(['-renderer','3dfx'] if col=='3dfx' else ['-colors',col]),f'build/dec/MAP{track}',str(track),
             '--shot',Path(tmp)/'race.ppm','10','850','0']
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                 OS_SNDWAV=str(Path(tmp)/'race.wav'),OS_RALLY_RACE='1',OS_RALLY_ENTRANTS='1',OS_RALLY_RUN='12000',OS_RALLY_LAPS='1',
                 OS_RALLY_UNTIL_FINISH='1',OS_RALLY_AMBIENT_MIX_TRACE='1',OS_DETAIL=str(detail))
        result=subprocess.run(cmd,env=env,capture_output=True,text=True,timeout=120)
        assert result.returncode==0,result.stderr[-800:]
        text=result.stdout
    ref.track(track,detail)
    starts=defaultdict(list)
    for frame,sample,voice in re.findall(r'Rally ambient play: frame=(\d+) sample=(\d+) voice=(-?\d+)',text):
        assert int(voice)>=0,(track,frame,sample)
        starts[int(frame)].append(int(sample))
    previous=0
    counts=Counter()
    union=0
    for frame,x,z,lap,level,mask,events in re.findall(r'Rally ambient frame: (\d+) (-?\d+) (-?\d+) (-?\d+) (\d+) ([a-f0-9]+) (\d+)',text):
        active=int(mask,16)
        finish=int(events)&8
        assert int(level)==detail
        frame=int(frame)
        counts['frames']+=1
        if frame==1 or frame%47==0 or active!=previous or finish or frame in starts:
            expected,samples=ref.tick(int(x),int(z),int(lap),previous)
            native=starts.pop(frame,[])
            assert (active,native)==(expected,samples),(track,frame,previous,active,expected,native,samples)
            counts['compared_frames']+=1
            counts['start_calls']+=len(samples)
            counts['stops']+=(previous&~active).bit_count()
            counts['finishes']+=int(bool(finish))
        union|=active
        previous=active
    assert not starts and counts['frames'] and counts['finishes']==1,(track,counts,text[-450:])
    return dict(track=track,detail=detail,active_sources=union.bit_count(),sources=len(ref.sources),**counts)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ('binary','data','assets','captures','output'):
        p.add_argument('--'+arg,required=True,type=Path)
    args=p.parse_args()
    results={}
    for name in profiles:
        if name=='s2':
            continue
        exe={'rally':'STARTL','rally-3dfx':'STRT3FX'}.get(name,name)
        ref=Dispatcher(name,args.assets,json.loads((args.captures/exe/'ambient.json').read_text()))
        res='low' if name in ('rally','START65L') else 'high'
        col='256' if name in ('rally','STARTH') else '3dfx' if name=='rally-3dfx' else '65k'
        for backend in (('metal','opengl') if col=='3dfx' else ('metal',)):
            cases=[(n,2) for n in range(1,8)]+[(3,0),(3,1)]
            rows=[route(ref,args.binary.resolve(),args.data.resolve(),track,res,col,backend,detail) for track,detail in cases]
            assert all(r['active_sources']==0 for r in rows[-2:])
            results[name+'-'+backend]=rows
            print(name,backend,sum(r['start_calls'] for r in rows),'ambient starts',flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(dict(binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(),routes=results),indent=2)+'\n')


if __name__=='__main__':
    main()
