"""Compare original car-archive selection with assets consumed in installed six-entrant Rally races."""
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_ESP,UC_X86_REG_EIP
from rally_f0_page_routes import decode,profiles,stack
from rally_f0_replays import Original,u32
from verify_rally_indexed_routes import BUNDLE,BUILD,DATA
from verify_rally_spring_reach import link_probe, source_copy


def original_bank(name):
    blob=Path(profiles[name]['image']).read_bytes()
    fmt=blob.index(b'%s\\gfx\\cars%c%c%c.dat\0')
    site=blob.index(b'\x68'+u32(fmt),0x10000,fmt)
    mask=blob.rindex(bytes.fromhex('83e001'),site-80,site)
    start=mask-12
    ops=list(decode.disasm(blob[start:site+24],start))
    assert ops[0].op_str.startswith('eax, dword ptr [0x') and ops[1].op_str.startswith('edx, dword ptr [esp +')
    cond=ops[0].operands[1].mem.disp
    slot=ops[1].operands[1].mem.disp
    team=next(o.operands[1].mem.disp for o in ops if o.op_str.startswith('eax, dword ptr [eax*4 +'))
    end=next(o.address for o in ops if o.mnemonic=='call')
    cpu=Original(name).machine
    sp=stack+0x6000
    table={}
    for condition in range(3):
        for entrant in range(6):
            cpu.mem_write(sp+slot,u32(stack+0x2000));cpu.mem_write(stack+0x2000,u32(entrant))
            cpu.mem_write(team+44*entrant,u32(0));cpu.mem_write(cond,u32(condition))
            cpu.reg_write(UC_X86_REG_ESP,sp)
            cpu.emu_start(start,end,count=48)
            assert cpu.reg_read(UC_X86_REG_EIP)==end
            at=cpu.reg_read(UC_X86_REG_ESP)
            chars=struct.unpack('<3I',cpu.mem_read(at+12,12))
            bank='CARS'+bytes(chars).decode('ascii')
            assert table.setdefault(condition,bank)==bank
    return table


def main():
    rows={}
    with tempfile.TemporaryDirectory() as t:
        root=Path(t);src=Path('port/src/host/port.c').read_text()
        anchor='        return packed_open(path + 10);'
        assert src.count(anchor)==1
        source_copy(root)
        probe=root/'host/port.c'
        probe.write_text(src.replace(anchor,'''    {
        FILE *stream=packed_open(path+10);
        if(stream && !strncmp(path+10,"CARS",4))printf("race bank %s\\n",path+10);
        return stream;
    }'''))
        measured=link_probe(BUILD,root,'host/port',probe)
        for name in ('rally','STARTH','START65L','START65H','rally-3dfx'):
            banks=original_bank(name)
            flags=['-res','low' if name in ('rally','START65L') else 'high']
            flags+=['-renderer','3dfx'] if name=='rally-3dfx' else ['-colors','256' if name in ('rally','STARTH') else '65k']
            for backend in (('metal','opengl') if name=='rally-3dfx' else ('metal',)):
                for condition,bank in banks.items():
                    # Check all five player models in the alternate bank. The
                    # ordinary and overcast routes also load the complete grid.
                    for car in (range(5) if condition==1 else (0,)):
                        case=f'{name}/{backend}/{condition}/{car}'
                        hashes=[]
                        for binary in (BUNDLE,measured):
                            with tempfile.TemporaryDirectory() as h:
                                h=Path(h);shot=h/'race.ppm'
                                env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
                                    OS_RALLY_RUN='280',OS_RALLY_RACE='1',OS_ONETHREAD='1',OS_CAR=str(car),
                                    OS_COND=str(condition))
                                proc=subprocess.run([binary,'-game','3','-data',DATA,'-home',h,*flags,'-backend',backend,
                                       'build/dec/MAP3','3','--shot',shot,'10','850','0'],env=env,capture_output=True,timeout=70)
                                assert proc.returncode==0,(case,proc.stderr[-700:])
                                hashes.append(hashlib.sha256(shot.read_bytes()).hexdigest())
                        log=proc.stdout.decode()
                        assets=set(re.findall(r'^race bank (.+)$',log,re.M))
                        assert hashes[0]==hashes[1] and len(re.findall(r'^Rally entrant ',log,re.M))==6
                        assert all(p.startswith(bank+'/') for p in assets),(case,assets)
                        for ext in ('MLB','3DX'):
                            assert f'{bank}/AUTO{car+1}.{ext}' in assets
                        models=sorted({int(m[1]) for p in assets if (m:=re.search(r'AUTO(\d)\.MLB',p))})
                        assert len(models)>=3
                        rows[case]=dict(bank=bank,models=models,frame_sha256=hashes[0])
                print(name,backend,'verified',flush=True)
    out=Path('build/verification/rally-f5/weather-cars.json')
    out.write_text(json.dumps(rows,indent=2)+'\n')


if __name__=='__main__':
    main()
