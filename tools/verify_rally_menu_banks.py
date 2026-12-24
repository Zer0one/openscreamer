"""Verify Rally's menu bank selectors and the indexed DOS-to-RGB565 lookup."""
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from lzw import lzw_decode
from rally_f0_material_selectors import CONTENT
from rally_f0_page_routes import decode, directory, profiles, read, stack
from rally_f0_replays import Original, u32


LOADERS = {
    'rally': 0x39650, 'STARTH': 0x39a5c, 'START65L': 0x3a338,
    'START65H': 0x3a750, 'rally-3dfx': 0x4a918,
}
FORMATS = {'menu%c%c.dat', 'cars%c0%c.dat', 'envm%c%c.dat', 'logo%c.dat', 'maps%c.dat'}


def member(archive, name, index):
    key = 'GFX/' + archive + '.DAT'
    raw = (CONTENT/key).read_bytes()
    assert hashlib.sha256(raw).hexdigest() == index[key]['sha256']
    row = next(m for m in index[key]['entries'] if m['name'] == name)
    packed = raw[row['offset']:row['offset']+row['stored']]
    return lzw_decode(packed, expected=row['uncompressed']) if row['method'] else packed


def bank_arguments(name, image):
    routine = next(row for row in read(name+'-census') if int(row['entry'],16)==LOADERS[name])
    strings = {int(s['address'],16):s['text'].split('\\')[-1] for s in routine['original_strings']
               if '\\gfx\\' in s['text']}
    selected = {}
    for r in routine['body_ranges']:
        a,b = int(r['start'],16), int(r['end'],16)
        ops = list(decode.disasm(image[a:b+1],a))
        for j,op in enumerate(ops):
            if op.mnemonic!='push' or not op.op_str.startswith('0x'):
                continue
            fmt = strings.get(op.operands[0].imm)
            if fmt not in FORMATS:
                continue
            # Watcom pushes the final format argument first, then the game root.
            pushed = [p for p in ops[max(0,j-6):j-1] if p.mnemonic=='push'
                      and p.op_str in ('0x31','0x32')]
            assert len(pushed)==1,(name,fmt,hex(op.address))
            selected.setdefault(fmt,[]).append(chr(pushed[0].operands[0].imm))
    expected = '1' if name in ('rally','STARTH') else '2'
    assert set(selected)==FORMATS and all(set(v)=={expected} for v in selected.values())
    return selected


PAGE_PALETTES = {'0x30610':'logo2','0x31ff4':'map3','0x333dc':'map3','0x33f4c':'maps',
                 '0x34658':'maps','0x35b14':'map3','0x38a44':'logo2'}


def page_palettes(name,image):
    pages=read('menu-slot-variants')[name]['page_pointer_correspondences']
    result={}
    target=None
    for base,palette in PAGE_PALETTES.items():
        entry=int(pages[base]['entry'],16)
        # Some catalogue entries are split across separate Watcom blocks.
        # The report palette is set only when its cup presentation begins.
        limit=entry+(0x500 if base=='0x38a44' else 0x160)
        calls=[]
        for op in decode.disasm(image[entry:limit],entry):
            if op.mnemonic!='mov' or not op.op_str.startswith('eax, 0x'):continue
            address=op.operands[1].imm
            if image[address:address+len(palette)+1]!=palette.encode()+b'\0':continue
            call=next(q for q in decode.disasm(image[op.address+op.size:op.address+48],op.address+op.size)
                      if q.mnemonic=='call')
            calls.append(call)
        call,=calls
        if target is None:target=call.operands[0].imm
        assert target==call.operands[0].imm
        result[base]=dict(original=hex(entry),call=hex(call.address),palette=palette)
    ops=list(decode.disasm(image[target:target+130],target))
    end=next(i for i,op in enumerate(ops) if op.mnemonic=='ret')
    calls=[op for op in ops[:end] if op.mnemonic=='call']
    indexed=name in ('rally','STARTH')
    if indexed:
        assert len(calls)==5 and any(op.mnemonic=='push' and op.operands[0].type==2 and
            image[op.operands[0].imm:op.operands[0].imm+7]==b'%s.COL\0' for op in ops[:end])
    else:
        assert not calls and all(op.mnemonic in ('push','pop','mov','sub') for op in ops[:end])
    return dict(pages=result,service=hex(target),reads_col=indexed)

def main():
    archives = read('asset-index')['archives']
    palettes = {a+'/'+n:member(a,n,archives) for a,n in
                [('LOGO1','LOGO.COL'),('LOGO1','LOGO2.COL'),('MENU11','MAP1.COL'),
                 ('MENU11','MAP3.COL'),('MAPS1','MAPS.COL')]}
    report = {}
    with tempfile.TemporaryDirectory() as tmp:
        lib = Path(tmp)/'menu.dylib'
        subprocess.run(['cc','-Iport/src','-shared','-fPIC','port/src/screamerrally/sr_menu_scene.c','-o',str(lib)],check=True)
        convert = ctypes.CDLL(str(lib)).rally_menu_palette565
        convert.argtypes = [ctypes.POINTER(ctypes.c_uint16),ctypes.POINTER(ctypes.c_uint8)]
        convert.restype = None
        for name in LOADERS:
            image = Path(profiles[name]['image']).read_bytes()
            assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
            row = report[name] = {'archive_arguments':bank_arguments(name,image),
                                  'page_palettes':page_palettes(name,image)}
            if name not in ('rally','STARTH'):
                continue
            original = Original.from_image(image,{})
            start = 0x43836 if name=='rally' else 0x43c42
            ops = list(decode.disasm(image[start:start+112],start))
            pointer = next(i.operands[1].mem.disp for i in ops if i.mnemonic=='mov'
                           and i.op_str.startswith('ebx, dword ptr [0x'))
            table = stack+0x3000
            original.machine.mem_write(pointer,u32(table))
            results = {}
            for label,dac in palettes.items():
                assert len(dac)==768
                original.machine.mem_write(stack+0x1000,dac)
                original.run(start,stack+0x1000,0)
                dos = struct.unpack('<256I',original.machine.mem_read(table,1024))
                native = (ctypes.c_uint16*256)()
                convert(native,(ctypes.c_uint8*768).from_buffer_copy(dac))
                assert all(a==b|(b<<16) for a,b in zip(dos,native)),(name,label)
                results[label] = len(dos)
            row['rgb565_entries'] = results
    (directory/'menu-bank-palettes.json').write_text(json.dumps(report,indent=2)+'\n')
    for name,row in report.items():
        print(name,len(row['archive_arguments']),'archive formats,',
              sum(row.get('rgb565_entries',{}).values()),'palette entries')


if __name__=='__main__':
    main()
