"""Compare the released league award at its nearest settled rotation to the original framebuffer."""
import argparse
import array
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

from verify_rally_spring_reach import link_probe


def observer(build, work):
    header = 'rally_menu_scene_host.h'
    source = Path('port/src', header).read_text()
    anchor = 'rally_draw_menu_objects(&cup,1,&cam,0);'
    assert source.count(anchor) == 1
    trace = 'printf("CUP %zu %d %d\\n",rally_ui->script_at,cam.z,cup.a[1]);'
    (work/header).write_text(source.replace(anchor, trace + anchor))
    for name in ('main.c', 'rally_menu.h'):
        (work/name).write_bytes(Path('port/src', name).read_bytes())
    return link_probe(build.resolve(), work, 'main', work/'main.c')


def pixels(path):
    if path.suffix != '.ppm':
        values = array.array('H')
        values.frombytes(path.read_bytes())
        return values
    _, _, _, raw = path.read_bytes().split(b'\n', 3)
    return [(r >> 3) << 11 | (g >> 2) << 5 | b >> 3 for r,g,b in zip(raw[0::3],raw[1::3],raw[2::3])]


def compare(args, measured, work, edition, backend):
    reference = args.root/'original'/edition
    win = json.loads((reference/'win/award.json').read_text())
    target = win['frames'][-1]
    w,h = target['width'],target['height']
    level = win['league']
    folder = args.root/'installed'/(edition+'-'+backend)
    with tempfile.TemporaryDirectory(dir=work) as directory:
        home = Path(directory)
        profile = home/'openscreamer.rally.profile'
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   OS_NOINTRO='1', OS_ONETHREAD='1')
        flags = ['-game','3','-data',args.data.resolve(),'-res','low' if w==320 else 'high',
                 '-backend',backend,'-home',home]
        flags += ['-renderer','3dfx'] if edition=='STRT3FX' else ['-colors','65k' if '65' in edition else '256']
        def run(binary, keys, **opts):
            return subprocess.run([binary,*flags], env=dict(env,OS_RALLY_MENU_SCRIPT=keys,**opts),
                                  capture_output=True,text=True,check=True,timeout=160).stdout
        run(args.binary.resolve(),'abcEQ')
        raw = bytearray(profile.read_bytes())
        struct.pack_into('<2I',raw,92,level,level+3)
        struct.pack_into('<8I',raw,116,0,level,level+4,0,0,0,0,1)
        struct.pack_into('<I',raw,148,50)
        struct.pack_into('<I',raw,2276,1)
        struct.pack_into('<I',raw,len(raw)-4,zlib.crc32(raw[:-4]))
        profile.write_bytes(raw)
        log = run(measured,'E'+'.'*550+'Q')
        poses = [tuple(map(int,line.split()[1:])) for line in log.splitlines() if line.startswith('CUP ')]
        z, yaw = target['draw_camera_z'], target['draw_yaw']&2047
        def distance(pose):
            return abs(((pose[2]-yaw+1024)&2047)-1024)
        settled = [pose for pose in poses if abs(pose[1]-z)<=1]
        chosen = min(settled,key=distance)
        frame = chosen[0]
        assert distance(chosen)<=5,(edition,chosen,z,yaw)
        profile.write_bytes(raw)
        shots = home/'shots'
        shots.mkdir()
        target_file = shots/f'{frame:03}-page18.ppm'
        for i in range(frame):
            (shots/f'{i:03}-page{18 if i else 6}.ppm').symlink_to(os.devnull)
        run(args.binary.resolve(),'E'+'.'*(frame-1)+'Q',OS_RALLY_MENU_SCREENSHOTS=str(shots))
        saved = folder/str(level)/'win'/'aligned.ppm'
        saved.write_bytes(target_file.read_bytes())
    result = dict(league=level,original_pose=[z,yaw],native_pose=chosen[1:],frame=frame,size=[w,h])
    return measure(reference,folder,result)


def measure(reference,folder,result):
    level=result['league']
    w,h=result['size']
    saved=folder/str(level)/'win'/'aligned.ppm'
    loss=json.loads((reference/'loss/award.json').read_text())
    a,b = pixels(reference/'win/49/dos.rgb565'),pixels(saved)
    c = pixels(reference/'loss/0/dos.rgb565')
    d = pixels(folder/str(loss['league'])/'loss/0.ppm')
    assert all(len(p)==w*h for p in (a,b,c,d))
    def region(y0,y1):
        return range(w*(y0*h//200),w*(y1*h//200))
    def metrics(first,second,indices):
        changed=error=peak=0
        for i in indices:
            v,t=first[i],second[i]
            changed+=v!=t
            delta=(abs((v>>11)-(t>>11))*8,abs(((v>>5)&63)-((t>>5)&63))*4,abs((v&31)-(t&31))*8)
            error+=sum(delta)
            peak=max(peak,*delta)
        return dict(changed=changed,mean_rgb=round(error/(len(indices)*3),3),peak=peak)
    # The loss page supplies the same backdrop without the trophy. Exclude
    # its two label bands before comparing silhouette and surface colour.
    roi=[i for i in region(30,164) if not 63<=i//w*200/h<=111]
    original={i for i in roi if a[i]!=c[i]}
    native={i for i in roi if b[i]!=d[i]}
    def bounds(mask):
        return [min(i%w for i in mask),max(i%w for i in mask),min(i//w for i in mask),max(i//w for i in mask)]
    overlap=len(original&native)/len(original|native)
    ob,nb=bounds(original),bounds(native)
    result.update(cup_iou=round(overlap,4),original_bounds=ob,native_bounds=nb,
                  cup_colour=metrics(a,b,original|native),win_heading=metrics(a,b,region(0,35)),
                  win_caption=metrics(a,b,region(164,195)),loss_labels=metrics(c,d,region(60,115)))
    assert overlap>.9 and max(abs(x-y) for x,y in zip(ob,nb))<=2,result
    for label in ('win_heading','win_caption','loss_labels'):
        assert result[label]['mean_rgb'] < (0.6 if h==480 else 0.001),result
    return result


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('editions',nargs='+')
    p.add_argument('--root',type=Path,default=Path('build/verification/rally-f2/league-prize'))
    p.add_argument('--build',type=Path,default=Path('build/macos-arm64'))
    p.add_argument('--binary',type=Path,default=Path('/Users/andrea/Retro/Apps/OpenScreamer/OpenScreamer.app/Contents/MacOS/openscreamer'))
    p.add_argument('--data',type=Path,default=Path('/Users/andrea/Retro/Apps/OpenScreamer/screamerrally'))
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        work=Path(tmp)
        app=observer(args.build,work)
        for edi in args.editions:
            for backend in ('metal','opengl') if edi=='STRT3FX' else ('metal',):
                result=compare(args,app,work,edi,backend)
                print(edi,backend,result,flush=True)
                (args.root/'installed'/(edi+'-'+backend)/'frame.json').write_text(json.dumps(result,indent=2)+'\n')
