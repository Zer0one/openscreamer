"""Capture the same ranked Arcade car and rear camera in DOS and the installed port."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import run as play_original
from rally_f0_page_routes import profiles
from verify_rally_fog_sequence import fixtures, replay_media, MENU


def course_regions(path, crop_low=False):
    # Average small tiles before comparing the background. Moving clouds
    # differ between draws; a polygon covering the course survives averaging.
    crop='crop=iw:200:0:0,' if crop_low else ''
    return subprocess.check_output(['ffmpeg','-v','error','-i',path,'-vf',
        crop+'scale=32:20:flags=area','-f','rawvideo','-pix_fmt','rgb24','-'])


def compare_course(original,native,edition):
    reference=course_regions(original,edition=='START65L')
    picture=course_regions(native)
    errors={}
    for label,rows in [('sky',range(1,8)),('road',range(9,13))]:
        indices=[(y*32+x)*3+c for y in rows for x in range(2,30) for c in range(3)]
        errors[label]=round(sum(abs(reference[i]-picture[i]) for i in indices)/len(indices),3)
    assert errors['road']<10 and errors['sky']<25,(edition,errors)
    return errors


def compare_frame(original, native, edition):
    source=subprocess.check_output(['ffmpeg','-v','error','-i',original,'-f','rawvideo','-pix_fmt','rgb24','-'])
    size=subprocess.check_output(['ffprobe','-v','error','-show_entries','stream=width,height',
                                  '-of','csv=p=0:s=x',original])
    dx,dy=map(int,size.split(b'x'))
    _,size,_,picture=native.read_bytes().split(b'\n',3)
    w,h=map(int,size.split())
    # REFSCREEN preserves the VGA backing surface. START65L writes its
    # 200 scanlines at the top. Indexed L doubles them to fill 400.
    active_h=200 if edition=='START65L' else dy
    scale=w//320
    expected=actual=0
    differences=0
    for y in range(h*90//100,h*985//1000):
        for x in range(7*scale,147*scale):
            i=((y*active_h//h)*dx+x*dx//w)*3
            j=(y*w+x)*3
            a=min(source[i:i+3])>=217
            b=min(picture[j:j+3])>=217
            expected+=a
            actual+=b
            differences+=a!=b
    assert expected>400 and differences==0,(edition,expected,actual,differences)
    # Interior of the rear glass on car 22 in this particular rear-chase
    # recording. Express it in the game's 640 by 400 coordinate system.
    error=[]
    for xmin,xmax in ((280,313),(325,358)):
        total=pixels=0
        for y in range(244*h//400,268*h//400):
            for x in range(xmin*w//640,xmax*w//640):
                i=((y*active_h//h)*dx+x*dx//w)*3
                j=(y*w+x)*3
                total+=sum(abs(source[i+c]-picture[j+c]) for c in range(3))
                pixels+=1
        error.append(round(total/(3*pixels),3))
    # Interior of the whole rear window, including the upper panes and
    # centre join. Coordinates are relative to the original 640x400 view.
    pixels=exact=total=largest=0
    for y in range((237*h+399)//400,275*h//400):
        fraction=(y*400/h-237)/38
        for x in range(round((270-fraction*21)*w/640),round((362+fraction*20)*w/640)):
            i=((y*active_h//h)*dx+x*dx//w)*3
            j=(y*w+x)*3
            delta=[abs(source[i+c]-picture[j+c]) for c in range(3)]
            pixels+=1
            total+=sum(delta)
            exact+=max(delta)==0
            largest=max(largest,max(delta))
    return dict(white_caption_pixels=expected,glass_mean_rgb_error=error,
                window_interior=dict(pixels=pixels,exact=exact,mean=round(total/(3*pixels),4),maximum=largest))


def reflection_loop(image):
    motion=bytes.fromhex('8b45088b5d0c8b4d102b45242b5d282b4d2c')
    assert image.count(motion)==1
    return image.index(motion)-0xbb3b3


def read_reflected_vertices(code,read,word):
    normals=word(word(code+0xbb387))
    count=word(normals)
    assert 0<count<2048
    actor=word(word(code+0xbb395)) & 0x3fffffff
    packed=read(word(code+0xbb5aa+2),6*count)
    return dict(actor=struct.unpack('<16i',read(actor,64)),
                scroll=[word(code+0xbb6ac),word(code+0xbb6b4)],
                matrix=struct.unpack('<12i',read(word(word(code+0xbb5f0+0x113))+0x118,48)),
                normals_sha=hashlib.sha256(read(normals+4,12*count)).hexdigest(),
                points=list(struct.iter_unpack('<3i',read(word(code+0xbb59e+2),12*count))),
                uv=[struct.unpack_from('<2h',packed,6*i) for i in range(count)])


def dos_sample(args, output, tmp, base, cmd, arm, wait, read, word, fetch, index, car):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[name]['image']).read_bytes()
    signature=bytes.fromhex('f6c780750ef6c7047510')
    assert image.count(signature)==1
    selector=image.index(signature)-6
    assert image[selector+0x26]==0xa1
    camera=word(word(base+selector+0x27))
    def state():
        return dict(record=word(index),view=word(camera+0xae4),
                    body=struct.unpack('<3i',read(car+0x4d8,12)),
                    eye=struct.unpack('<3i',read(camera+0x48,12)))
    cmd('EXEC REFKEY F4 1')
    for _ in range(75):
        arm(fetch)
        wait([fetch])
        if word(index)==15:
            cmd('EXEC REFKEY F4 0')
    start=state()
    assert start['record']==75 and start['view']==3,start
    if args.writes:
        assert args.exe in ('START65H','START65L')
        high=args.exe=='START65H'
        entry=0xe2d80 if high else 0xe38a8
        clear=0xe357d if high else 0xe409d
        shaded=0xe369c if high else 0xe41bc
        width=640 if high else 320
        arm(clear,shaded)
        wait([clear,shaded],40)
        rows=word(base+clear-0x62)
        # Both reflection rasterizers embed relocated pointers to the active
        # destination and scanline table in their directed-span setup.
        slot=image.rindex(bytes.fromhex('0335'),entry,clear)+2
        surface=word(base+slot)
        assert (word(rows),word(rows+4))==(0,2*width)
        glass=0xda73b if high else 0xdb30b
        reciprocal=word(base+image.rindex(bytes.fromhex('0faf04ad'),glass-0x1800,glass)+4)
        (output/'column-reciprocals.json').write_text(json.dumps(list(
            struct.unpack('<401i',read(reciprocal,401*4))))+'\n')
        assert 'observer ready' in cmd(f'EXEC REFGLASS {base:x} {surface:x} {width}')
    prior=set(output.glob('*.png'))
    cmd('EXEC REFSCREEN')
    for _ in range(10):
        arm(fetch)
        wait([fetch])
        shots=set(output.glob('*.png'))-prior
        if shots:
            break
    assert len(shots)==1,(output,shots)
    shot,=shots
    shot.replace(output/'dos.png')
    result=dict(before=start,after=state())
    (output/'dos-frame.json').write_text(json.dumps(result,indent=2)+'\n')
    print(result,flush=True)
    if args.writes:
        while word(index)<91:
            arm(fetch)
            wait([fetch],60)
        assert 'observer closed' in cmd('EXEC REFGLASS')
        writes=(tmp/'GLASS.CSV').read_bytes()
        (output/'dos-writes.csv').write_bytes(writes)
        uv=(tmp/'GLASSUV.CSV').read_bytes()
        (output/'dos-texels.csv').write_bytes(uv)
        (output/'dos-layers.csv').write_bytes((tmp/'LAYERS.CSV').read_bytes())
        assert len(writes.splitlines())>12 and len(uv.splitlines())>=12
    if args.vertices:
        # The four software images and Glide share this vertex loop. All
        # pointer operands are resolved after loading the selected image.
        procedure=reflection_loop(image)
        pc=procedure+0xbb69f
        rows=[]
        for _ in range(40):
            arm(pc,fetch)
            if wait([pc,fetch])==fetch:
                if rows:
                    break
                continue
            rows.append(read_reflected_vertices(base+procedure,read,word))
        assert rows
        (output/'original-uv.json').write_text(json.dumps(rows)+'\n')


def run(args):
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        choice,files=fixtures(root,args.choice,args.recording,(args.condition,))
        raw=bytearray(files[0].read_bytes())
        # First entrant, original 44-byte block, model index 2 (car number 22).
        struct.pack_into('<I',raw,344+16+4,2)
        files[0].write_bytes(raw)
        args.replay=files[0]
        if not args.reuse_dos:
            play_original(args,choice=choice,sample=lambda *params:dos_sample(args,*params))
        if getattr(args,'vertex_record',None) is not None:
            run_native(args,root,choice,files,args.vertex_record)
        else:
            reference=json.loads((args.output/'dos-frame.json').read_text())['before']
            run_native(args,root,choice,files,reference['record'],reference)


def run_native(args,root,choice,files,index,reference=None):
    media=replay_media(root,args.data,choice,files)
    colours='3dfx' if args.exe=='STRT3FX' else '65k' if '65' in args.exe else '256'
    res='low' if args.exe.endswith('L') else 'high'
    for backend in (('metal','opengl') if colours=='3dfx' else ('metal',)):
        home=root/backend
        home.mkdir()
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',OS_ONETHREAD='1')
        renderer=['-renderer','3dfx'] if colours=='3dfx' else ['-colors',colours]
        command=[args.binary.resolve(),'-game','3','-home',home,'-data',media,'-res',res,'-backend',backend,*renderer]
        subprocess.run(command,env=dict(env,OS_RALLY_MENU_SCRIPT=MENU+'XQ'),capture_output=True,check=True,timeout=90)
        shot=args.output/(backend+'.ppm')
        env.update(OS_RALLY_RACE_KEYS='.'*getattr(args,'camera_delay',0)+'4',OS_RALLY_CAMERA_LOG='1',OS_RALLY_NAME_TRACE='1',
                   OS_RALLY_MENU_SCRIPT=MENU+'RRRREQ',OS_RALLY_RACE_CAPTURE=str(shot),OS_RALLY_FRAMES=str(index))
        proc=subprocess.run(command,env=env,capture_output=True,check=True,text=True,timeout=90)
        (args.output/(backend+'.log')).write_text(proc.stdout+proc.stderr)
        rows=[dict(v.split('=') for v in line.split()[2:]) for line in proc.stdout.splitlines()
              if line.startswith('Rally camera:') and 'view=3 ' in line]
        assert shot.stat().st_size>10000 and rows
        native={key:[int(v) for v in rows[-1][key].split(',')] for key in ('body','eye')}
        if reference is not None:
            assert native['body']==reference['body'],(backend,native,reference)
            assert max(abs(a-b) for a,b in zip(native['eye'],reference['eye']))<=2,(backend,native,reference)
            native.update(compare_frame(args.output/'dos.png',shot,args.exe))
            if getattr(args,'check_course',False):
                native['course_mean_rgb_error']=compare_course(args.output/'dos.png',shot,args.exe)
        (args.output/(backend+'.json')).write_text(json.dumps(native,indent=2)+'\n')
        print(backend,native,flush=True)


if __name__=='__main__':
    p=arguments()
    for name in ('choice','recording','data','binary'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--reuse-dos',action='store_true')
    p.add_argument('--check-course',action='store_true',help='Check the daylight China starting grid against the DOS frame')
    p.add_argument('--camera-delay',type=int,choices=range(16),default=0,help='Replay updates before pressing F4 in the native game')
    p.add_argument('--condition',type=int,choices=(0,1,2),default=0,help='Original replay weather field (day, night, fog)')
    p.add_argument('--vertices',action='store_true',help='Capture original reflected coordinates and transforms')
    p.add_argument('--writes',action='store_true',help='Observe twelve original high-colour framebuffer cells')
    p.set_defaults(pro_track=None,fresh_profile=False,profile=None,menu_team=None,ghost=False,
                   observe=False,traffic=False,timeout=70)
    run(p.parse_args())
