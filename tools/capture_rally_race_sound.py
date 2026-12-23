"""Read the live Rally digital driver and the pause envelope from an original race."""
import json
import hashlib
from pathlib import Path
import struct
import time

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture
from rally_f0_page_routes import decode, profiles, read
from verify_rally_dos_profile_routes import crypt


def run(args):
    edition={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[edition]['image']).read_bytes()
    marker=bytes.fromhex('8b86b006000083f80d7226760c83f8227213760583f82b750cc786f0')
    assert image.count(marker)==1
    delta=image.index(marker)-0x1c853
    call=next(decode.disasm(image[0x1c96d+delta:0x1c972+delta],0x1c96d+delta))
    assert call.mnemonic=='call'
    pos=call.operands[0].imm
    ops=list(decode.disasm(image[pos:pos+0x500],pos))
    ops=ops[:next(i for i,op in enumerate(ops) if op.mnemonic=='ret')]
    calls=[op for op in ops if op.mnemonic=='call']
    volume=calls[-2].operands[0].imm
    stub=list(decode.disasm(image[volume:volume+0x34],volume))
    table_op=next(op for op in stub if op.op_str.startswith('eax, dword ptr [eax + 0x'))
    if args.sb16:
        setup=bytearray((args.guest/'SR/CONFIG/SETUP.CFG').read_bytes())
        assert len(setup)==160
        struct.pack_into('<I',setup,8,0xe018)
        struct.pack_into('<4I',setup,16,0x220,7,5,0)
        args.sound_setup=setup
    choice=None
    if args.battle:
        choice=bytearray(crypt((args.guest/'SR/CONFIG/CHOICE.DAT').read_bytes(),False))
        struct.pack_into('<I',choice,0x48,1)
        choice=crypt(choice,True)
    main_sites=SITES[args.exe]
    def observe(out,tmp,base,cmd,arm,wait,fetch,word,key,active):
        target_menu=3 if args.battle else 0
        deadline=time.monotonic()+25
        while word(active)!=target_menu and time.monotonic()<deadline:
            key('RIGHT')
        assert word(active)==target_menu,(args.exe,word(active),target_menu)
        pages=read('menu-slot-variants')[edition]['page_pointer_correspondences']
        stages=['0x314f8','0x34d60','0x35b14'] if args.battle else ['0x36994','0x35b14']
        for stage in stages:
            entry=int(pages[stage]['entry'],16)
            cmd('BREAK')
            arm(entry)
            for _ in range(14):
                key('ENTER')
                if cmd('EXEC EV EIP').strip().splitlines()[-1].strip()==f'{base+entry:x}':break
            try:
                wait([entry],4)
            except TimeoutError:
                cmd('EXEC REFSCREEN')
                time.sleep(.25)
                print('menu transition',args.exe,stage,hex(entry),'slot',read('menu-slot-variants')[edition]['slot'],flush=True)
                slot=int(read('menu-slot-variants')[edition]['slot'],16)
                print('active page',hex(word(base+slot)-base),'selection',word(active),flush=True)
                raise
            arm()
            time.sleep(.8)
        cmd('BREAK')
        arm(pos)
        for _ in range(50):
            key('ENTER')
            if cmd('EXEC EV EIP').strip().splitlines()[-1].strip()==f'{base+pos:x}':break
        try:
            wait([pos],8)
        except TimeoutError:
            cmd('EXEC REFSCREEN')
            time.sleep(.25)
            raise
        def register(name):
            return int(cmd('EXEC EV '+name).strip().splitlines()[-1],16)
        mixer=register('EAX')
        driver_id=word(mixer+0x5fdc)
        enabled=word(mixer+0x6264)
        mode_address=word(base+0x1c837+delta)
        mode=word(mode_address)
        assert bool(mode&64)==args.battle,(args.exe,mode)
        report=dict(exe=args.exe,mode=mode,enabled=enabled,driver_id=driver_id,master=word(mixer+0x18),
                    samples=word(mixer+0xc),positional_call=hex(call.address))
        if enabled:
            driver_table=word(base+table_op.address+table_op.disp_offset)
            driver=word(driver_table+4*driver_id)
            channels=word(driver+0x58)
            report['driver']=[word(driver+off) for off in range(0,0x68,4)]
            report['channels']=[]
            arm()
            time.sleep(1.)
            cmd('BREAK')
            arm(call.address)
            wait([call.address])
            sources={}
            for _ in range(6):
                packet=register('EDX')
                values=struct.unpack('<iiifiiif',fetch(packet,32))
                slot=values[0]
                previous,=struct.unpack('<f',fetch(mixer+0x6064+slot*4,4))
                handle=word(mixer+0x6164+slot*4)
                arm(call.address+call.size)
                wait([call.address+call.size])
                entry=channels+handle*0xf0
                fields=struct.unpack('<60I',fetch(entry,0xf0))
                address,size=fields[0],fields[3]
                if (address,size) not in sources:
                    sources[address,size]=hashlib.sha256(fetch(address,size)).hexdigest()
                report['channels'].append(dict(slot=slot,packet=values,handle=handle,previous=previous,
                                              source_sha256=sources[address,size],
                                              volume=fields[11],pan=fields[17],frequency=fields[13],fields=fields))
                arm(call.address)
                wait([call.address])
            if args.road_frames:
                road_marker=bytes.fromhex('d89810050000dfe09e0f8391000000')
                assert image.count(road_marker)==1
                shift=image.index(road_marker)-0x19912
                dispatch=0x199ed+shift
                op=next(decode.disasm(image[0x19a55+shift:0x19a5b+shift],0x19a55+shift))
                surfaces=word(base+op.address+op.disp_offset)
                begins=[pc+shift for pc in (0x19a25,0x19a77,0x19b11)]
                levels=[pc+shift for pc in (0x19a35,0x19b00)]
                arm()
                cmd('EXEC REFKEY UP 1')
                time.sleep(6)
                cmd('BREAK')
                arm(dispatch)
                wait([dispatch])
                timeline=[]
                for frame in range(args.road_frames):
                    car=word(register('ESP')+0x28)
                    state=fetch(car,0xc3c)
                    def value(fmt,offset):
                        return struct.unpack_from(fmt,state,offset)[0]
                    material=value('<i',0x6b0)
                    assert 0<=material<64
                    rolling,skid=struct.unpack('<ii',fetch(surfaces+material*36,8))
                    row=dict(entrant=value('<i',0),material=material,rolling=rolling,skid=skid,
                             grip=value('<f',0xc38),ground=value('<f',0x510),speed=value('<f',0x500))
                    arm(*begins)
                    action=wait(begins)
                    if action==begins[-1]:
                        row.update(sample=0,volume=0,slot=register('EDX'))
                    else:
                        row.update(sample=register('EDX'),slot=register('EBX'))
                        arm(*levels)
                        wait(levels)
                        row['volume']=register('EBX')
                        assert register('EDX')==row['slot']
                    timeline.append(row)
                    arm(dispatch)
                    wait([dispatch])
                cmd('EXEC REFKEY UP 0')
                report['road']=timeline
            dma=word(driver+0x3c)
            data=fetch(dma,word(driver+0x44))
            (out/'dma.s16').write_bytes(data)
            report['dma_sha256']=hashlib.sha256(data).hexdigest()
            if args.stop_voice:
                # The foreground game stays at its current call. Only ordinary
                # sound interrupts can unlink the stopped engine channel.
                pc=base+call.address
                saved=fetch(pc,2)
                handle=report['channels'][0]['handle']
                channel=channels+handle*0xf0
                def active_voices():
                    current=word(driver+0x30)
                    result=[]
                    while current:
                        index=(current-channels)//0xf0
                        assert current==channels+index*0xf0 and 0<=index<report['driver'][5] and index not in result
                        result.append(index)
                        current=word(current+0xec)
                    return result
                try:
                    cmd(f'EXEC SMP {pc:x} eb fe')
                    cmd('EXEC BPDEL *')
                    before=active_voices()
                    flag=fetch(channel+0x21,1)[0]
                    assert handle in before and flag&0xc0==0x80
                    cmd(f'EXEC SMP {channel+0x21:x} {flag|0x40:x}')
                    pending=active_voices()
                    assert pending==before and fetch(channel+0x21,1)[0]==flag|0x40
                    cmd('EXEC RUN')
                    time.sleep(.25)
                    cmd('BREAK')
                    after=active_voices()
                    final=fetch(channel+0x21,1)[0]
                    assert handle not in after and not final&0x80
                    assert any(other in after for other in before if other!=handle)
                    report['stop_voice']=dict(handle=handle,flags=[flag,flag|0x40,final],
                                               active_before=before,active_pending=pending,active_after=after)
                finally:
                    cmd(f'EXEC SMP {pc:x} {saved[0]:x} {saved[1]:x}')
            if args.calibrate:
                # Leave the sound-card interrupts running at a fixed game
                # state. Changes below belong only to this debugger session.
                active_voice=next(c for c in report['channels'] if c['slot']==0)
                address=active_voice['fields'][0]
                size=active_voice['fields'][3]
                source=fetch(address,size)
                raw=args.calibrate.read_bytes()
                assert source==raw and size>4096
                def setword(addr,value):
                    cmd(f'EXEC SMP {addr:x} d:{value:x}')
                    assert word(addr)==value
                pc=base+call.address
                original=fetch(pc,2)
                cmd(f'EXEC SMP {pc:x} eb fe')
                cmd('EXEC BPDEL *')
                channel=channels+active_voice['handle']*0xf0
                # Silence every other hardware voice, including the crowd.
                for i in range(report['driver'][5]):
                    setword(channels+i*0xf0+0x2c,0)
                setword(channel+0x34,11025)
                report['calibration']=[]
                try:
                    for vol,pan in ((0,32768),(16383,32768),(32767,32768),(32767,0),(32767,65535),(12001,43456)):
                        setword(channel+0x2c,vol*0x10001)
                        setword(channel+0x44,pan)
                        cmd('EXEC RUN')
                        time.sleep(.65)
                        cmd('BREAK')
                        data=fetch(dma,word(driver+0x44))
                        name=f'voice-{vol}-{pan}.s16'
                        (out/name).write_bytes(data)
                        report['calibration'].append(dict(file=name,volume=vol,pan=pan,frequency=11025,
                                                          sample_sha256=hashlib.sha256(source).hexdigest()))
                    if args.ensemble:
                        # Constant signed levels make the DMA phase irrelevant. Only
                        # the privately emulated sample buffers change. Each voice
                        # retains its original source, handle, rate and interrupt.
                        levels=(110,90,-75,-120)
                        samples={}
                        voices=sorted(report['channels'],key=lambda c:c['handle'])
                        for c in voices:
                            address,length=c['fields'][0],c['fields'][3]
                            if address in samples:continue
                            value=levels[len(samples)]
                            samples[address]=value
                            byte=value+128
                            for at in range(0,length,128):
                                chunk=min(128,length-at)
                                payload=' '.join([f'd:{byte*0x01010101:08x}']*(chunk//4)+[f'{byte:02x}']*(chunk%4))
                                result=cmd(f'EXEC SMP {address+at:x} '+payload)
                                assert f'({chunk} bytes)' in result,result
                            assert fetch(address,length)==bytes([byte])*length
                        assert len(voices)==6 and len(samples)==4
                        report['ensemble']=[]
                        for name,gains,pans in (
                            ('distinct',(4300,9300,12100,5300,4000,7600),(32768,42000,8481,55000,31000,600)),
                            ('loud',(32767,)*6,(32768,)*6),
                            ('left-clip',(32767,32767,2000,3000,32767,5000),(0,6000,13000,1000,2000,40000)),
                            ('right-clip',(12000,5500,32767,32767,2000,32767),(60000,33000,65535,62555,33700,59000))):
                            settings=[]
                            for c,vol,pan in zip(voices,gains,pans,strict=True):
                                channel=channels+c['handle']*0xf0
                                setword(channel+0x2c,vol*0x10001)
                                setword(channel+0x44,pan)
                                settings.append(dict(slot=c['slot'],handle=c['handle'],volume=vol,pan=pan,level=samples[c['fields'][0]]))
                            cmd('EXEC RUN')
                            time.sleep(.65)
                            cmd('BREAK')
                            data=fetch(dma,word(driver+0x44))
                            filename='six-'+name+'.s16'
                            (out/filename).write_bytes(data)
                            report['ensemble'].append(dict(file=filename,voices=settings))
                finally:
                    cmd(f'EXEC SMP {pc:x} {original[0]:x} {original[1]:x}')
        (out/'driver.json').write_text(json.dumps(report,indent=2)+'\n')
        print(args.exe,'enabled',enabled,'master',report['master'],'samples',report['samples'],flush=True)
        if args.sb16:assert enabled and report['samples']
    capture(args,main_probe=observe,choice=choice,menu_sites=(*main_sites[:4],main_sites[-1]+0x52))


if __name__=='__main__':
    parser=arguments()
    parser.add_argument('--road-frames',type=int,default=0,help='capture successive original wheel sound requests after accelerating')
    parser.add_argument('--battle',action='store_true',help='select local multiplayer with six entrants in a temporary profile')
    parser.add_argument('--sb16',action='store_true',help='select the original SB16 stereo driver in an isolated setup overlay')
    parser.add_argument('--stop-voice',action='store_true',help='observe driver slots before and after an interrupt with a stop pending')
    parser.add_argument('--ensemble',action='store_true',help='also capture six simultaneous signed test signals during calibration')
    parser.add_argument('--calibrate',type=Path,help='match the original engine RAW, then capture that channel at specified driver settings')
    parser.set_defaults(pro_track=None,fresh_profile=False)
    args=parser.parse_args()
    if args.ensemble and not(args.calibrate and args.sb16):parser.error('--ensemble needs --sb16 and --calibrate')
    run(args)
