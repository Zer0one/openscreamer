"""Read the indexed race colour table immediately after both original generators."""
import hashlib
import json
import re
import struct
import time
from pathlib import Path

from capture_rally_attract_reference import arguments, original_session
from rally_f0_page_routes import profiles


def main():
    parser = arguments()
    args = parser.parse_args()
    if args.exe!='STARTL':parser.error('The pinned race caller is STARTL.')
    image = Path(profiles['rally']['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles['rally']['image_sha256']
    start,done = 0x26b67,0x26b76
    assert image[start]==image[done-5]==0xe8
    with original_session(args) as (cmd,tmp):
        def read(at,count):
            assert '0 inaccessible' in cmd(f'EXEC REFREAD {at:x} {count:x} DATA.BIN')
            buf=(tmp/'DATA.BIN').read_bytes()
            assert len(buf)==count
            return buf
        def regs(names):
            reply=cmd('EXEC EV '+names)
            rows=re.findall(r'(?mi)^([0-9a-f]+(?: [0-9a-f]+)*)\s*$',reply)
            return [int(v,16) for v in rows[-1].split()] if rows else []
        for _ in range(160):
            time.sleep(.12)
            if regs('CS EIP')[:1]!=[0x160]:continue
            cmd('BREAK')
            ram=read(0x100000,0x280000)
            base=next((0x100000+n for n in range(0,0x200000,4096)
                       if ram[n+start:n+start+5]==image[start:start+5]
                       and ram[n+done-5:n+done]==image[done-5:done]),None)
            if base:break
            cmd('EXEC RUN')
        else:raise RuntimeError('DOS image not found')
        def visit(site):
            cmd('EXEC BPDEL *');cmd(f'EXEC BP 160:{base+site:x}');cmd('EXEC RUN')
            deadline=time.monotonic()+45
            while regs('CS EIP')!=[0x160,base+site]:
                if time.monotonic()>deadline:raise TimeoutError(hex(site))
                time.sleep(.08)
        visit(start)
        pal,r,g,b,sp=regs('EAX EDX EBX ECX ESP')
        dust=struct.unpack('<3i',read(sp,12))
        dac=read(pal,768)
        visit(done)
        baseptr,=struct.unpack('<I',read(base+0xbdc10,4))
        table=read(baseptr,112*256)
        (args.output/'race.col').write_bytes(dac)
        (args.output/'race.smg').write_bytes(table)
        info=dict(smoke=[r,g,b],dust=dust,palette_sha256=hashlib.sha256(dac).hexdigest(),
                  table_sha256=hashlib.sha256(table).hexdigest(),before=hex(start),after=hex(done))
        (args.output/'capture.json').write_text(json.dumps(info,indent=2)+'\n')
        print(info)

if __name__=='__main__':
    main()
