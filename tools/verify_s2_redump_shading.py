"""Compare the S2 England race lookup with the two original generators on Redump."""
import hashlib
import json
from pathlib import Path
import struct

from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,
                              UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP)
from compare_s2_redump_code import exe_files
from rally_f0_page_routes import decode, directory, stack
from rally_f0_replays import Original, STOP, u32
from unle import apply_fixups, materialize, parse_le


def generate_tables(image, base, highlight, palette, smoke, dust):
    uc = Original.from_image(image,{}).machine
    smg, dac, sp = stack+0x1000, stack+0xb000, stack+0xd000
    uc.mem_write(dac,palette)
    ops = list(decode.disasm(image[base:base+241],base))
    slots = {op.operands[1].mem.disp for op in ops if op.mnemonic=='mov'
             and op.op_str.startswith('edx, dword ptr [0x')}
    first = next(op.operands[1].mem.disp for op in ops if op.mnemonic=='mov'
                 and op.op_str.startswith('edx, dword ptr [0x'))
    [depth] = slots-{first}
    uc.mem_write(first,u32(smg));uc.mem_write(depth,u32(0))
    for entry in (base,highlight):
        uc.mem_write(sp,struct.pack('<4I',STOP,*dust))
        for reg,val in ((UC_X86_REG_ESP,sp),(UC_X86_REG_EAX,dac),(UC_X86_REG_EDX,smoke[0]),
                        (UC_X86_REG_EBX,smoke[1]),(UC_X86_REG_ECX,smoke[2])):
            uc.reg_write(reg,val)
        uc.emu_start(entry,STOP,count=700_000_000)
        assert uc.reg_read(UC_X86_REG_EIP)==STOP
    return uc.mem_read(smg,112*256)


def main():
    media = directory/'s2-redump'
    native = directory/'208-s2'
    palette = (native/'race.col').read_bytes()
    expected = (native/'race.smg').read_bytes()
    assert len(expected)==112*256 and len(palette)==768
    candidates = json.loads((media/'routine-correspondences.json').read_text())['images']
    report = {}
    for path in sorted(media.glob('Screamer 2 *.json')):
        disc = json.loads(path.read_text())
        manifest = {e['iso_path']:e for e in disc['executables']}
        if all(e['md5'] in report for e in manifest.values()):
            continue
        for side,blob in exe_files(disc['archive'],disc['data_track']):
            key = hashlib.md5(blob).hexdigest()
            assert hashlib.sha256(blob).hexdigest()==manifest[side]['sha256']
            if key in report:continue
            header,objects = parse_le(blob)
            image = materialize(blob,header,objects)
            apply_fixups(blob,header,objects,image)
            record = candidates[key]
            assert hashlib.sha256(image).hexdigest()==record['image_sha256']
            base,highlight = [int(record['matches'][hex(n)][0],16) for n in (0x50452,0x5081e)]
            actual = generate_tables(bytes(image),base,highlight,palette,(225,225,225),(52,149,54))
            differences = [(i//256,i%256,a,b) for i,(a,b) in enumerate(zip(actual,expected)) if a!=b]
            report[key] = dict(entries=len(actual),mismatches=differences,
                               original_sha256=hashlib.sha256(actual).hexdigest())
            print(key,len(differences),'differences',differences[:3],flush=True)
    assert report.keys()==candidates.keys()
    (media/'colour-table-runs.json').write_text(json.dumps(report,indent=2)+'\n')
    assert all(not row['mismatches'] for row in report.values())


if __name__=='__main__':
    main()
