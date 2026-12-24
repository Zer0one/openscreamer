"""Compare menu bank reads, accepted palette and submitted car poses in six game profiles."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import zlib

from verify_rally_car_motion import check
from verify_rally_menu_banks import member, bank_arguments, LOADERS
from verify_rally_spring_reach import link_probes, source_copy
from rally_f0_page_routes import profiles, read


def measured(build,tmp):
    source_copy(tmp)
    src=Path('port/src')
    port=(src/'host/port.c').read_text()
    anchor='        return packed_open(path + 10);'
    assert port.count(anchor)==1
    port=port.replace(anchor,'''    {
        FILE *stream=packed_open(path+10);
        if(stream)printf("bank %s\\n",path+10);
        return stream;
    }''')
    (tmp/'host/port.c').write_text(port)
    menu=(src/'screamerrally/sr_menu.h').read_text()
    anchor='  if(page==6 && k->race.mode!=RALLY_CHAMPIONSHIP){'
    assert menu.count(anchor)==1
    menu=menu.replace(anchor,'''  printf("page-palette %d %08x\\n",page,rally_crc32(0,g_pal,sizeof g_pal));
'''+anchor)
    anchor='   const rally_page_banks *next=rally_banks_for_page(owner);'
    assert menu.count(anchor)==1
    menu=menu.replace(anchor,'   printf("resource-page %d\\n",owner);\n'+anchor)
    banks=(src/'screamerrally/sr_menu_banks.h').read_text()
    anchor='  *active^=bit;'
    assert banks.count(anchor)==1
    banks=banks.replace(anchor,'  printf("geometry %d\\n",acquire?bank:-bank);\n'+anchor)
    (tmp/'screamerrally/sr_menu_banks.h').write_text(banks)
    # The scene header includes the bank implementations relative to its own directory.
    (tmp/'screamerrally/sr_menu.h').write_text(menu)
    scene=(src/'screamerrally/sr_menu_scene_host.h').read_text()
    anchor='   eye[0]=0;eye[1]=800;eye[2]=-1100;'
    assert scene.count(anchor)==1
    scene=scene.replace(anchor,'''   printf("selector %s %d %a %d %d %d %d\\n",o->name,page,dt,o->x,o->y,o->z,o->a[1]);
'''+anchor)
    (tmp/'screamerrally/sr_menu_scene_host.h').write_text(scene)
    (tmp/'main.c').write_text((src/'main.c').read_text())
    return link_probes(build,tmp,{name:tmp/(name+'.c') for name in ('main','host/port')})


def palette_crc(asset,index):
    bank,name=asset.split('/')
    dac=member(bank,name,index)
    colours=[]
    for r,g,b in zip(dac[::3],dac[1::3],dac[2::3]):
        r >>= 1
        b >>= 1
        colours.append(0xff000000|(r<<3|r>>2)<<16|(g<<2|g>>4)<<8|(b<<3|b>>2))
    return zlib.crc32(struct.pack('<256I',*colours))


def other_pages(args,probe,home,params,colour,name):
    archives=read('asset-index')['archives']
    pages={}
    visits=[('setup','DDEEEDE RRE...Q'.replace(' ',''),[1,2],{}),
            ('preview','DDE.Q',[11],{'OS_RALLY_UTILITY_FIXTURE':'1'}),
            ('cup','E..Q',[18],{})]
    for label,keys,required,extra in visits:
        reference=None
        for tag,binary in [('probe',probe),('release',args.binary.resolve())]:
            d=home/(label+'-'+tag)
            shots=d/'shots'
            shots.mkdir(parents=True)
            profile=d/'openscreamer.rally.profile'
            seed=bytearray((home/'probe'/'openscreamer.rally.profile').read_bytes())
            if label=='preview':
                struct.pack_into('<2I',seed,92,1,4)
                struct.pack_into('<8I',seed,116,1,1,0,0,0,1,0,1)
            elif label=='cup':
                struct.pack_into('<8I',seed,116,0,0,4,0,0,1,0,1)
                struct.pack_into('<I',seed,2276,1)
            struct.pack_into('<I',seed,len(seed)-4,zlib.crc32(seed[:-4]))
            profile.write_bytes(seed)
            env=dict(os.environ,SDL_AUDIODRIVER='dummy',SDL_VIDEODRIVER='dummy',OS_NOINTRO='1',OS_ONETHREAD='1',
                     OS_RALLY_MENU_SCRIPT=keys,OS_RALLY_MENU_SCREENSHOTS=str(shots),**extra)
            run=subprocess.run([binary,*params,'-home',d],env=env,text=True,capture_output=True,timeout=100,check=True)
            frames={f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in shots.glob('*.ppm')}
            if tag=='release':
                assert frames==reference,(name,label)
                continue
            reference=frames
            pages[label+'_resources']=resource_route(name,run.stdout)
            crc={int(p):int(v,16) for p,v in re.findall(r'^page-palette (\d+) (\w+)',run.stdout,re.M)}
            for page in required:
                assert page in crc,(label,crc)
                if colour=='256':
                    asset={1:'MENU11/MAP3.COL',2:'MENU11/MAP3.COL',11:'MAPS1/MAPS.COL',18:'LOGO1/LOGO2.COL'}[page]
                    assert crc[page]==palette_crc(asset,archives),(name,page)
                pages[page]=dict(frame_count=sum(f.endswith(f'page{page}.ppm') for f in frames),
                                 palette_crc32=hex(crc[page]) if colour=='256' else None)
                assert pages[page]['frame_count']
            if colour!='256':
                assert not re.findall(r'^bank .*\.COL$',run.stdout,re.M|re.I),(name,label)
    return pages


def resource_route(name,log):
    from verify_rally_page_banks import GEOMETRY, original_lists
    image=Path(profiles[name]['image']).read_bytes()
    tables=original_lists(name,image)
    previous=[]
    resident=set()
    result=[]
    for block in re.split(r'^resource-page ',log,flags=re.M)[1:]:
        page,lines=block.split('\n',1)
        page=int(page)
        # The legacy utility fixture opens a flat page before following
        # the Championship callback. It has no separate retail page record.
        _,(acquire,before,after)=tables[20 if page==3 else page]
        expected=[]
        for bank in (*previous,*before):
            if bank in resident:
                expected.append(-bank)
                resident.remove(bank)
        for bank in acquire:
            if bank in GEOMETRY and bank not in resident:
                expected.append(bank)
                resident.add(bank)
        actual=list(map(int,re.findall(r'^geometry (-?\d+)$',lines,re.M)))
        assert actual==expected,(name,page,actual,expected)
        opens=re.findall(r'^bank (.+)$',lines,re.M)
        # Reacquisition reads each geometry from packed media. SCR and palettes
        # can have independent clients during the same transition.
        geometry=[s.split('/')[-1] for s in opens if s.endswith(('.3DX','.UNR','.MMP'))]
        want=[]
        if 5 in actual:want+=['MAP1.UNR','MAP1.MMP','ASHADOW.3DX',*(f'A{i}OBJ.3DX' for i in range(1,6)),*(f'A{i}COPPA.3DX' for i in range(1,5))]
        if 6 in actual:want += [f'AUTO{i}.3DX' for i in range(1,6)]
        if 7 in actual:want += ['A'+chr(c)+'.3DX' for c in range(65,91)]+['ADEL.3DX','AENTER.3DX']
        if 9 in actual:want += [f'AMAP{i}-VS.3DX' for i in range(1,8)]
        assert sorted(geometry)==sorted(want),(name,page,geometry,want)
        backgrounds=[s for s in opens if s.endswith('.BKK')]
        assert len(backgrounds)==(4 in acquire),(name,page,backgrounds)
        previous=after
        result.append(dict(page=page,changes=actual,models_and_maps=len(geometry),backgrounds=backgrounds))
    assert result
    return result


def route(args,probe,home,name,res,colour,backend):
    # Visit the native name, main, Arcade, car and transmission pages.
    # Change vehicle repeatedly, then visit the track model in Time Attack.
    keys='abcEEE'+'.DD..D..UU..E....X.D..E...XXX'+'DDE..R.L.X.X..Q'
    report={}
    with tempfile.TemporaryDirectory() as d:
        pictures=Path(d)
        env=dict(os.environ,SDL_AUDIODRIVER='dummy',SDL_VIDEODRIVER='dummy',OS_ONETHREAD='1',
                 OS_NOINTRO='1',OS_RALLY_MENU_SCRIPT=keys,OS_RALLY_MENU_SCREENSHOTS=str(pictures))
        params=['-game','3','-data',args.data.resolve(),'-res',res,'-backend',backend]
        params+=['-renderer','3dfx'] if colour=='3dfx' else ['-colors',colour]
        reference={}
        for tag,exe in [('probe',probe),('production',args.binary.resolve())]:
            sub=home/tag
            sub.mkdir(parents=True)
            cmd=[exe,*params,'-home',sub]
            run=subprocess.run(cmd,env=env,text=True,capture_output=True,timeout=100,check=True)
            frames={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in pictures.glob('*.ppm')}
            for p in pictures.glob('*.ppm'):
                page=int(p.stem.split('-page')[1])
                if page in (12,13):
                    with p.open('rb') as ppm:
                        assert ppm.readline().strip()==b'P6'
                        size=tuple(map(int,ppm.readline().split()))
                    expected=(640,480) if colour=='3dfx' else (640,400) if res=='high' else (320,200)
                    assert size==expected,(name,backend,page,size,expected)
                p.unlink()
            if tag=='probe':
                reference=frames
                log=run.stdout
            else:
                assert frames==reference and len(frames)>=35,(name,[f for f in set(frames)|set(reference) if frames.get(f)!=reference.get(f)])
        report['production_frames_matched']=len(reference)
    report['residency']=resource_route(name,log)
    poses=[]
    for car,page,dt,x,y,z,yaw in re.findall(r'^selector AUTO(\d) (\d+) (\S+) (-?\d+) (-?\d+) (-?\d+) (\d+)$',log,re.M):
        poses.append((int(car)-1,int(page=='13'),float.fromhex(dt),int(x),int(y),int(z),int(yaw)))
    assert {r[0] for r in poses}==set(range(4)) and {r[1] for r in poses}=={0,1}
    pages=read('menu-slot-variants')[name]['page_pointer_correspondences']
    report['poses']=check(name,int(pages['0x35b14']['entry'],16),live=poses)
    image=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    banks=bank_arguments(name,image)
    resolved=set(re.findall(r'^bank (.+)$',log,re.M))
    selected={}
    for fmt,prefix in [('menu%c%c.dat','MENU1'),('cars%c0%c.dat','CARS10'),
                       ('envm%c%c.dat','ENVM1'),('logo%c.dat','LOGO'),('maps%c.dat','MAPS')]:
        bank=prefix+banks[fmt][0]
        opened={s.split('/')[0] for s in resolved if re.fullmatch(prefix+'[12]/.*\\.(MLB|3DX|UNR|MMP)',s,re.I)}
        assert opened=={bank},(fmt,name,opened)
        selected[fmt]=bank
    graf={s for s in resolved if re.match('GRAF[12]/',s) and s.endswith(('.BKK','.FNT','.SPR'))}
    assert {s.split('/')[0] for s in graf}=={'GRAF2'} and {s.split('.')[-1] for s in graf}=={'FNT','SPR','BKK'}
    report.update(banks=selected,graf=sorted(graf))
    if colour=='256':
        crc={int(p):int(v,16) for p,v in re.findall(r'^page-palette (\d+) (\w+)',log,re.M)}
        groups={17:'LOGO1/LOGO.COL',0:'LOGO1/LOGO2.COL',12:'MENU11/MAP3.COL',13:'MENU11/MAP3.COL',9:'MAPS1/MAPS.COL'}
        index=read('asset-index')['archives']
        for page,asset in groups.items():
            assert crc.get(page)==palette_crc(asset,index),(name,page,asset,crc.get(page))
        report['palette_by_page']={p:hex(crc[p]) for p in groups}
    report['other_pages']=other_pages(args,probe,home,params,colour,name)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('build','binary','data','output'):
        p.add_argument('--'+k,type=Path,required=True)
    args=p.parse_args()
    report={}
    with tempfile.TemporaryDirectory() as d:
        tmp=Path(d)
        my=measured(args.build.resolve(),tmp)
        for name,res,colour,backend in [('rally','low','256','metal'),('STARTH','high','256','metal'),
             ('START65L','low','65k','metal'),('START65H','high','65k','metal'),
             ('rally-3dfx','high','3dfx','metal'),('rally-3dfx','high','3dfx','opengl')]:
            tag=name+'-'+backend
            report[tag]=route(args,my,tmp/tag,name,res,colour,backend)
            print(tag,report[tag]['poses'],flush=True)
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
