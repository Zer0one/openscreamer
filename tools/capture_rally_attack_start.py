"""Read the fresh Time Attack grid of Italian STARTL after navigating its own menus in DOSBox-X."""
import json
import re
import struct
import time

from capture_rally_attract_reference import arguments, original_session


def main():
    parser = arguments()
    args = parser.parse_args()
    if args.exe != 'STARTL':
        parser.error('The debugger sites in this probe belong to Italian STARTL.')
    with original_session(args) as (cmd, tmp):
        def read(addr, size):
            assert '0 inaccessible' in cmd(f'EXEC REFREAD {addr:x} {size:x} DATA.BIN')
            return (tmp/'DATA.BIN').read_bytes()

        def uint(addr):
            return int.from_bytes(read(addr,4),'little')

        def key(k):
            cmd(f'EXEC REFKEY {k} 1')
            time.sleep(.17)
            cmd(f'EXEC REFKEY {k} 0')
            time.sleep(.30)

        def here(pc):
            return f'\n160 {base+pc:x}\n' in cmd('EXEC EV CS EIP')

        def arm(pc):
            cmd('EXEC BPDEL *')
            cmd(f'EXEC BP 160:{base+pc:x}')
            cmd('EXEC RUN')

        def resume():
            cmd('EXEC BPDEL *')
            cmd('EXEC RUN')

        def visit(pc, keys=()):
            arm(pc)
            for k in keys:
                key(k)
            end = time.monotonic()+25
            while not here(pc):
                assert time.monotonic()<end, hex(pc)
                time.sleep(.08)

        base = None
        until = time.monotonic()+25
        while base is None:
            assert time.monotonic()<until
            time.sleep(.3)
            if '\n160 ' not in cmd('EXEC EV CS EIP'):
                continue
            cmd('BREAK')
            block=read(0x100000,0x280000)
            at=0x2fb4f
            signature=bytes.fromhex('5789c8c1e902f2a58ac880e103f2a4')
            for page in range(0,0x200000,4096):
                if block[page+at:page+at+len(signature)]==signature:
                    base=0x100000+page
                    break
            if base is None:
                cmd('EXEC RUN')
        active=uint(base+0x30a3e)
        visit(0x2f6ec)
        resume()
        time.sleep(.4)
        cmd('BREAK')
        visit(0x35180,['ESC'])
        resume()
        time.sleep(.55)
        cmd('BREAK')
        visit(0x30610,['ENTER'])
        resume()
        time.sleep(1.2)
        for _ in range(7):
            if uint(active)==2:
                break
            key('RIGHT')
        assert uint(active)==2
        cmd('BREAK')
        arm(0x282ad)
        for _ in range(40):
            if here(0x282ad):
                break
            key('ENTER')
        assert here(0x282ad),'Time Attack grid not reached'
        count=uint(uint(base+0x280e8))
        mode=uint(uint(base+0x280e0))
        assert mode==4
        driver=uint(uint(base+0x26434))
        ghost=uint(uint(base+0x26439))
        rows=[]
        for i in range(count):
            if i:
                visit(0x282ad)
            registers=cmd('EXEC EV ESP EDX')
            sp,car=(int(x,16) for x in re.findall(r'(?mi)^([0-9a-f]+ [0-9a-f]+)\s*$',registers)[-1].split())
            ordinal=uint(sp+0x3b8)
            assert ordinal==i
            slot=uint(uint(base+0x28110)+44*i)
            x,_,z=struct.unpack('<3i',read(car+0x4d8,12))
            rows.append(dict(index=i,slot=slot,x=x,z=z,heading=struct.unpack('<f',read(car+0x4e8,4))[0]))
        table=uint(base+0x3e691)
        tail=read(table+50*400,44*4)
        result=dict(exe=args.exe,count=count,mode=mode,driver=driver,ghost=ghost,rows=rows,
                    track=uint(uint(base+0x2c2f9)),easing_tail_words=struct.unpack('<44I',tail))
        (args.output/'grid.json').write_text(json.dumps(result,indent=2)+'\n')
        print(result,flush=True)


if __name__=='__main__':
    main()
