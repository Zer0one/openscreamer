"""Run the Time Attack preview callback from each DOS image against the installed menu route."""
import argparse
from array import array
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,
                               UC_X86_REG_EDX, UC_X86_REG_EBP, UC_X86_REG_EIP, UC_X86_REG_ESP)
from rally_f0_page_routes import decode, profiles, read, stack
from rally_f0_replays import Original, u32
from verify_rally_dos_profile_routes import crypt
from verify_rally_menu_banks import LOADERS
from verify_rally_spring_reach import link_probe, source_copy


class Preview:
    def __init__(self,name,unlocked):
        image=Path(profiles[name]['image']).read_bytes()
        assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
        entry=int(read('menu-slot-variants')[name]['page_pointer_correspondences']['0x34658']['entry'],16)
        self.entry=entry
        code=[]
        for op in decode.disasm(image[entry:entry+2600],entry):
            code.append(op)
            if op.mnemonic=='ret':break
        def find(mnemonic,operand):
            return next(i for i,o in enumerate(code) if o.mnemonic==mnemonic and operand in o.op_str)
        def disp(i,index=-1):return code[i].operands[index].mem.disp
        def target(i):return code[i].operands[0].imm
        def calls(first,last):
            return [target(i) for i in range(first,last) if code[i].mnemonic=='call']

        self.uc=Original.from_image(image,{}).machine
        # The map loader indexes a seven-word track permutation before adding '1' for AMAP%c-VS.
        record=next(r for r in read(name+'-census') if int(r['entry'],16)==LOADERS[name])
        literal=next(int(s['address'],16) for s in record['original_strings'] if s['text']=='amap%c-vs')
        loader=list(decode.disasm(image[LOADERS[name]:LOADERS[name]+2400],LOADERS[name]))
        i=next(i for i,o in enumerate(loader) if o.mnemonic=='push' and o.op_str==hex(literal))
        assert loader[i-2].op_str=='eax, 0x31'
        self.order=struct.unpack_from('<7i',image,loader[i-3].operands[1].mem.disp)
        self.order=[v+1 for v in self.order]
        rotate=find('imul','[edi +')
        handles=disp(rotate,1)
        self.dt=disp(rotate+1)
        assert struct.unpack_from('<f',image,disp(rotate+2))[0]==256
        self.slot=disp(find('cmp','ecx, dword ptr [0x'))
        self.event=disp(find('cmp','eax, 8')-1)
        limit=find('cmp','eax, ebx')
        self.uc.mem_write(disp(limit-3),u32(unlocked-3))
        camera=find('mov',', 0x45c')
        interpolate=calls(rotate,camera)
        hide,show,background=interpolate[1:4]
        assert interpolate[-1]==interpolate[-2]
        model_table=disp(next(i for i in range(rotate,camera) if code[i].op_str.startswith('eax, dword ptr [eax + 0x')))
        self.base=stack+0x2000
        self.frame=stack+0x8000
        for slot in range(7):
            self.uc.mem_write(handles+8*slot,u32(slot))
            self.uc.mem_write(model_table+28*slot,u32(self.base+slot*128))
        self.uc.reg_write(UC_X86_REG_EBP,model_table-12)
        tick=next(i for i,o in enumerate(code) if o.op_str=='eax, 0x7f')
        self.ticks=disp(tick-1)
        # Keep the camera/look and interpolation math. Stub the external draw,
        # bank, input and sound services while observing their real arguments.
        sound=calls(find('dec','eax'),find('cmp','eax, 8'))[0]
        self.uc.mem_write(sound,b'\xc2\x08\x00')
        self.sprites=[]
        self.visible=set()
        def intercept(address,fn,cleanup=0):
            self.uc.mem_write(address,b'\xc2'+struct.pack('<H',cleanup) if cleanup else b'\xc3')
            def hook(uc,pc,length,data):fn()
            self.uc.hook_add(UC_HOOK_CODE,hook,begin=address,end=address)
        def handle():return (self.uc.reg_read(UC_X86_REG_EBX)-handles)//8
        intercept(hide,lambda:self.visible.discard(handle()))
        intercept(show,lambda:self.visible.add(handle()))
        before_sprites=calls(camera,tick)
        prepare,draw,sprite=before_sprites[-4:-1]
        assert before_sprites[-1]==sprite
        for address in (background,prepare,draw):self.uc.mem_write(address,b'\xc3')
        intercept(sprite,lambda:self.sprites.append(tuple(self.uc.reg_read(r) for r in
                  (UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX))),4)
        poll=find('test','eax, eax')
        assert code[poll-1].mnemonic=='call'
        intercept(target(poll-1),lambda:self.uc.reg_write(UC_X86_REG_EAX,int(self.key!=0)))
        self.begin=code[poll-6].address
        self.end=code[next(i for i in range(tick,len(code)) if code[i].mnemonic=='test' and '0x7fffffff' in code[i].op_str)].address
        self.restart(0)

    def restart(self,slot):
        self.uc.mem_write(self.base,bytes(7*128))
        self.uc.mem_write(self.frame,bytes(0x140))
        self.uc.mem_write(self.frame+0x124,u32(slot))
        self.uc.mem_write(self.slot,u32(slot))
        self.uc.mem_write(self.frame+0x12c,struct.pack('<f',1))
        self.visible={slot}

    def step(self,key,dt,ticks):
        self.key=key
        self.sprites.clear()
        self.uc.mem_write(self.event,u32(key))
        self.uc.mem_write(self.dt,struct.pack('<f',dt))
        self.uc.mem_write(self.ticks,u32(ticks))
        self.uc.reg_write(UC_X86_REG_ESP,self.frame)
        self.uc.emu_start(self.begin,self.end,count=12000)
        assert self.uc.reg_read(UC_X86_REG_EIP)==self.end
        poses={}
        for slot in self.visible:
            xyz=struct.unpack('<3i',self.uc.mem_read(self.base+128*slot+8,12))
            yaw=struct.unpack('<i',self.uc.mem_read(self.base+128*slot+24,4))[0]
            poses[self.order[slot]]=(*xyz,yaw)
        slot=struct.unpack('<I',self.uc.mem_read(self.slot,4))[0]
        return slot,poses,self.sprites


def measured(build,tmp):
    source_copy(tmp)
    src=Path('port/src')
    scene=(src/'screamerrally/sr_menu_scene_host.h').read_text()
    at='  rally_draw_menu_objects(objects,count,&cam);'
    assert scene.count(at)==1
    scene=scene.replace(at,'''  if(page==9){
   printf("PREVIEW-CAMERA %d %d %d %d %d %d\\n",cam.a[0],cam.a[1],cam.a[2],cam.x,cam.y,cam.z);
   printf("PREVIEW %zu %d %a",rally_ui->script_at,selection,dt);
   for(int i=0;i<count;i++)printf(" %s %d %d %d %d",objects[i].name,objects[i].x,objects[i].y,objects[i].z,objects[i].a[1]);
   printf("\\n");
  }
'''+at)
    (tmp/'screamerrally/sr_menu_scene_host.h').write_text(scene)
    menu=(src/'screamerrally/sr_menu.h').read_text()
    a='   hud_sprite_draw(216,0,87+sel);'
    assert menu.count(a)==1
    menu=menu.replace('   hud_sprite_draw(4,2,10);\n'+a,
                      '   printf("PREVIEW-UI %u %d\\n",circuit_ticks,n);\n   observe_preview_sprites=1;\n   hud_sprite_draw(4,2,10);\n'+a)
    menu=menu.replace('if(sel+1<n)hud_sprite_draw(298,172,137);\n   }','if(sel+1<n)hud_sprite_draw(298,172,137);\n   }\n   observe_preview_sprites=0;')
    (tmp/'screamerrally/sr_menu.h').write_text(menu)
    main=(src/'main.c').read_text().replace('static void hud_sprite_px(int x, int y, int n)\n{',
      'static int observe_preview_sprites;\nstatic void hud_sprite_px(int x, int y, int n)\n{\n    if(observe_preview_sprites)printf("PREVIEW-SPRITE %d %d %d\\n",x,y,n);')
    (tmp/'main.c').write_text(main)
    return link_probe(build.resolve(),tmp,'main',tmp/'main.c')


def route(args,tmp,probe,name,backend):
    # Return from the garage while the second circuit is selected. Try to
    # reverse immediately after each accepted change and again at rest.
    keys='DDE..RLR'+'.'*22+'E..X..'+('RL'+'.'*18)*5+'R..'+('LR'+'.'*18)*6+'L..XE.Q'
    base=tmp/(name+'-'+backend)
    base.mkdir()
    shots=base/'frames'
    shots.mkdir()
    mode=['-renderer','3dfx'] if name=='rally-3dfx' else ['-colors','65k' if '65' in name else '256']
    res='low' if name in ('rally','START65L') else 'high'
    frames={}
    for tag,exe in [('probe',probe),('app',args.binary.resolve())]:
        home=base/tag
        home.mkdir()
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',OS_ONETHREAD='1',
                 OS_RALLY_MENU_SCRIPT=keys,OS_RALLY_MENU_SCREENSHOTS=str(shots))
        run=subprocess.run([exe,'-game','3','-res',res,'-backend',backend,*mode,'-home',home,'-data',args.data.resolve()],
                           env=env,capture_output=True,text=True,check=True,timeout=120)
        if tag=='probe':log=run.stdout
        pixels={}
        for f in shots.glob('*.ppm'):
            if f.stem.endswith('page9'):
                data=f.read_bytes()
                assert data.split(b'\n',2)[1]==(b'640 480' if name=='rally-3dfx' else b'320 200' if res=='low' else b'640 400')
                pixels[f.name]=hashlib.sha256(data).hexdigest()
            f.unlink()
        if tag=='probe':frames=pixels
        else:assert frames==pixels and len(frames)>40,(name,len(frames))
    rows=[]
    for line in log.splitlines():
        p=line.split()
        if p[:1]==['PREVIEW']:
            objects={int(p[i][4:-3]):tuple(map(int,p[i+1:i+5])) for i in range(4,len(p),5)}
            rows.append((int(p[1]),int(p[2]),float.fromhex(p[3]),objects,[],[]))
        elif p[:1]==['PREVIEW-UI']:rows[-1][4].extend(map(int,p[1:]))
        elif p[:1]==['PREVIEW-SPRITE']:rows[-1][5].append(tuple(map(int,p[1:])))
    original=Preview(name,rows[0][4][1])
    last=-1
    entries=[]
    slots=[]
    for frame,slot,dt,actual,(ticks,n),sprites in rows:
        key={'R':8,'L':4}.get(keys[frame-1],0)
        if frame!=last+1:
            original.restart(slots[-1] if slots else 0)
            entries.append(slot)
            key=0
        selected,poses,art=original.step(key,dt,ticks)
        assert (selected,poses,art)==(slot,actual,sprites),(name,frame,selected,slot,poses,actual,art,sprites)
        last=frame
        slots.append(slot)
    assert entries==[0,1,0] and slots[-1]==0 and set(slots)==set(range(7)),(name,entries,slots)
    return dict(callback=hex(original.entry),frames=len(rows),page_entries=entries,slots=sorted(set(slots)),model_order=original.order)


def compare_frame(args,root,probe,name,backend,pose):
    config=args.data/'CONFIG'/'CHOICE.DAT'
    saved=config.read_bytes()
    disk=bytearray(crypt(saved,False))
    struct.pack_into('<I',disk,0x1c,pose['slot'])
    config.write_bytes(crypt(disk,True))
    try:
        return capture_and_compare(args,root,probe,name,backend,pose)
    finally:
        config.write_bytes(saved)


def capture_and_compare(args,root,probe,name,backend,pose):
    edi={'rally':'STARTL','rally-3dfx':'STRT3FX'}.get(name,name)
    parent=root/(name+'-'+backend)
    shots=parent/'pictures'
    shots.mkdir()
    flags=['-game','3','-data',args.data,'-backend',backend,'-res','low' if edi.endswith('L') else 'high']
    flags+=['-renderer','3dfx'] if edi=='STRT3FX' else ['-colors','65k' if '65' in edi else '256']
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',OS_ONETHREAD='1',
             OS_RALLY_MENU_SCRIPT='DDE.....Q',OS_RALLY_MENU_SCREENSHOTS=str(shots))
    for label,binary in [('observed',probe),('release',args.binary.resolve())]:
        home=parent/label
        home.mkdir()
        run=subprocess.run([binary,*flags,'-home',home],env=env,capture_output=True,check=True,text=True,timeout=60)
        if label=='observed':
            frames=[l.split() for l in run.stdout.splitlines() if l.startswith('PREVIEW ')]
            frame=next(p for p in frames if int(p[-1])==pose['model'][6])
            assert int(frame[2])==pose['slot'] and list(map(int,frame[-4:-1]))==pose['model'][2:5]
            cameras={tuple(map(int,l.split()[1:])) for l in run.stdout.splitlines() if l.startswith('PREVIEW-CAMERA ')}
            assert cameras=={tuple(pose['camera'])},(name,cameras,pose)
            ppm=shots/f'{int(frame[1]):03}-page9.ppm'
            observed=ppm.read_bytes()
            ppm.unlink()
    raw=ppm.read_bytes()
    assert raw==observed
    w,h=pose['width'],pose['height']
    _,size,_,rgb=raw.split(b'\n',3)
    assert tuple(map(int,size.split()))==(w,h)
    expected=array('H',(args.reference/edi/'dos.rgb565').read_bytes())
    assert len(expected)==w*h and len(rgb)==w*h*3
    def error(x,y):
        i=y*w+x;c=expected[i];r=c>>11;g=(c>>5)&63;b=c&31
        return sum(abs(rgb[i*3+k]-v) for k,v in enumerate((r<<3|r>>2,g<<2|g>>4,b<<3|b>>2)))
    areas={}
    for key,box in [('full',(0,0,w,h)),('model',(w//4,h//4,3*w//4,3*h//4)),
                    ('heading',(0,0,w//2,h//7)),('track',(2*w//3,0,w,h//5))]:
        x1,y1,x2,y2=box
        values=[error(x,y) for y in range(y1,y2) for x in range(x1,x2)]
        areas[key]=dict(mean_rgb=round(sum(values)/3/len(values),3),identical=values.count(0),pixels=len(values))
    out=args.output.parent/'frames'/(edi+'-'+backend)
    out.mkdir(parents=True,exist_ok=True)
    (out/'native.ppm').write_bytes(raw)
    return dict(yaw=pose['model'][6],size=[w,h],regions=areas,sha256=hashlib.sha256(raw).hexdigest())


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','data','build','output'):p.add_argument('--'+key,type=Path,required=True)
    p.add_argument('--choice',type=Path,required=True)
    p.add_argument('--reference',type=Path,required=True)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        tmp=Path(d)
        media=tmp/'media'
        media.mkdir()
        for source in args.data.resolve().iterdir():
            if source.name.upper()!='CONFIG':(media/source.name).symlink_to(source)
        config=media/'CONFIG'
        config.mkdir()
        for source in (args.data.resolve()/'CONFIG').iterdir():
            if source.name.upper()!='CHOICE.DAT':(config/source.name).symlink_to(source)
        disk=bytearray(crypt(args.choice.read_bytes(),False))
        struct.pack_into('<I',disk,0x1c,0)
        struct.pack_into('<I',disk,0x24,4)
        (config/'CHOICE.DAT').write_bytes(crypt(disk,True))
        args.data=media
        probe=measured(args.build,tmp)
        report={}
        for name in LOADERS:
            for backend in ('metal','opengl') if name=='rally-3dfx' else ('metal',):
                report[name+'-'+backend]=route(args,tmp,probe,name,backend)
                edi={'rally':'STARTL','rally-3dfx':'STRT3FX'}.get(name,name)
                pose=json.loads((args.reference/edi/'preview.json').read_text())
                report[name+'-'+backend]['frame']=compare_frame(args,tmp,probe,name,backend,pose)
                print(name,backend,report[name+'-'+backend],flush=True)
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
