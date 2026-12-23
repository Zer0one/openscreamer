"""Run original disc table and transport routines with only the MSCDEX device substituted."""
import hashlib
import itertools
import json
from pathlib import Path
import struct

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX
from rally_f0_page_routes import decode, directory, profiles, read
from verify_rally_car import Original


def msf(sector):
    minutes, sector = divmod(sector + 150, 4500)
    seconds, frames = divmod(sector, 75)
    return bytes((frames, seconds, minutes, 0))


def compare(name, profile):
    image = Path(profile['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest() == profile['image_sha256']
    trace = read('cd-repeat')[name]
    offset = int(trace['play_service'], 16) - 0x408f4
    machine = Original(image)
    packet = machine.KEYS
    events = []
    uses = {}
    def calls(site, size):
        return [i.operands[0].imm for i in decode.disasm(image[site:site+size],site) if i.mnemonic=='call']

    transport, = calls(0x408f4+offset, 123)
    status = int(trace['status_service'],16)
    ioctl, = calls(status, 90)
    machine.i(0x40c64+offset, packet)
    def drive(cpu, address, size, data):
        data = bytes(cpu.mem_read(packet, 80))
        cmd = data[2]
        io = data[0x40]
        events.append(data)
        response = 0x100
        if cmd == 3:
            if io == 10:
                cpu.mem_write(packet+0x41,bytes([first,last])+msf(leadout))
            elif io == 11:
                track = data[0x41]
                cpu.mem_write(packet+0x42,msf(starts[track])+bytes([0x40 if track<audio else 0]))
            elif io == 15:
                response |= busy<<9
                cpu.mem_write(packet+0x41,bytes([paused,0]))
        cpu.mem_write(packet+3,struct.pack('<H',response))
        cpu.reg_write(UC_X86_REG_EAX,0)

    for service in (ioctl,transport):
        machine.u.mem_write(service,b'\xc3')
        machine.u.hook_add(UC_HOOK_CODE,drive,begin=service,end=service)

    def invoke(base, role, a=0, b=0):
        machine.CAR=a
        machine.run(base+offset,edx=b)
        uses[role]=hex(base+offset)
        return machine.u.reg_read(UC_X86_REG_EAX)

    machine.i(0x40c56+offset,1)
    machine.i(0x40c3c+offset,1)
    busy = paused = 0
    disc_cases = play_cases = transport_cases = volume_cases = 0
    for first,last in ((1,1),(1,2),(1,10),(2,9),(3,20),(1,23)):
        limit=min(last,20)
        starts={i:4450+i*i*199 for i in range(first,last+1)}
        leadout=starts[last]+5527
        for audio in range(first,limit+2):
            events.clear()
            machine.i(0x40c40+offset,0)
            result=invoke(0x40824,'audio track table')
            disc_cases+=1
            if audio>limit:
                assert result==1 and machine.geti(0x40c40+offset)==1
                continue
            assert result==0 and machine.geti(0x40c46+offset)==audio and machine.geti(0x40c4a+offset)==limit
            for number in range(audio-1,limit+2):
                valid=audio<=number<=limit
                for repeat in (0,1):
                    events.clear()
                    result=invoke(0x408f4,'play selected track',number,repeat)
                    assert result==int(not valid)
                    assert machine.geti(0x40c4e+offset)==number and machine.geti(0x40c6c+offset)==repeat
                    if valid:
                        frame,=events
                        assert (frame[0],frame[2],frame[13])==(22,0x84,0)
                        end=starts[number+1] if number<limit else leadout
                        assert struct.unpack_from('<II',frame,14)==(starts[number],end-starts[number])
                    else:
                        assert not events
                    play_cases+=1
    for installed,enabled,tray,busy,paused in itertools.product((0,1),repeat=5):
        machine.i(0x40c56+offset,installed)
        machine.i(0x40c3c+offset,enabled)
        machine.i(0x40c40+offset,tray)
        events.clear()
        reply=invoke(0x409f0,'audio busy')
        assert reply==int(installed and enabled and not tray and busy)
        assert [f[0x40] for f in events]==([15] if installed and enabled and not tray else [])
        for site,role,expected in [(0x40a30,'pause',[0x85]),(0x40a98,'resume',[0x88]),(0x40a78,'stop',[0x85,0x85])]:
            events.clear()
            machine.i(0x40c5e+offset,paused)
            machine.i(0x40c6c+offset,1)
            invoke(site,role)
            assert [f[2] for f in events]==(expected if installed and enabled else [])
            pause_state=1 if role=='pause' else paused if role=='resume' and not(installed and enabled) else 0
            assert machine.geti(0x40c5e+offset)==pause_state
            assert machine.geti(0x40c6c+offset)==int(role!='stop')
            transport_cases+=1
        for left,right in itertools.product((0,1,127,254,255),repeat=2):
            events.clear()
            machine.i(0x40c74+offset,-1)
            machine.i(0x40c70+offset,-1)
            invoke(0x40b00,'stereo volume',left,right)
            invoke(0x40b00,'stereo volume',left,right)
            if installed and enabled:
                frame,=events
                assert (frame[2],frame[0x40])==(12,3)
                assert frame[0x41:0x49]==bytes((0,left or 1,1,right or 1,0,0,0,0))
            else:
                assert not events
            volume_cases+=1
    # These helpers executed inside the TOC reader. Use its call operands to
    # retain per-image addresses, including the differently linked S2 driver.
    steps=calls(0x40824+offset,204)
    assert steps[1]==steps[-2] and steps[2]==steps[3] and steps[4]==steps[5]==steps[-1]
    for service,role in [(steps[1],'disc information'),(steps[2],'track information'),
                         (steps[4],'MSF to sector'),(status,'audio status packet')]:
        uses[role]=hex(service)
    return dict(image_sha256=profile['image_sha256'],entries=uses,disc_cases=disc_cases,
                play_cases=play_cases,transport_cases=transport_cases,volume_cases=volume_cases)


if __name__=='__main__':
    report={name:compare(name,profile) for name,profile in profiles.items()}
    (directory/'cd-packets.json').write_text(json.dumps(report,indent=2)+'\n')
    print({name:[row[key] for key in ('disc_cases','play_cases','transport_cases','volume_cases')] for name,row in report.items()})
