"""Compare all installed track emitters with the PTH slot selector and @ initializer in each DOS image."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from rally_f0_ambient_slots import tracks, profile as slot_selector
from rally_f0_replays import Original, indexed, match, profiles


def reference(game, assets, capture):
    fixture = tracks()
    slots = slot_selector(game,profiles[game],fixture)['tracks']
    original = Original(game)
    fields = {}
    init = match(original,indexed('rally'),0x28ce4,fields)
    uc = original.machine
    keys = 0x800000
    uc.mem_map(keys,0x10000)
    null_keys = {h for row in capture['rows'] for ptr,h in zip(row['pointers'],row['source_float_hex']) if not ptr}
    assert len(null_keys)==1, null_keys
    uc.mem_write(12,bytes.fromhex(null_keys.pop()))
    ref = {}
    for track,(heads,slot_ids) in fixture.items():
        uc.mem_write(fields[0x118d18],bytes(40*12))
        for i,((header,points),record) in enumerate(zip(heads,slots[track]['headers'],strict=True)):
            slot = record['original_slot']
            for c,value in enumerate(points):
                ptr = keys+i*96+c*32
                uc.mem_write(fields[0x118d18]+12*slot+4*c,struct.pack('<I',ptr))
                uc.mem_write(ptr+12,struct.pack('<f',value))
        dtr = (assets/track/(track+'DAT.DTR')).read_text(encoding='ascii')
        lines = dtr.split('ANIMATIONS',1)[1].split('END_LIST',1)[0].splitlines()
        rows = [line.split() for line in lines if line.strip() and not line.lstrip().startswith('*')]
        pos = fields[0x128458]
        uc.mem_write(pos,bytes(76*len(rows)))
        for i,(row,slot) in enumerate(zip(rows,slot_ids,strict=True)):
            assert row[0].startswith('s@') and int(row[4][1:])==0
            uc.mem_write(pos+76*i,row[0][1:].encode()+b'\0')
            uc.mem_write(pos+76*i+0x1c,struct.pack('<3i',slot,int(row[6][1:]),int(row[7][1:],16)))
        uc.mem_write(fields[0x128454],struct.pack('<i',len(rows)))
        uc.mem_write(fields[0x132914],struct.pack('<i',2))
        assert original.run(init,0,0)==0
        ref[track] = []
        for i,row in enumerate(rows):
            xyz = struct.unpack('<3i',uc.mem_read(pos+76*i+0x30,12))
            ref[track].append([int(row[7][1:],16),int(row[6][1:]),*xyz])
    live = [[r['sample'],r['lap'],*r['position']] for r in capture['rows']]
    matched = [name for name,rows in ref.items() if rows==live]
    assert len(matched)==1, (game,matched)
    return ref,matched[0]


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ('binary','assets','data','captures','output'):
        p.add_argument('--'+arg,type=Path,required=True)
    args=p.parse_args()
    report={}
    for game,res,colors in [('rally','low','256'),('STARTH','high','256'),
                            ('START65L','low','65k'),('START65H','high','65k'),('rally-3dfx','high','3dfx')]:
        exe={'rally':'STARTL','rally-3dfx':'STRT3FX'}.get(game,game)
        capture=json.loads((args.captures/exe/'ambient.json').read_text())
        assert capture['image_sha256']==profiles[game]['image_sha256']
        ref,guest_track=reference(game,args.assets,capture)
        for backend in (('metal','opengl') if colors=='3dfx' else ('metal',)):
            results={}
            for track in range(1,8):
                with tempfile.TemporaryDirectory() as tmp:
                    options=['-renderer','3dfx'] if colors=='3dfx' else ['-colors',colors]
                    cmd=[args.binary.resolve(),'-game','3','-home',tmp,'-data',args.data.resolve(),
                         '-res',res,'-backend',backend,*options,f'build/dec/MAP{track}',str(track),
                         '--shot',Path(tmp)/'screen.ppm','10','850','0']
                    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                             OS_RALLY_RACE='1',OS_RALLY_ENTRANTS='6',OS_RALLY_RUN='3',OS_RALLY_AMBIENT_TRACE='1')
                    msg=subprocess.check_output(cmd,env=env,stderr=subprocess.STDOUT,text=True,timeout=45)
                lines=re.findall(r'Rally ambient source: row=(\d+) sample=(\d+) lap=(\d+) position=(-?\d+),(-?\d+),(-?\d+)',msg)
                native=[[int(x) for x in row[1:]] for row in lines]
                assert [int(row[0]) for row in lines]==list(range(len(lines)))
                assert native==ref[f'MAP{track}'], (game,backend,track,native,ref[f'MAP{track}'])
                results[track]=native
            report[exe+'-'+backend]=dict(image_sha256=capture['image_sha256'],dosbox_track=guest_track,tracks=results)
            print(exe,backend,'matched',sum(map(len,results.values())),'sources; direct DOSBox track',guest_track,flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(dict(binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(),
                                          profiles=report),indent=2)+'\n')


if __name__=='__main__':
    main()
