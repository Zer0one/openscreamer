"""Check original startup memory branches and track-library selection in races."""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,
                               UC_X86_REG_EDX, UC_X86_REG_ESI, UC_X86_REG_ESP, UC_X86_REG_EIP)
from rally_f0_page_routes import profiles, decode, read, stack
from rally_f0_replays import Original, u32
from verify_rally_spring_reach import link_probes, source_copy


def original(name):
    facts=read('startup-profiles')[name]
    image=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    entry=int(facts['entry'],16)
    ops=list(decode.disasm(image[entry:entry+330],entry))
    memory=struct.unpack_from('<I',image,entry+0x35)[0]
    flag=int(facts['resource_flag'],16)
    start=entry+0x3f
    cmp_args=next(i for i in ops if i.address==start)
    assert cmp_args.mnemonic=='cmp' and cmp_args.op_str==('esi, ebx' if name=='rally' else 'ecx, esi')
    printf=next(ops[j+1].operands[0].imm for j,i in enumerate(ops)
                if i.mnemonic=='push' and ops[j+1].mnemonic=='call')
    abort=next(ops[j+1].operands[0].imm for j,i in enumerate(ops) if i.mnemonic=='mov' and i.op_str=='eax, 0xffffffff')
    end=next(i.address for i in ops if i.address>start and i.mnemonic=='mov' and i.op_str.startswith('dword ptr [0x') and i.op_str.endswith(', 1'))
    uc=Original.from_image(image,{}).machine
    initial=bytes(uc.mem_read(flag,4))
    uc.mem_write(printf,b'\xc3')
    uc.hook_add(UC_HOOK_CODE,lambda cpu,*_:cpu.emu_stop(),begin=abort,end=abort)
    # This branch asks the resource manager for flags 1 or 9. Bit 3
    # tries a WLB and retries the MLB if the file could not be opened.
    loader=int(facts['resource_loader'],16)
    loader_ops=list(decode.disasm(image[loader:loader+1100],loader))
    if name=='rally-3dfx':
        assert image[0x541c7:0x541cb]==bytes.fromhex('837dfc00')
        assert struct.unpack_from('<7f',image,0x123750)==struct.unpack('<7f',struct.pack('<7f',.9,1,.85,.73,.9,.9,1))
        assert not any(o.mnemonic=='test' and o.op_str.endswith(', 8') for o in loader_ops)
    else:
        test=next(i for i,o in enumerate(loader_ops) if o.mnemonic=='test' and o.op_str.endswith(', 8'))
        branch=loader_ops[test+1]
        normal_fmt=next(o.operands[0].imm for o in loader_ops if o.address>branch.operands[0].imm and o.mnemonic=='push' and o.op_str.startswith('0x'))
        names=[image[k:image.index(0,k)].decode() for o in loader_ops[test:test+27] if o.mnemonic=='push' and o.op_str.startswith('0x') for k in [o.operands[0].imm]]
        assert '%s.WLB' in names and '%s.MLB' in names and image[normal_fmt:normal_fmt+6]==b'%s.MLB'
    def run(pool,arg):
        uc.mem_write(memory,u32(pool))
        uc.mem_write(flag,initial)
        args=stack+0x400
        uc.mem_write(args+4,u32(args+32))
        uc.mem_write(args+32,(arg or '').encode()+b'\0')
        uc.reg_write(UC_X86_REG_ESP,stack+0x8000)
        regs=(UC_X86_REG_ESI,UC_X86_REG_EBX,UC_X86_REG_ECX) if name=='rally' else (UC_X86_REG_ECX,UC_X86_REG_ESI,UC_X86_REG_EBX)
        for reg,value in zip(regs,(1+bool(arg),1,args)):
            uc.reg_write(reg,value)
        uc.emu_start(start,end,count=6500)
        pc=uc.reg_read(UC_X86_REG_EIP)
        assert pc in (end,abort)
        return -1 if pc==abort else int.from_bytes(uc.mem_read(flag,4),'little')
    return run


def instrument(build,root):
    source_copy(root)
    source=Path('port/src/main.c').read_text()
    marker='        g_rally_memory_profile=os_rally_memory_profile('
    assert source.count(marker)==1
    source=source.replace(marker,'        if(getenv("RALLY_TEST_POOL"))memory_bytes=strtoull(getenv("RALLY_TEST_POOL"),NULL,10);\n'+marker)
    header=Path('port/src/screamerrally/sr_race.h').read_text()
    marker='    mlb_load(paths.materials);'
    assert header.count(marker)==1
    header=header.replace(marker,marker+'\n    printf("MEMORY %d %s\\n",g_rally_memory_profile,paths.materials);')
    (root/'screamerrally/sr_race.h').write_text(header)
    compiled=root/'main.c'
    compiled.write_text(source)
    # Simulate one missing archive member at the file adapter only. This
    # exercises the real loader without changing the installed archives.
    adapter=Path('port/src/host/port.c').read_text()
    marker='    if (path && mode && mode[0]'
    index=adapter.index(marker,adapter.index('FILE *os_fopen(const char *path, const char *mode)\n{'))
    adapter=adapter[:index]+'''    if(path && strstr(path,"/MAP3.WLB") && getenv("RALLY_TEST_MISSING_WLB"))return NULL;
'''+adapter[index:]
    (root/'host/port.c').write_text(adapter)
    return link_probes(build.resolve(),root,{'main':compiled,'host/port':root/'host/port.c'})


def races(args,root):
    probe=instrument(args.build,root)
    results={}
    for name,color,res,backend in [('rally','256','low','metal'),('STARTH','256','high','metal'),('START65L','65k','low','metal'),
                                  ('START65H','65k','high','metal'),('rally-3dfx','3dfx','high','metal'),('rally-3dfx-gl','3dfx','high','opengl')]:
        flags=['-game','3','-data',args.data.resolve(),'-res',res,'-backend',backend, '-renderer' if color=='3dfx' else '-colors',color]
        home=root/name
        home.mkdir()
        image=home/'shot.ppm'
        tail=['build/dec/MAP3','3','--shot',image,'1']
        env=dict(os.environ,SDL_AUDIODRIVER='dummy',SDL_VIDEODRIVER='dummy',OS_RALLY_RUN='1',OS_ONETHREAD='1',OS_CAR='2')
        def run(binary,pool,option=None,missing=False):
            if image.exists():image.unlink()
            cmd=[binary,*flags,'-home',home,*([option] if option else []),*tail]
            settings=dict(env,RALLY_TEST_POOL=str(pool))
            if missing:settings['RALLY_TEST_MISSING_WLB']='1'
            p=subprocess.run(cmd,env=settings,capture_output=True,timeout=60)
            return p,hashlib.sha256(image.read_bytes()).hexdigest() if image.is_file() else None
        release,baseline=run(args.binary.resolve(),16000000)
        assert release.returncode==0 and baseline
        cases=[]
        for pool,opt,profile in [(16000000,None,0),(10000000,None,1),(9999999,None,-1),(9000000,'/NOCHECKMEM',0),
                                 (10000000,'/8MEGS',0 if name=='rally' else 1)]:
            p,frame=run(probe,pool,opt)
            if profile==-1:
                assert p.returncode!=0 and not frame and b'10000000' in p.stderr
            else:
                bank=1 if color=='256' else 2
                ext='WLB' if profile==1 and color!='3dfx' else 'MLB'
                assert p.returncode==0 and frame and f'MEMORY {profile} build/dec/MAP3{bank}/MAP3.{ext}'.encode() in p.stdout,(name,pool,opt,p.stderr[-500:],p.stdout[-500:])
                if profile==0:assert frame==baseline
            cases.append(dict(bytes=pool,argument=opt,profile=profile,frame=frame))
        if color=='3dfx':
            assert cases[0]['frame']!=cases[1]['frame']
        else:
            p,frame=run(probe,10000000,missing=True)
            assert p.returncode==0 and frame==baseline
            assert f'MEMORY 1 build/dec/MAP3{bank}/MAP3.MLB'.encode() in p.stdout
            cases.append(dict(bytes=10000000,missing='MAP3.WLB',profile=1,frame=frame))
        results[name]=cases
    return results


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('build','binary','data','output'):p.add_argument('--'+key,type=Path,required=True)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        wrap=root/'profile.c'
        wrap.write_text('#include "engine/content_profile.h"\nint profile(unsigned n,int low,const char*s){return os_rally_memory_profile(n,low,s);}\n')
        lib=root/'profile.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',wrap,'-o',lib],check=True)
        native=ctypes.CDLL(str(lib)).profile
        count={}
        for name in ('rally','STARTH','START65L','START65H','rally-3dfx'):
            oracle=original(name)
            n=0
            for mem in (0,8000000,9999999,10000000,10000001,15999999,16000000,16000001,32000000):
                for arg in (None,'/NOCHECKMEM','/8MEGS','/nocheckmem','/8megs','/OTHER'):
                    assert native(mem,int(name=='rally'),arg.encode() if arg else None)==oracle(mem,arg),(name,mem,arg)
                    n+=1
            count[name]=n
        report=dict(originals=count,races=races(args,root))
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(count,{k:len(v) for k,v in report['races'].items()})
