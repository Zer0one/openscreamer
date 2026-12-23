"""Compare the installed Rally entrants at race entry with the DOS grid caller and authored track."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
from types import SimpleNamespace

from unicorn.x86_const import UC_X86_REG_EBX
from rally_f0_page_routes import profiles
from rally_f0_replays import indexed, match
from rally_f0_starting_grid import locate
from verify_rally_car import Original
from verify_rally_world import MMP, TABLE, relocate_track


class Grid:
    def __init__(self,name,assets):
        self.assets=assets
        self.name=name
        self.palette=1 if name in ('rally','STARTH') else 2
        self.image=Path(profiles[name]['image']).read_bytes()
        assert hashlib.sha256(self.image).hexdigest()==profiles[name]['image_sha256']
        self.dos=Original(self.image)
        self.dos.CAR=0x280000
        _,grid,self.stop,self.slot=locate(name)
        self.start=grid-(0x28196-0x27f53)
        self.fields={}
        catalog=SimpleNamespace(functions=indexed(name))
        baseline=indexed('rally')
        for pc in (0x22bfc,0x25764):
            match(catalog,baseline,pc,self.fields)
        # The instruction operands address the same globals as independent matched routines.
        def operand(pc):
            return struct.unpack_from('<I',self.image,self.start+pc-0x27f53)[0]
        assert self.image[self.start]==0xa1
        self.path=operand(0x27f54)
        assert operand(0x280e0)==self.fields[0x132a28] and operand(0x280e8)==self.fields[0x132908]
        assert operand(0x28110)==self.slot
        self.cache={}

    def positions(self,mode,geometry,count):
        key=mode,geometry,count
        if key in self.cache:
            return self.cache[key]
        track=int(geometry[3:-1])
        stem=self.assets/f'MAP{track}{self.palette}'/geometry
        mmp,table,_=relocate_track(stem.with_suffix('.MMP').read_bytes(),stem.with_suffix('.UNR').read_bytes())
        dos=self.dos
        for addr,block in ((MMP,mmp),(TABLE,table)):
            dos.u.mem_map(addr,(len(block)+4095)&~4095)
            dos.u.mem_write(addr,bytes(block))
        path=(self.assets/f'MAP{track}'/f'MAP{track}OPP.SPL').read_bytes()
        dos.i(self.path,0x291000)
        dos.i(0x291000,0x292008)
        dos.u.mem_write(0x292000,path)
        for field,value in [(0x1134c8,MMP),(0x132a48,0),(0x11e510,0),
                            (0x132908,count),(0x132a28,mode)]:
            dos.i(self.fields[field],value)
        rows=[]
        for index in range(count):
            dos.i(self.slot+44*index,-9)
            dos.u.mem_write(dos.CAR,bytes(0xcc8))
            dos.u.reg_write(UC_X86_REG_EBX,dos.CAR)
            dos.i(dos.STACK+0x3d0,dos.CAR)
            dos.i(dos.STACK+0x3b8,index)
            dos.run(self.start,self.stop)
            assert dos.geti(self.slot+44*index)==count-1-index
            rows.append((dos.geti(dos.CAR+0x4d8),dos.geti(dos.CAR+0x4e0),dos.getf(dos.CAR+0x4e8)))
        for addr,block in ((MMP,mmp),(TABLE,table)):
            dos.u.mem_unmap(addr,(len(block)+4095)&~4095)
        self.cache[key]=rows
        return rows


def run(ref,binary,data,res,col,backend,case,home,track=3,detail='H'):
    cmd=[binary,'-game','3','-home',home,'-data',data,'-res',res,'-backend',backend,
         *(['-renderer','3dfx'] if col=='3dfx' else ['-colors',col])]
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
             OS_RALLY_GRID_TRACE='1',OS_NOINTRO='1')
    if case=='arcade':
        env.update(OS_RALLY_RACE='1',OS_RALLY_ENTRANTS='6',OS_RALLY_RUN='2',OS_DETAIL='0' if detail=='L' else '2')
        cmd.extend([f'build/dec/MAP{track}',str(track),'--shot',home/'race.ppm','10','850','0'])
    else:
        scripts={'championship':'abcEDEEEEE','free':'abcEDDEEEEREQ','fresh':'abcEDDEEEEEREQ',
                 'ghost':'DDEEEEEQ','obsolete':'DDEEEEEREQ','demo':'.'*30+'X'+'.'*10+'Q'}
        env.update(OS_RALLY_MENU_SCRIPT=scripts[case],OS_RALLY_NAME_TRACE='1')
        if case=='demo':
            env['OS_RALLY_ATTRACT_TRACE']='1'
        if case in ('fresh','obsolete'):
            env['OS_RALLY_FAST_RACE']='1'
        elif case!='demo':
            env.update(OS_RALLY_RACE_CAPTURE=str(home/'race.ppm'),OS_RALLY_FRAMES='2',OS_RALLY_AUTOPILOT='1')
    if case=='obsolete':
        ghost_path=home/'openscreamer.rally.ghost3.osr'
        recorded=bytearray(ghost_path.read_bytes())
        assert recorded[-16:-12]==b'END4'
        recorded[-1]^=1  # Valid input stream with a different physics end state.
        ghost_path.write_bytes(recorded)
    text=subprocess.check_output(cmd,env=env,stderr=subprocess.STDOUT,text=True,timeout=140)
    assert 'physics: rejected' not in text
    if case=='fresh':
        assert (home/'openscreamer.rally.ghost3.osr').is_file()
    if case=='ghost':
        assert 'Rally ghost: loaded track=3' in text
    if case=='obsolete':
        assert 'incompatible state, file preserved' in text and 'Rally frontend: results' in text
        assert ghost_path.read_bytes()==recorded, 'Rejected ghost was overwritten at the finish'
    # Menu routes can also pass through the opening demonstration.
    mode={'arcade':1,'championship':2,'free':8,'fresh':4,'ghost':4,'obsolete':4,'demo':128}[case]
    geometry=None
    output=[]
    for line in text.splitlines():
        geom=re.search(r'geometry=(MAP\d+[HL]) ',line)
        if geom:
            geometry=geom[1]
        row=re.search(r'Rally grid: track=(\d+) mode=(\d+) entrant=(\d+) ghost=(\d+) x=(-?\d+) z=(-?\d+) heading=(\S+)',line)
        if row and int(row[2])==mode:
            assert geometry and int(row[1])==track
            output.append((int(row[3]),int(row[4]),int(row[5]),int(row[6]),struct.unpack('<f',struct.pack('<f',float(row[7])))[0],geometry))
    count={'arcade':6,'championship':6,'free':1,'fresh':1,'ghost':2,'obsolete':1,'demo':6}[case]
    assert len(output)==count,(case,output,text[-500:])
    guest=ref.positions(mode,output[0][-1],2 if mode==4 else count)
    for index,ghost,x,z,yaw,geometry in output:
        assert ghost==int(case=='ghost' and index==1)
        original_index=0 if case=='fresh' else 1-index if case=='ghost' else index
        assert (x,z,yaw)==guest[original_index],(ref.name,case,geometry,index,(x,z,yaw),guest[original_index])
    return dict(case=case,geometry=geometry,rows=output)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('binary','data','assets','output'):
        p.add_argument('--'+k,type=Path,required=True)
    args=p.parse_args()
    results={}
    for name in profiles:
        if name=='s2':
            continue
        ref=Grid(name,args.assets)
        res='low' if name in ('rally','START65L') else 'high'
        col='256' if ref.palette==1 else '3dfx' if name=='rally-3dfx' else '65k'
        for backend in (('metal','opengl') if col=='3dfx' else ('metal',)):
            rows=[]
            with tempfile.TemporaryDirectory() as tmp:
                for track in range(1,8):
                    for detail in ('L','H'):
                        rows.append(run(ref,args.binary.resolve(),args.data.resolve(),res,col,backend,'arcade',Path(tmp),track,detail))
            for group in [('championship',),('free',),('fresh','ghost','obsolete'),('demo',)]:
                with tempfile.TemporaryDirectory() as tmp:
                    for case in group:
                        rows.append(run(ref,args.binary.resolve(),args.data.resolve(),res,col,backend,case,Path(tmp)))
            results[name+'-'+backend]=rows
            print(name,backend,len(rows),'starts verified',flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(dict(binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(),routes=results),indent=2)+'\n')


if __name__=='__main__':
    main()
