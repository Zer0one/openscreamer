"""Exercise fresh DOS scores, first-use CHOICE.DAT import and ranked persistence through the game."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from rally_f0_choice import exercise
from verify_rally_record_menu import table_region

SIZE = 34048
OFFSET = 6140
TABLES = 0x9f4
MODE_CIRCUIT = 1 * 7 + 2  # Arcade, China
MENU = 'DDDDE' + 'D' * 8 + 'E'


def crypt(data, encode):
    words = []
    for i, (value,) in enumerate(struct.iter_unpack('<I', data)):
        shift = i * 0x1050c
        words.append((((value + shift) ^ i) if encode else ((value ^ i) - shift)) & 0xffffffff)
    return struct.pack(f'<{len(words)}I', *words)


def seed(original):
    data = bytearray(crypt(original, False))
    data[4:12] = b'DOS\0TWO\0'
    for offset, value in [(0, 1), (0x1c, 0), (0x24, 2), (0x28, 2), (0x40, 1), (0x50, 0),
                          (0x58, 0), (0x5c, 0), (0x60, 1), (0x64, 0), (0xc8+392, 1)]:
        struct.pack_into('<I', data, offset, value)
    for group in (MODE_CIRCUIT*4+1,84+MODE_CIRCUIT):
        start=TABLES+group*300
        for i in range(15):
            # Keep one faster and fourteen slower existing results, with distinct associations.
            struct.pack_into('<f',data,start+i*4,1. if i==0 else 1800.+i)
            for j,value in enumerate((f'{i:03d}'.encode()+b'\0',i+20,i%4,i%5),1):
                struct.pack_into('<4s' if j==1 else '<I',data,start+60*j+4*i,value)
    return crypt(data, True)


def rows(data,group):
    base=TABLES+group*300
    return list(zip(*(struct.unpack_from('<'+fmt*15,data,base+60*j)
                      for j,fmt in enumerate(('f','4s','I','I','I'))),strict=True))


def run_case(binary,data,fixture,original_defaults,options):
    with tempfile.TemporaryDirectory() as temp:
        root=Path(temp); home=root/'home'; home.mkdir()
        media=root/'game'; media.mkdir()
        for child in data.iterdir():
            if child.name.lower()!='config': (media/child.name).symlink_to(child)
        config=media/'config';config.mkdir()
        for child in (data/'CONFIG').iterdir():
            if child.name.lower()!='choice.dat':(config/child.name).symlink_to(child)
        original=config/'Choice.dat'
        target=home/'openscreamer.rally.profile'
        def boot(script,shots=False):
            env=dict(os.environ,OS_RALLY_MENU_SCRIPT=script,OS_RALLY_NAME_TRACE='1',OS_ONETHREAD='1',OS_NOINTRO='1',
                     OS_RALLY_FAST_RACE='1',SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy')
            if shots:
                capture=root/'capture';capture.mkdir(exist_ok=True)
                env['OS_RALLY_MENU_SCREENSHOTS']=str(capture)
            run=subprocess.run([binary,'-game','3','-data',media,'-home',home,*options],env=env,capture_output=True,
                               text=True,timeout=150)
            assert run.returncode==0,run.stderr[-900:]
            return run.stdout+run.stderr
        def stored():
            buf=target.read_bytes()
            assert len(buf)==SIZE+6144 and buf[:8]==b'OSRALLY4'
            return buf,crypt(buf[OFFSET:-4],False)
        boot('abcEQ')
        fresh=stored()[1]
        assert fresh[TABLES:TABLES+105*300]==original_defaults[TABLES:TABLES+105*300]
        target.unlink()
        # Use an unedited file from the DOSBox game first. Re-saving through Options
        # preserves all DOS bytes, including scores, replay IDs and unused fields.
        original.write_bytes(fixture)
        attempt=boot(MENU+'XQ')
        assert target.exists(),attempt[-3000:]
        assert stored()[0][OFFSET:-4]==fixture
        target.unlink()
        edited=seed(fixture)
        original.write_bytes(edited)
        boot(MENU+'XQ',True)
        ranked=table_region(sorted((root/'capture').glob('*-page4.ppm'))[0])
        header,before=stored()
        assert header[16:20]==b'DOS\0' and header[2248:2252]==b'TWO\0'
        assert struct.unpack_from('<I',header,44)==(1,) and struct.unpack_from('<2I',header,92)==(2,5)
        assert before==crypt(edited,False)
        # An existing standalone profile has precedence even if DOS settings change.
        original.write_bytes(fixture)
        boot('EEEERREQ')
        header,after=stored()
        assert header[16:20]==b'DOS\0'
        results={}
        expected=bytearray(before)
        for group in (MODE_CIRCUIT*4+1,84+MODE_CIRCUIT):
            old,new=rows(before,group),rows(after,group)
            assert new[1][1]==b'DOS\0' and 1.<new[1][0]<1800 and new==old[:1]+[new[1]]+old[1:14],new
            start=TABLES+group*300
            expected[start:start+300]=after[start:start+300]
            results[group]=new[1][0]
        assert after==expected and original.read_bytes()==fixture
        for p in (root/'capture').glob('*.ppm'):p.unlink()
        boot(MENU+'XQ',True)
        restarted=table_region(sorted((root/'capture').glob('*-page4.ppm'))[0])
        assert ranked!=restarted and after==stored()[1]
        return dict(fresh_groups=105,rows_per_group=15,imported_bytes=len(edited),race_results=results,
                    before_sha256=ranked,restart_sha256=restarted)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','data','fixture','output'):parser.add_argument('--'+key,type=Path,required=True)
    args=parser.parse_args();fixture=args.fixture.read_bytes()
    results={}
    for name,res,colour in [('rally','low','256'),('STARTH','high','256'),('START65L','low','65k'),
                            ('START65H','high','65k'),('rally-3dfx','high','3dfx')]:
        defaults={}
        exercise(name,fixture,lambda stage,data: defaults.update({stage:data}))
        for backend in (('metal','opengl') if colour=='3dfx' else ('metal',)):
            tag=name+'-'+backend
            options=['-res',res,'-backend',backend,'-renderer' if colour=='3dfx' else '-colors',colour]
            results[tag]=run_case(args.binary.resolve(),args.data.resolve(),fixture,defaults['defaults'],options)
            print(tag,results[tag],flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(dict(binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(),
                                          fixture_sha256=hashlib.sha256(fixture).hexdigest(),profiles=results),indent=2)+'\n')


if __name__=='__main__':
    main()
