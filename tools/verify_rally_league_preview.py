"""Compare the five Championship preview callbacks, modal shading and app navigation."""
import argparse
from array import array
import ctypes
import hashlib
from itertools import product
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import zlib

from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_ESI, UC_X86_REG_ESP
from rally_f0_page_routes import decode, profiles, read, stack
from rally_f0_replays import Original, u32
from verify_rally_menu_banks import LOADERS


class Dialog(ctypes.Structure):
    _fields_ = [('question', ctypes.c_int), ('answer', ctypes.c_int)]


def compare_events(name, native):
    image = Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest() == profiles[name]['image_sha256']
    pages = read('menu-slot-variants')[name]['page_pointer_correspondences']
    def address(key):
        return int(pages[key]['entry'], 16)
    entry, league, garage = map(address, ('0x33f4c', '0x382d8', '0x31ff4'))
    ops = list(decode.disasm(image[entry:entry+2600], entry))
    def find(mnemonic, operands):
        return next(i for i, op in enumerate(ops) if op.mnemonic == mnemonic and op.op_str == operands)
    def slot(i, operand):
        return ops[i].operands[operand].mem.disp
    start = find('cmp', 'eax, 8') - 1
    end = ops[find('cmp', 'eax, 0x10')+1].operands[0].imm
    branch = find('cmp', 'eax, 0x20')
    league_jump = find('mov', 'ecx, '+hex(league))
    question = next(op.operands[0].mem.disp for op in ops[league_jump:league_jump+12]
                    if op.mnemonic == 'mov' and op.op_str.endswith('], 1'))
    sound = next(op.operands[0].imm for op in ops[find('mov','edx, 0xd'):] if op.mnemonic == 'call')
    uc = Original.from_image(image, {}).machine
    uc.mem_write(sound, b'\xc2\x08\x00')
    event, round_slot, mode, page = slot(start, 1), slot(branch+2, 0), slot(branch+4, 1), slot(league_jump+2, 0)
    count = 0
    for rnd, opened, answer, key in product(range(7), (0, 1), (0, 1), (0,1,2,4,8,12,16,32)):
        for addr, value in ((event,key),(round_slot,rnd),(question,opened),(mode,0),(page,0)):
            uc.mem_write(addr, u32(value))
        uc.reg_write(UC_X86_REG_ESI, answer)
        uc.reg_write(UC_X86_REG_ESP, stack+0x8000)
        uc.reg_write(UC_X86_REG_EBP, 2)
        uc.emu_start(ops[start].address, end, count=128)
        get = lambda addr: int.from_bytes(uc.mem_read(addr,4),'little')
        dialog = Dialog(opened,answer)
        action = native(ctypes.byref(dialog),rnd,key)
        assert ([0,garage,league][action],dialog.question,dialog.answer) == (
            get(page),get(question),uc.reg_read(UC_X86_REG_ESI)), (name,rnd,opened,answer,key)
        count += 1
    return dict(callback=hex(entry),cases=count)


def route(binary, data, reference, tmp, res, colours, backend, edition):
    home = tmp/(edition+'-'+backend)
    home.mkdir()
    shots = home/'shots'
    shots.mkdir()
    flags = ['-renderer',colours] if colours=='3dfx' else ['-colors',colours]
    cmd = [binary,'-game','3','-data',data,'-home',home,'-res',res,'-backend',backend,*flags]
    env = dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
               OS_NOINTRO='1',OS_RALLY_NAME_TRACE='1')
    def boot(keys, **extra):
        run = subprocess.run(cmd,env=dict(env,OS_RALLY_MENU_SCRIPT=keys,**extra),capture_output=True,
                             text=True,check=True,timeout=60)
        return [int(x) for x in re.findall(r'Rally name route: page=(\d+)',run.stdout)]
    boot('abcEQ')
    profile = home/'openscreamer.rally.profile'
    saved = bytearray(profile.read_bytes())
    for rnd in (0,1):
        struct.pack_into('<2I',saved,92,1,4)
        struct.pack_into('<8I',saved,116,1,1,rnd,0,0,1,0,1)
        struct.pack_into('<I',saved,len(saved)-4,zlib.crc32(saved[:-4]))
        profile.write_bytes(saved)
        # Later round: dismiss the default No, cancel Yes with Esc, then confirm Yes.
        keys = 'DDEXQ' if rnd==0 else 'DDEXEXLXXEXQ'
        pages = boot(keys,OS_RALLY_UTILITY_FIXTURE='1',OS_RALLY_MENU_SCREENSHOTS=str(shots))
        assert pages[:3]==[3,11,10], (edition,rnd,pages)
        if rnd==1:
            meta = json.loads((reference/edition/'preview.json').read_text())['captures']['dialog']
            expected=array('H',(reference/edition/'dialog/dos.rgb565').read_bytes())
            shade=array('H',(reference/edition/'after/dos.rgb565').read_bytes())
            # Compare opaque glyphs, independent of the rotating scene and blink phase.
            raw=(shots/'004-page11.ppm').read_bytes()
            _,size,_,rgb=raw.split(b'\n',3)
            w,h=map(int,size.split())
            assert (w,h)==(meta['width'],meta['height'])
            pixels = [i for i,(before,after) in enumerate(zip(shade,expected))
                      if before!=after and i//w < 110*h//200]
            assert pixels
            def word(i):
                r,g,b=rgb[3*i:3*i+3]
                return (r>>3)<<11 | (g>>2)<<5 | b>>3
            matches=sum(word(i)==expected[i] for i in pixels)
            print(edition,backend,'dialog glyphs',matches,len(pixels),flush=True)
            if colours=='3dfx':
                assert matches >= len(pixels)*0.99
            else:
                assert matches == len(pixels)
            dest=reference.parent/'league-preview-native'/(edition+'-'+backend)
            dest.mkdir(exist_ok=True,parents=True)
            (dest/'dialog.ppm').write_bytes(raw)
            return dict(size=[w,h],heading_pixels=len(pixels),heading_exact=matches,
                        sha256=hashlib.sha256(raw).hexdigest(),round_one_route=pages)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','data','reference','output','build'):
        parser.add_argument('--'+key,type=Path,required=True)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as d:
        tmp=Path(d)
        lib=tmp/'scene.dylib'
        subprocess.run(['cc','-Iport/src','-dynamiclib','-O2','port/src/screamerrally/sr_menu_scene.c','-o',lib],check=True)
        native=ctypes.CDLL(str(lib)).rally_league_preview_event
        native.argtypes=[ctypes.POINTER(Dialog),ctypes.c_int,ctypes.c_uint]
        report={'events':{},'routes':{},'binary_sha256':hashlib.sha256(args.binary.read_bytes()).hexdigest()}
        for name in LOADERS:
            report['events'][name]=compare_events(name,native)
            edi={'rally':'STARTL','rally-3dfx':'STRT3FX'}.get(name,name)
            res='low' if edi in ('STARTL','START65L') else 'high'
            colours='3dfx' if edi=='STRT3FX' else '65k' if '65' in edi else '256'
            before,after=(args.reference/edi/site/'dos.rgb565' for site in ('before','after'))
            if colours!='3dfx':
                words=array('H',before.read_bytes())
                shaded=array('H',((c>>11)*3//5<<11 | (c>>5&63)*3//5<<5 | (c&31)*3//5 for c in words))
                assert shaded.tobytes()==after.read_bytes(),edi
            for backend in ('metal','opengl') if colours=='3dfx' else ('metal',):
                if colours=='3dfx':
                    subprocess.run([args.build/'os_render_3dfx_test',backend,'--menu-shade',before,after],check=True)
                report['routes'][edi+'-'+backend]=route(args.binary.resolve(),args.data.resolve(),
                                                        args.reference,tmp,res,colours,backend,edi)
        args.output.parent.mkdir(exist_ok=True,parents=True)
        args.output.write_text(json.dumps(report,indent=2)+'\n')
