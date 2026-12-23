"""Write a live STARTL race through each original writer, then select its file by rank after restarting the port."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from rally_f0_replays import NAME, ROOT, TEMP, Original, indexed, match, u32
from verify_rally_dos_profile_routes import MENU, TABLES, crypt


def original_file(edition, capture):
    original = Original(edition)
    fields = {}
    writer = match(original, indexed('rally'), 0x29f14, fields)
    calls = [int(s, 16) for s in original.functions[writer]['calls']]
    for addr, label in [(calls[1], 'open'), (calls[-2], 'write'), (calls[-1], 'close')]:
        original.intercept(addr, label)
    machine = original.machine
    count, pilot = struct.unpack_from('<II', capture)
    mode, = struct.unpack_from('<I', capture, 344+0x120)
    assert mode in (1,2,4)
    buffer = 0x600000
    capacity = 93750
    machine.mem_map(buffer,(capacity*32+4095)&~4095)
    assert len(capture) == 724 + 32 * count and pilot in ((0,1) if mode==4 else (0,))
    machine.mem_write(fields[0x120720], ROOT + bytes(1))
    machine.mem_write(NAME, b'temp\0')
    for addr, data in [(0x135a34, u32(count)), (0x1207f8, u32(pilot)), (0x132a28, u32(mode)),
                       (0x135a14, u32(buffer)), (0x135a18, u32(buffer+capacity*16)),
                       (0x128f1c, capture[8:176]), (0x128fdc, capture[176:344]), (0x132a84, capture[344:724])]:
        machine.mem_write(fields[addr], data)
    machine.mem_write(buffer+(capacity*16 if mode==4 else 0), capture[724:])
    assert original.run(writer, NAME, 0) == 0
    result = bytes(original.files[TEMP.lower()])
    assert result == capture
    reader = match(original, indexed('rally'), 0x2a024, fields)
    read_calls = original.functions[reader]['calls']
    original.intercept(int(read_calls[2],16),'read')
    machine.mem_write(fields[0x135a24], u32(capacity))
    machine.mem_write(fields[0x132a68], u32(1))
    machine.mem_write(buffer,bytes(32*count))
    assert original.run(reader, NAME, 1) == 0
    assert machine.mem_read(fields[0x135a30],4) == u32(count)
    assert machine.mem_read(buffer,count*32) == capture[724:]
    return result


def boot(binary, media, home, keys, flags):
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_ONETHREAD='1',
               OS_NOINTRO='1', OS_RALLY_MENU_SCRIPT=keys, OS_RALLY_NAME_TRACE='1', OS_RALLY_FAST_RACE='1')
    proc = subprocess.run([binary, '-game','3','-home',home,'-data',media,*flags], env=env,
                          capture_output=True, text=True, timeout=90)
    assert proc.returncode == 0, (proc.stdout[-2500:], proc.stderr[-900:])
    return proc.stdout + proc.stderr


def main(args):
    capture = args.capture.read_bytes()
    count, = struct.unpack_from('<I', capture)
    result = {name: hashlib.sha256(original_file(name,capture)).hexdigest()
              for name in ('rally','STARTH','START65L','START65H','rally-3dfx')}
    assert len(set(result.values())) == 1
    print('All five DOS writers matched the captured recording.', flush=True)
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        media = root/'media'
        media.mkdir()
        for child in args.data.resolve().iterdir():
            if child.name.upper() not in ('CONFIG', 'REPLAYS'):
                (media/child.name).symlink_to(child)
        config = media/'CONFIG'
        config.mkdir()
        for child in (args.data/'CONFIG').resolve().iterdir():
            if child.name.upper() != 'CHOICE.DAT':
                (config/child.name).symlink_to(child)
        disk = bytearray(crypt(args.choice.read_bytes(),False))
        circuit,=struct.unpack_from('<I',capture,344+4)
        race_mode,=struct.unpack_from('<I',capture,344+0x120)
        assert race_mode in (1,2)
        category=1 if race_mode==1 else 0
        laps,=struct.unpack_from('<I',capture,344+0x158)
        length=(1,3,5,10).index(args.table_laps or laps)
        assert args.table_laps is None or category==0,'Only Championship has independent table and race lengths'
        filter_track=(2,3,4,5,1,0,6).index(circuit)
        basename=f'REP{length}{category}{circuit}D.RPL'
        for offset,value in [(0x58,0),(0x5c,1-category),(0x60,length),(0x64,filter_track)]:
            struct.pack_into('<I',disk,offset,value)
        group=(7*category+circuit)*4+length
        struct.pack_into('<2I',disk,TABLES+group*300+120,0,3)
        (config/'CHOICE.DAT').write_bytes(crypt(disk,True))
        directory=media/'replays'
        directory.mkdir()
        file=directory/basename.lower()
        routes={}
        for resolution,colour,backend in [(r,c,'metal') for c in ('256','65k') for r in ('low','high')]+[('high','3dfx',b) for b in ('metal','opengl')]:
            key=f'{resolution}-{colour}-{backend}'
            flags=['-res',resolution,'-backend',backend,*(['-renderer',colour] if colour=='3dfx' else ['-colors',colour])]
            home=root/key
            home.mkdir()
            file.write_bytes(capture)
            boot(args.binary,media,home,MENU+'XQ',flags)
            profile=home/'openscreamer.rally.profile'
            before=profile.read_bytes()
            keys=MENU+'RRRRDE' + 'RRRRDEQ'
            output=boot(args.binary,media,home,keys,flags)
            expected=f'{basename} consumed={count-1} records={count}'
            assert output.count(expected)==2,(expected,output[-1600:])
            assert output.count("Rally name route: page=4 ")==3
            assert f'Rally driving: track={circuit+1}' in output and profile.read_bytes()==before
            # The other rank has no ID. A truncated file cannot start playback.
            assert 'Rally driving:' not in boot(args.binary,media,home,MENU+'RRRREQ',flags)
            file.write_bytes(capture[:-1])
            assert 'Rally driving:' not in boot(args.binary,media,home,keys,flags)
            assert profile.read_bytes()==before
            routes[key]=dict(filename=file.name,rank=2,frames=count-1,consecutive_plays=2,
                             race_laps=laps,table_laps=(1,3,5,10)[length])
            print(key, expected,flush=True)
    args.output.write_text(json.dumps(dict(writers=result,routes=routes),indent=2)+'\n')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','data','choice','capture','output'):
        parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--table-laps',type=int,choices=(1,3,5,10),help='Championship high-score length filter')
    main(parser.parse_args())
