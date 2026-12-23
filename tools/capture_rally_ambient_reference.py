"""Read the completed ambient source records from the original opening race, before audio playback."""
import hashlib
import json
import re
import struct
import time
from pathlib import Path

from capture_rally_attract_reference import arguments, original_session
from rally_f0_page_routes import decode, read
from rally_f0_replays import Original, indexed, match, profiles


def main():
    args = arguments().parse_args()
    name = {'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    original = Original(name)
    fields = {}
    entry = match(original,indexed('rally'),0x28ce4,fields)
    tick = match(original,indexed('rally'),0x24e38,fields)
    image = Path(profiles[name]['image']).read_bytes()
    # The loop has completed all @ records at this instruction boundary.
    site = entry+0x28e1b-0x28ce4
    assert image[site:site+2] == bytes.fromhex('31f6') or image[site:site+2] == bytes.fromhex('33f6')
    with original_session(args) as (cmd,tmp):
        def memory(addr,size):
            response = cmd(f'EXEC REFREAD {addr:x} {size:x} ANIM.BIN')
            assert '0 inaccessible' in response, response
            data = (tmp/'ANIM.BIN').read_bytes()
            assert len(data)==size
            return data

        def pc():
            rows = re.findall(r'(?mi)^([0-9a-f]+ [0-9a-f]+)\s*$', cmd('EXEC EV CS EIP'))
            return tuple(int(v,16) for v in rows[-1].split()) if rows else ()

        base = None
        for _ in range(100):
            time.sleep(.15)
            if pc()[:1] != (0x160,):
                continue
            cmd('BREAK')
            mem = memory(0x100000,0x280000)
            possible = [i+0x100000 for i in range(0,0x200000,4096)
                        if mem[i+entry:i+entry+12] == image[entry:entry+12]
                        and mem[i+site:i+site+2] == image[site:site+2]]
            if len(possible)==1:
                base = possible[0]
                break
            cmd('EXEC RUN')
        assert base is not None, 'guest image load'
        cmd(f'EXEC BP 160:{base+site:x}')
        cmd(f'EXEC BP 160:{base+tick:x}')
        cmd('EXEC RUN')
        deadline = time.monotonic()+60
        while pc() not in ((0x160,base+site),(0x160,base+tick)):
            if time.monotonic()>deadline:
                raise TimeoutError(('Original ambient source initialization',pc(),hex(base)))
            time.sleep(.1)
        # Read the relocated live operands for the count, first record and channel table.
        def operand(offset):
            return struct.unpack('<I',memory(base+entry+offset-0x28ce4,4))[0]
        total, = struct.unpack('<I',memory(operand(0x28d0c),4))
        assert 0 < total <= 40
        records = memory(operand(0x28d1c),total*76)
        table = memory(operand(0x28d71),40*12)
        rows = []
        for i in range(total):
            at = 76*i
            assert records[at] == ord('@')
            slot,lap,sample = struct.unpack_from('<3i',records,at+0x1c)
            position = struct.unpack_from('<3i',records,at+0x30)
            pointers = struct.unpack_from('<3I',table,12*slot)
            raw = [memory(ptr+12,4).hex() for ptr in pointers]
            rows.append(dict(slot=slot,lap=lap,sample=sample,position=position,
                             pointers=pointers,source_float_hex=raw))
        demo = int(read('menu-slot-variants')[name]['page_pointer_correspondences']['0x31e44']['entry'],16)
        ops = list(decode.disasm(image[demo:demo+300],demo))
        def live_field(op, index=False):
            displacement=op.disp_offset if op.disp_size else op.imm_offset
            address, = struct.unpack('<I',memory(base+op.address+displacement,4))
            return list(struct.unpack('<7i',memory(address,28))) if index else struct.unpack('<i',memory(address,4))[0]
        demo_state = dict(index=live_field(ops[18]),table=live_field(ops[21],True),
                          entrants=live_field(ops[22]),track=live_field(ops[23]),
                          difficulty=live_field(ops[25]),mode=live_field(ops[31]))
        report = dict(demo=demo_state,exe=args.exe, image_sha256=hashlib.sha256(image).hexdigest(),
                      guest_base=hex(base),entry=hex(entry),rows=rows)
        (args.output/'ambient.json').write_text(json.dumps(report,indent=2)+'\n')
        print(args.exe,total,[(r['slot'],r['position']) for r in rows],flush=True)


if __name__=='__main__':
    main()
