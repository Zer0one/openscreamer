"""Observe one compressed wheel and its subsequent updates inside an isolated Italian STARTL race."""
import csv
import json
import re
import struct
import time

from capture_rally_attract_reference import arguments, original_session


def capture(args, arcade_probe=None, *, main_probe=None, attract_probe=None, choice=None, replay=None, menu_sites=None):
    if args.exe != 'STARTL' and ((main_probe is None and attract_probe is None) or menu_sites is None):
        raise ValueError('The debugger sites belong to Italian STARTL.')
    if args.pro_track:
        choice = bytearray((args.guest/'SR/CONFIG/CHOICE.DAT').read_bytes())
        assert len(choice) == 34048
        # Normal profile fields: circuit slot, unlocked circuits, Pro and damage on.
        for offset,value in [(0x1c,{6:3,7:6}[args.pro_track]),(0x24,4),(0x44,2),(0x50,1)]:
            i = offset//4
            struct.pack_into('<I',choice,offset,(value+i*0x1050c)^i)
    with original_session(args,choice=choice,fresh_choice=args.fresh_profile,replay=replay) as (cmd, tmp):
        def read(addr, size):
            reply = cmd(f'EXEC REFREAD {addr:x} {size:x} WHEEL.BIN')
            assert '0 inaccessible' in reply, reply
            data = (tmp/'WHEEL.BIN').read_bytes()
            assert len(data) == size
            return data

        def word(addr):
            return int.from_bytes(read(addr, 4), 'little')

        def set_word(addr, value):
            cmd(f'EXEC SMP {addr:x} d:{value:x}')
            assert word(addr) == value

        def regs(*names):
            reply = cmd('EXEC EV '+' '.join(names))
            values = re.findall(r'(?mi)^([0-9a-f]+(?: [0-9a-f]+)*)\s*$', reply)
            return tuple(int(s, 16) for s in values[-1].split()) if values else ()

        def arm(*sites):
            cmd('EXEC BPDEL *')
            for site in sites:
                cmd(f'EXEC BP 160:{base+site:x}')
            cmd('EXEC RUN')

        def wait(sites, timeout=30):
            limit = time.monotonic() + timeout
            while time.monotonic() < limit:
                pos = regs('CS', 'EIP')
                if len(pos) == 2 and pos[0] == 0x160 and pos[1]-base in sites:
                    return pos[1]-base
                time.sleep(.04)
            raise TimeoutError((sites, regs('CS', 'EIP')))

        def visit(site):
            arm(site)
            wait([site])

        def key(name):
            cmd(f'EXEC REFKEY {name} 1')
            time.sleep(.17)
            cmd(f'EXEC REFKEY {name} 0')
            time.sleep(.26)

        base = None
        limit = time.monotonic()+25
        signature = bytes.fromhex('5789c8c1e902f2a58ac880e103f2a4')
        signature_site=0x2fb4f
        demo,name,main,active_operand=0x2f6ec,0x35180,0x30610,0x30a3e
        if menu_sites is not None:
            demo,name,main,active_operand,signature_site=menu_sites
            signature=bytes.fromhex('c78402a40000000000000083f81875e1')
        while base is None and time.monotonic()<limit:
            time.sleep(.22)
            if regs('CS', 'EIP')[:1] != (0x160,):
                continue
            cmd('BREAK')
            # The pre-break register sample may land just before a BIOS call.
            # Resolve protected-mode breakpoints only while its selector is live.
            if regs('CS') != (0x160,):
                cmd('EXEC RUN')
                continue
            data = read(0x100000, 0x280000)
            matches = [0x100000+i for i in range(0,0x200000,4096)
                       if data[i+signature_site:i+signature_site+len(signature)] == signature]
            if matches:
                base, = matches
            else:
                cmd('EXEC RUN')
        assert base is not None
        if attract_probe is not None:
            return attract_probe(args.output,tmp,base,cmd,arm,wait,read,word,key)
        if main_probe is None:
            table = word(base+0x3e691)
            selected = word(base+0x110ca)
            assert table+5000*4 == selected
        # Skip attract through the name screen and enter a normal Arcade race.
        sites = [demo,name,main]
        arm(*sites)
        for _ in range(25):
            if regs('CS', 'EIP') in [(0x160,base+s) for s in sites]:
                break
            key('ESC')
        entry=wait(sites)
        if entry == sites[0]:
            arm(sites[1])
            time.sleep(.65)
            for _ in range(12):
                if regs('CS', 'EIP') == (0x160,base+sites[1]):
                    break
                key('ESC')
            wait([sites[1]])
        if entry!=sites[2]:
            arm()
            time.sleep(.5)
            cmd('BREAK')
            arm(main)
            for _ in range(10):
                key('ENTER')
                if regs('CS','EIP') == (0x160,base+main):
                    break
            wait([main])
        arm()
        time.sleep(.9)
        active = word(base+active_operand)
        if main_probe is not None:
            return main_probe(args.output,tmp,base,cmd,arm,wait,read,word,key,active)
        for _ in range(7):
            if word(active) == 0:
                break
            key('RIGHT')
        assert word(active) == 0
        cmd('BREAK')
        arm(0x23eb9)
        for _ in range(64):
            if regs('CS', 'EIP') == (0x160,base+0x23eb9):
                break
            key('ENTER')
        wait([0x23eb9])
        mode = word(word(base+0x280e0))
        assert mode == 1, ('Arcade mode',mode)
        track = word(word(base+0x2c2f9))+1
        damage = word(word(base+0x1841e))
        difficulty = word(word(base+0x1849b))
        menu_values = list(struct.unpack('<8I',read(word(base+0x2b074)-24,32)))
        if args.pro_track:
            assert (track,damage,difficulty) == (args.pro_track,1,0), (track,damage,difficulty)
        if arcade_probe is not None:
            return arcade_probe(args.output, base, cmd, arm, wait, read, word)
        if args.observe_seconds:
            assert read(base+0x1a055,5) == bytes.fromhex('e85e70ffff')
            reply = cmd(f'EXEC REFSPRING {base+0x1a055:x} {table:x} {selected:x}')
            assert 'Spring observer ready' in reply, reply
            arm()
            cmd('EXEC REFKEY UP 1')
            samples = []
            if args.sample_cars:
                cars = word(base+0x23f7f)
                deadline = time.monotonic()+args.observe_seconds
                while time.monotonic()<deadline:
                    data = read(cars, 6*0xcc8)
                    drivers = []
                    for index in range(6):
                        offset = index*0xcc8
                        driver, = struct.unpack_from('<i',data,offset)
                        assert driver == index
                        drivers.append(dict(id=driver, laps=struct.unpack_from('<i',data,offset+0x4a8)[0],
                            position=struct.unpack_from('<3i',data,offset+0x4d8),
                            speed=struct.unpack_from('<f',data,offset+0x500)[0]))
                    samples.append(drivers)
                    time.sleep(min(args.sample_cars,max(0,deadline-time.monotonic())))
                (args.output/'drivers.json').write_text(json.dumps(samples,separators=(',',':'))+'\n')
            else:
                time.sleep(args.observe_seconds)
            cmd('BREAK')
            assert 'Spring observer dumped' in cmd('EXEC REFSPRING')
            with (tmp/'SPRING.CSV').open() as stream:
                counters = list(csv.reader(stream))
            assert [line for line in counters if line[0]=='invalid'] == [['invalid','0']]
            drivers = [int(line[2]) for line in counters if line[0]=='driver']
            reads = [[int(n) for n in line[1:]] for line in counters if line[0]=='read']
            count = sum(n for r,i,n in reads)
            assert len(drivers)==6 and all(drivers) and sum(drivers)==count
            result = dict(edition=args.exe, mode=mode, track=track, damage=damage, difficulty=difficulty,
                          seconds=args.observe_seconds, drivers=drivers, reads=reads, menu_values=menu_values,
                          compressions=count, beyond_table=sum(n for r,i,n in reads if r==49 and i>=100),
                          exceptional=sum(n for r,i,n in reads if r==49 and i==114))
            for line in counters:
                if line[0]=='calls':
                    result['captured_calls'] = int(line[1])
                    data = (tmp/'SPRING.DAT').read_bytes()
                    assert len(data) == result['captured_calls']*(2*0xcc8+4*(200+4+1))
                    (args.output/'suspension-calls.bin').write_bytes(data)
                if line[0]=='word':
                    result['first_coefficient_bits'] = line[1]
                if line[0]=='sample':
                    _,pc,y,length,body,speed,ground,rate=line
                    result.setdefault('first_read_trace',[]).append(dict(site=pc,wheel_y=int(y),
                        length_bits=length,body_y=int(body),speed_bits=speed,ground_y=int(ground),rate=int(rate)))
            (args.output/'observation.json').write_text(json.dumps(result,indent=2)+'\n')
            print({k:v for k,v in result.items() if k!='reads'},flush=True)
            return
        arm()
        time.sleep(4)
        cmd('EXEC REFKEY UP 1')
        cmd('BREAK')
        visit(0x1a055)
        esp, car, wheel = regs('ESP', 'ESI', 'EBX')
        index = word(esp+4)
        number, rem = divmod(wheel-car-0x574, 0x70)
        assert 0 <= number < 4 and rem == 0
        initial_row = word(selected)
        row, rem = divmod(initial_row-table, 400)
        assert 0 <= row < 50 and rem == 0
        final_row = table+49*400
        tail_bits = word(final_row+114*4)
        assert tail_bits == 0xffff3cb0
        def sample(label):
            data = read(car, 0xcc8)
            def integer(at):
                return struct.unpack_from('<i', data, at)[0]
            def bits(at):
                return f'{integer(at)&0xffffffff:08x}'
            return dict(stage=label, driver=integer(0), flags=bits(0x4c),
                        position=struct.unpack_from('<3i',data,0x4d8),
                        speed_bits=bits(0x500), length_bits=bits(wheel-car+0x14),
                        wheel_y=integer(wheel-car+0x30), ground_y=integer(wheel-car+0x44),
                        touching=integer(wheel-car+8), wheel_rate=integer(wheel-car+0x28))
        rows = [sample('compression')]
        if args.inject:
            # Change just the arguments to this interpolation. Restore the row
            # before the next wheel; let the original execute every later call.
            set_word(esp+4, 114)
            set_word(selected, final_row)
        visit(0x1a05a)
        if args.inject:
            set_word(selected, initial_row)
        rows.append(sample('interpolated'))
        visit(0x19c42)
        rows.append(sample('suspension returned'))
        visit(0x19c49)
        rows.append(sample('body motion returned'))
        result = dict(edition=args.exe, injected=args.inject, original_index=index,
                      original_row=row, mode=mode, track=track, damage=damage, difficulty=difficulty,
                      tail_word=hex(tail_bits), wheel=number, states=rows, menu_values=menu_values)
        completed = 0
        try:
            for tick in range(4):
                for pc, label in [(0x19c3d,'after ground and corner update'),(0x19c49,'after motion')]:
                    for _ in range(16):
                        visit(pc)
                        if regs('EDX') == (car,):
                            break
                    else:
                        raise AssertionError('Tracked driver did not return')
                    rows.append(sample(f'{tick+1}: {label}'))
                completed += 1
        except TimeoutError:
            if not args.inject:
                raise
            # DOS may terminate the guest before the next update. Require the
            # extender's own diagnostic after the debugger log has flushed.
        cmd('EXEC REFKEY UP 0')
        result['subsequent_updates'] = completed
    if completed != 4:
        log = (args.output/'session.log').read_text(errors='replace')
        fault = re.search(r'DOS CON: (DOS/4GW error[^\r\n]+)', log)
        if not fault:
            raise RuntimeError('Missing subsequent update without a guest diagnostic')
        result['dos_diagnostic'] = fault[1]
    (args.output/'result.json').write_text(json.dumps(result,indent=2)+'\n')
    print([(r['stage'],r['wheel_y'],r['position'][1]) for r in rows], flush=True)


if __name__ == '__main__':
    parser = arguments()
    parser.add_argument('--inject', action='store_true',
                        help='Exercise the exceptional coefficient once at a genuine compression in an active race.')
    parser.add_argument('--observe-seconds',type=int,default=0,
                        help='Count unmodified reads with the normal-core observer for a wall-clock interval.')
    parser.add_argument('--sample-cars',type=float,default=0,
                        help='Read each driver position at this interval during the passive observation.')
    parser.add_argument('--pro-track',type=int,choices=[6,7],help='Seed a temporary unlocked Pro profile with damage on.')
    parser.add_argument('--fresh-profile',action='store_true',help='Mask the existing CHOICE.DAT in the temporary overlay.')
    args = parser.parse_args()
    if args.sample_cars<0 or (args.sample_cars and not args.observe_seconds) or args.observe_seconds < 0 or (args.inject and args.observe_seconds) or (args.pro_track and args.fresh_profile):
        parser.error('Choose one observation mode.')
    capture(args)
