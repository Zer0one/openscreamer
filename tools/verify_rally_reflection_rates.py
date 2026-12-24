"""Check the original per-car flag and shared reflection rate, then observe each render pass on MAP6."""
import argparse
import hashlib
import json
import os
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from rally_f0_page_routes import decode, profiles
from verify_rally_car import Original
from verify_rally_battle_camera_keys import keyboard_shim
from verify_rally_dos_profile_routes import crypt
from verify_rally_spring_reach import link_probe, source_copy

SLOW, FAST = 0x3b03126f, 0x3cf5c28f


def original(name):
    image=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    # These two owners begin with the same surface lookup. Find their
    # prologues separately because the first calls another presentation stage.
    preamble=bytes.fromhex('80a0ba000000e78b90b006000083fa0b')
    offsets=[]
    for pushes in ('535256','5152'):
        pattern=bytes.fromhex(pushes)+preamble
        assert image.count(pattern)==1
        offsets.append(image.index(pattern))
    dos=Original(image)
    total=0
    for idx,entry in enumerate(offsets):
        ops=list(decode.disasm(image[entry:entry+130],entry))
        stores=[op for op in ops if op.op_str.endswith(', 0x3cf5c28f')]
        assert len(stores)==1
        rate=stores[0].operands[0].mem.disp
        followed=next(op.operands[1].mem.disp for op in ops if op.mnemonic=='mov'
                      and op.op_str.startswith(('esi, dword ptr [0x','ecx, dword ptr [0x')))
        stop=next(op.address for op in ops if op.mnemonic=='call') if idx==0 else None
        for driver in range(6):
            for mask in range(64):
                dos.i(followed,driver);dos.i(rate,0)
                for entrant in range(6):
                    wet=bool(mask & (1<<entrant))
                    dos.i(dos.CAR,entrant);dos.i(dos.CAR+0x6b0,11 if wet else 17)
                    dos.run(entry,stop)
                    assert dos.geti(dos.CAR+0xc84)==(0x8000 if wet else 0)
                assert dos.geti(rate)==(FAST if mask&(1<<driver) else SLOW)
                total+=1
    return dict(entries=list(map(hex,offsets)),six_car_scenes=total)


def instrument(build,folder):
    source_copy(folder)
    src=Path('port/src')
    viewer=(src/'screamerrally/sr_race.h').read_text()
    helper='''static void audit_rates(const char *route,int eye){
        for(int i=0;i<rally_race_session.count;i++)
            printf("rate %s %d %d %d %a\\n",route,eye,i,rally_race_session.car[i].contact[2].kind,
                   g_car[i].rally_reflection->rate);
    }
    '''
    viewer=viewer.replace('static void rally_render_mirror',helper+'static void rally_render_mirror')
    for route,anchor in [('mirror','render_frame(rear,backdrop);'),('battle','render_frame(&views[player],backdrop);'),
                         ('main','render_frame(&cam,&backdrop);')]:
        assert viewer.count(anchor)==1
        eye='player' if route=='battle' else '0'
        viewer=viewer.replace(anchor,f'audit_rates("{route}",{eye}), '+anchor)
    (folder/'screamerrally/sr_race.h').write_text(viewer)
    main=folder/'main.c';main.write_bytes((src/'main.c').read_bytes())
    return link_probe(build,folder,'main',main)


def scenes(args,tmp):
    binary=instrument(args.build.resolve(),tmp)
    media=tmp/'media';media.mkdir()
    for file in args.data.resolve().iterdir():
        if file.name.upper()!='CONFIG':(media/file.name).symlink_to(file)
    cfg=media/'CONFIG';cfg.mkdir()
    for file in (args.data.resolve()/'CONFIG').iterdir():
        if file.name.upper()!='CHOICE.DAT':(cfg/file.name).symlink_to(file)
    profile=bytearray(crypt(args.choice.read_bytes(),False))
    for off,val in [(0,0),(0x1c,3),(0x24,4),(0x44,0),(0x48,1),(0x50,0)]:
        struct.pack_into('<I',profile,off,val)
    (cfg/'CHOICE.DAT').write_bytes(crypt(profile,True))
    programs=[binary,args.binary.resolve()]
    shims=[]
    for index,program in enumerate(programs):
        directory=tmp/f'shim-{index}'
        directory.mkdir()
        shims.append(keyboard_shim(directory,program))
    variants=[(r,c,'metal') for c in ('256','65k') for r in ('low','high')]
    variants.extend(('high','3dfx',b) for b in ('metal','opengl'))
    cases={}
    for mode,keys in [('mirror','EEEE'),('battle','RRREEEEEEEEE')]:
        for resolution,render,backend in variants:
            stages=675
            with tempfile.TemporaryDirectory() as h:
                home=Path(h);shot=home/'scene.ppm'
                env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                         OS_NOINTRO='1',OS_RALLY_MENU_SCRIPT=keys,OS_RALLY_FRAMES=str(stages),
                         OS_RALLY_AUTOPILOT='1',OS_RALLY_RACE_CAPTURE=str(shot))
                if mode=='battle':env['OS_RALLY_BATTLE_CAPTURE']=str(shot)
                flags=['-renderer','3dfx'] if render=='3dfx' else ['-colors',render]
                hashes=[]
                for index,program in enumerate(programs):
                    user=home/str(index);user.mkdir()
                    if mode=='mirror':env.update(DYLD_INSERT_LIBRARIES=str(shims[index]),OS_TEST_MIRROR_KEY='1')
                    proc=subprocess.run([program,'-game','3','-home',user,'-data',media,
                                         '-res',resolution,'-backend',backend,*flags],
                                        env=env,capture_output=True,text=True,timeout=200)
                    assert proc.returncode==0,(mode,render,proc.stderr[-800:])
                    assert 'Rally driving: track=6' in proc.stdout and shot.exists()
                    hashes.append(hashlib.sha256(shot.read_bytes()).hexdigest())
                    shot.unlink()
                    if index==0:log=proc.stdout
                assert hashes[0]==hashes[1],(mode,resolution,render,backend,hashes)
                draws={}
                for route,eye,id_,kind,rate in re.findall(r'^rate (\w+) (\d) (\d) (\d+) (\S+)$',log,re.M):
                    group=draws.setdefault((route,eye),[])
                    if id_=='0':group.append([])
                    group[-1].append((int(id_),int(kind),float.fromhex(rate)))
                assert set(draws)==({('mirror','0'),('main','0')} if mode=='mirror' else {('battle','0'),('battle','1')}),draws.keys()
                masks=set()
                for draws_per_eye in draws.values():
                    for cars in draws_per_eye:
                        assert [c[0] for c in cars]==list(range(6))
                        expected=FAST if cars[0][1]==11 else SLOW
                        assert all(struct.unpack('<I',struct.pack('<f',r))[0]==expected for _,_,r in cars)
                        masks.add(sum((kind==11)<<i for i,kind,_ in cars))
                assert any(0<m<63 for m in masks) and any(m&1 for m in masks),masks
                key=f'{mode}-{resolution}-{render}-{backend}'
                cases[key]=dict(masks=sorted(masks),sha256=hashes[0],frames=stages)
                print(key,sorted(masks),flush=True)
    return cases


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for field in ('build','data','choice','output','binary'):p.add_argument('--'+field,type=Path,required=True)
    args=p.parse_args()
    editions={name:original(name) for name in profiles if name!='s2'}
    with tempfile.TemporaryDirectory() as temp:
        runs=scenes(args,Path(temp))
    print(runs)
    args.output.write_text(json.dumps(dict(editions=editions,scenes=runs),indent=2)+'\n')
