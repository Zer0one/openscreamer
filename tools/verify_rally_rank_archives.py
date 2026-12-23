"""Exercise DOS rank allocation and eviction in complete native ranked races."""
import argparse
import json
from pathlib import Path
import struct
import tempfile

from verify_rally_dos_profile_routes import TABLES,crypt,rows
from verify_rally_recorded_race import race_profile,run

def file_for(home,row,prefix):
    time,name,replay,team,model=row
    time_bits=struct.unpack('<I',struct.pack('<f',time))[0]
    return (home/'openscreamer.rally.replays'/f'{time_bits:08x}-{name[:3].hex()}-{team}-{model}'/
            f'{prefix}{chr(65+replay)}.RPL')

def test(args,root,case,ids,times):
    game=root/'game';home=root/'home'
    game.mkdir();home.mkdir()
    for item in args.data.resolve().iterdir():
        if item.name.upper() not in ('CONFIG','REPLAYS'):
            (game/item.name).symlink_to(item)
    config=game/'CONFIG';config.mkdir()
    for item in (args.data/'CONFIG').resolve().iterdir():
        if item.name.upper()!='CHOICE.DAT':
            (config/item.name).symlink_to(item)
    category=0 if args.championship else 1
    group=(7*category+2)*4  # China, one lap
    prefix=f'REP0{category}2'
    disk=bytearray(crypt(race_profile(args.choice.read_bytes(),championship=args.championship),False))
    base=TABLES+300*group
    for i,(rid,time) in enumerate(zip(ids,times,strict=True)):
        struct.pack_into('<f',disk,base+i*4,time)
        disk[base+60+4*i:base+64+4*i]=b'OLD\0'
        struct.pack_into('<I',disk,base+120+4*i,rid)
        struct.pack_into('<I',disk,base+180+4*i,0)
        struct.pack_into('<I',disk,base+240+4*i,0)
    original=crypt(disk,True);(config/'CHOICE.DAT').write_bytes(original)
    previous=rows(disk,group)
    imported=game/'REPLAYS';imported.mkdir()
    imported_file=imported/f'{prefix}{chr(65+ids[-1])}.RPL'
    prior_file=args.replay.read_bytes()
    imported_file.write_bytes(prior_file)
    old=file_for(home,previous[-1],prefix);old.parent.mkdir(parents=True)
    old.write_bytes(prior_file)
    keys='DEEEEEQ' if args.championship else 'EEEERREQ'
    output=run(args.binary,game,home,['-res','low','-colors','256'],keys,root/'race.csv',args.controls.resolve())
    after=crypt((home/'openscreamer.rally.profile').read_bytes()[6140:-4],False)
    result=rows(after,group)
    if case=='slower':
        assert result==previous and 'Rally DOS recording:' not in output
        assert old.read_bytes()==prior_file
        selected=0;rank=None
    else:
        rank=next(i for i,r in enumerate(result) if r[1][:3]==b'MIL')
        assert result[:rank]+result[rank+1:]==previous[:-1]
        selected=result[rank][2]
        assert selected==min(set(range(1,16))-set(ids[:-1]))
        created=file_for(home,result[rank],prefix)
        assert created.is_file() and f'{created.name} rank={rank+1}' in output
        assert len(created.read_bytes())==724+32*struct.unpack_from('<I',created.read_bytes())[0]
        assert old.exists()==(case=='duplicate')
        if old.exists():assert old.read_bytes()==prior_file
    assert not list(home.rglob('*.tmp.*')) and imported_file.read_bytes()==prior_file
    assert (config/'CHOICE.DAT').read_bytes()==original
    return dict(replay_id=selected,rank=rank+1 if rank is not None else None,
                displaced_private_file_retained=old.exists(),original_preserved=True)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','data','controls','choice','replay','output'):
        parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--championship',action='store_true')
    args=parser.parse_args()
    fixtures={'gap':([2,1,4]+[0]*11+[3],[1.]+list(range(1800,1814))),
              'evict':(list(range(2,16))+[1],list(range(1800,1815))),
              'duplicate':(list(range(2,15))+[1,1],list(range(1800,1813))+[1900.,1900.]),
              'slower':(list(range(1,16)),list(range(1,16)))}
    report={}
    for case,(ids,times) in fixtures.items():
        with tempfile.TemporaryDirectory() as temp:
            report[case]=test(args,Path(temp),case,ids,times)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(report)
