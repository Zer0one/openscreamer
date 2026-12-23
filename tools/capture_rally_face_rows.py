"""Identify the actual car geometry and ordered face rows selected in a DOS race."""
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import re
import struct
import time
from capture_rally_attract_reference import arguments, original_session
from rally_f0_page_routes import read, profiles
from verify_rally_face_rows import direction
from verify_rally_menu_banks import member


def models():
    index = read('asset-index')['archives']
    catalogue = defaultdict(list)
    for archive, records in index.items():
        if not archive.startswith('GFX/CARS'):
            continue
        for entry in records['entries']:
            name = entry['name']
            if not name.endswith('.3DX'):
                continue
            data = member(archive[4:-4],name,index)
            blocks = struct.unpack_from('<I',data,20)[0]
            for bank in range(3):
                for which, start in enumerate(struct.unpack_from(f'<{blocks}I',data,24+52*bank)):
                    if start and which == 0:
                        catalogue[data[start+40:start+104]].append(
                            (f'{archive}/{name}',bank,which,data,start))
    return catalogue


def main():
    parser = arguments()
    args = parser.parse_args()
    if args.exe!='STRT3FX':
        parser.error('The live race and face selector anchors are for STRT3FX.')
    catalogue = models()
    image = Path(profiles['rally-3dfx']['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles['rally-3dfx']['image_sha256']
    selector, race = 0x81eac, 0xbb69f
    assert image[selector:selector+2]==bytes.fromhex('8b35')
    records = []
    with original_session(args) as (cmd,tmp):
        def memory(at, count):
            assert '0 inaccessible' in cmd(f'EXEC REFREAD {at:x} {count:x} ROW.BIN')
            raw = (tmp/'ROW.BIN').read_bytes()
            assert len(raw)==count
            return raw
        def regs(names):
            rows = re.findall(r'(?mi)^([0-9a-f]+(?: [0-9a-f]+)*)\s*$',cmd('EXEC EV '+names))
            return [int(v,16) for v in rows[-1].split()] if rows else []
        for _ in range(160):
            time.sleep(.12)
            if regs('CS EIP')[:1]!=[0x160]:
                continue
            cmd('BREAK')
            ram = memory(0x100000,0x280000)
            base = next((0x100000+i for i in range(0,0x200000,4096)
                         if ram[i+selector+6:i+selector+80]==image[selector+6:selector+80]),None)
            if base:
                break
            cmd('EXEC RUN')
        else:
            raise RuntimeError('STRT3FX image not found')
        def visit(site, timeout=8):
            pc = base+site
            cmd('EXEC BPDEL *');cmd(f'EXEC BP 160:{pc:x}');cmd('EXEC RUN')
            until = time.monotonic() + timeout
            while regs('CS EIP') != [0x160,pc]:
                if time.monotonic()>until:
                    raise TimeoutError(hex(site))
                time.sleep(.01)
        slot = base+struct.unpack_from('<I',image,selector+2)[0]
        visit(race,55)
        seen = set()
        for _ in range(400):
            visit(selector)
            block, = struct.unpack('<I',memory(slot,4))
            signature = memory(block+40,64)
            if signature not in catalogue:
                continue
            x,y,z = (v if v<0x80000000 else v-0x100000000 for v in regs('EAX EBX ECX'))
            view = direction(x,y,z)
            visit(selector+0x58)
            actual, address = regs('EAX ESI')
            assert actual==view and address==block+struct.unpack_from('<I',signature,4*view)[0]
            matches=[]
            first = catalogue[signature][0]
            offset = first[4] + address-block
            pos = offset
            while struct.unpack_from('<h',first[3],pos)[0]>0:pos+=2
            live = memory(address,pos-offset+2)
            for name,bank,which,data,start in catalogue[signature]:
                offset = start + address-block
                if data[offset:offset+len(live)]==live:matches.append((name,bank,which))
            assert matches
            identity=(signature,view)
            if identity in seen:
                continue
            seen.add(identity)
            authored = [v[0] for v in struct.iter_unpack('<h',live)][:-1]
            visit(0x78e77)
            packets = memory(base+0x67088,8*len(authored)+4)
            submitted = []
            for off in range(0,len(packets),8):
                if struct.unpack_from('<i',packets,off)[0]==-1:
                    break
                face, = struct.unpack_from('<I',packets,off+4)
                submitted.append(face-block)
            else:
                raise AssertionError('Unterminated visible face list')
            positions = [authored.index(face) for face in submitted]
            assert positions==sorted(set(positions))
            records.append(dict(models=matches,eye=[x,y,z],sector=view,
                                authored=authored,submitted=submitted))
            if len(records)>=16:break
        if not records:raise RuntimeError('No vehicle face list reached')
    (args.output/'face-rows.json').write_text(json.dumps(records,indent=2)+'\n')
    print(len(records),'distinct car block and view combinations;',len({r['sector'] for r in records}),'sectors')


if __name__=='__main__':
    main()
