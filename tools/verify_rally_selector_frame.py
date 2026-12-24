"""Measure the visible selected car against the DOS image at the closest playable rotation."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

from verify_rally_spring_reach import link_probe, source_copy


def measured(build,root):
    source_copy(root)
    name='screamerrally/sr_menu_scene_host.h'
    s=Path('port/src',name).read_text()
    marker='rally_draw_menu_objects(objects,count,&cam);'
    assert s.count(marker)==1
    before="""static uint16_t backdrop[FB_MAXW*(FB_MAXH+TALL_ROWS)];
  if(os_renderer() && page==12 && choice->car==2)
      for(int q=0;q<FB_W*FB_H;q++)backdrop[q]=os_pack565(os_pixel_rgb(fb[q],g_pal));
  """
    s=s.replace(marker,before+marker+r'''
  if(page==12 && choice->car==2){
      static int best=2049;
      int yaw=objects[0].a[1],target=atoi(getenv("SELECTOR_YAW"));
      int distance=abs(((yaw-target+1024)&2047)-1024);
      if(distance<best){
          best=distance;
          FILE *f=fopen(getenv("SELECTOR_MASK"),"wb");
          if(!f)abort();
          for(int i=0;i<FB_W*FB_H;i++)fputc(os_renderer()?backdrop[i]!=os_pack565(os_pixel_rgb(fb[i],g_pal)):idb[i]>=0,f);
          fclose(f);
          printf("SELECTED %zu %d %d %d %d %d %d %d %d\n",rally_ui->script_at,yaw,
                 cam.x,cam.y,cam.z,cam.a[0],cam.a[1],cam.a[2],distance);
      }
  }
''')
    (root/name).write_text(s)
    (root/'screamerrally/sr_menu.h').write_bytes(Path('port/src/screamerrally/sr_menu.h').read_bytes())
    src=root/'main.c'
    src.write_text(Path('port/src/main.c').read_text())
    return link_probe(build.resolve(),root,'main',src)


def compare(args,exe,ref,out,work,edition,backend):
    pose=json.loads((ref/'selector.json').read_text())
    yaw=pose['object'][6]&2047
    keys='abcEEE.DD'+'.'*210+'Q'
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',
             OS_ONETHREAD='1',OS_RALLY_NAME_TRACE='1',
             SELECTOR_MASK=str(work/'car.mask'),SELECTOR_YAW=str(yaw))
    flags=['-game','3','-data',args.data.resolve(),'-res','low' if edition.endswith('L') else 'high','-backend',backend]
    flags+=['-renderer','3dfx'] if edition=='STRT3FX' else ['-colors','65k' if '65' in edition else '256']
    def play(binary,home,env):
        home.mkdir()
        return subprocess.run([binary,*flags,'-home',home],env=env,capture_output=True,check=True,text=True,timeout=120)
    run=play(exe,work/'observed',dict(env,OS_RALLY_MENU_SCRIPT=keys))
    samples=[list(map(int,l.split()[1:])) for l in run.stdout.splitlines() if l.startswith('SELECTED ')]
    assert samples,run.stdout[-1800:]
    frame,angle,*camera,distance=samples[-1]
    assert distance<=8 and len(camera)==6,(frame,angle,yaw,camera)
    # Keep one screenshot from the release. The other script frame paths
    # are disposable in this private test directory.
    shots=work/'shots'
    shots.mkdir()
    target=shots/f'{frame:03}-page12.ppm'
    for i in range(frame+1):
        for page in (0,17,20,8,9,12,11):
            f=shots/f'{i:03}-page{page}.ppm'
            if f!=target:f.symlink_to(os.devnull)
    play(args.binary.resolve(),work/'release',dict(env,OS_RALLY_MENU_SCRIPT=keys[:frame]+'Q',OS_RALLY_MENU_SCREENSHOTS=str(shots)))
    raw=target.read_bytes()
    (out/'native.ppm').write_bytes(raw)
    _,size,_,px=raw.split(b'\n',3)
    w,h=map(int,size.split())
    if edition=='STRT3FX':
        assert (w,h)==(640,480),(backend,w,h)
    if edition=='STRT3FX' and not (ref/'dos.rgb565').is_file():
        source=['-i',ref/'display.png']
    else:
        dw,dh=pose['width'],pose['height']
        assert (w,h)==(dw,dh),(edition,w,h,dw,dh)
        source=['-f','rawvideo','-pixel_format','rgb565le','-video_size',f'{dw}x{dh}',
                '-i',ref/'dos.rgb565']
    dos=subprocess.check_output(['ffmpeg','-v','error',*source,'-f','rawvideo','-pix_fmt','rgb24','-'])
    mask=(work/'car.mask').read_bytes()
    assert len(mask)==w*h and len(px)==len(dos)==3*w*h
    indices=[i for i in range(w*h) if mask[i]]
    assert len(indices)>1200
    err=sum(abs(dos[3*i+k]-px[3*i+k]) for i in indices for k in range(3))
    assert camera==pose['camera'][3:]+pose['camera'][:3],(edition,camera,pose)
    result=dict(width=w,height=h,original_yaw=yaw,native_yaw=angle,native_camera=camera,original_camera=pose['camera'][3:]+pose['camera'][:3],
                pixels=len(indices),mean_car_rgb_error=round(err/(3*len(indices)),3),
                installed_frame_sha256=hashlib.sha256(raw).hexdigest())
    (out/'car.mask').write_bytes(mask)
    (out/'comparison.json').write_text(json.dumps(result,indent=2)+'\n')
    print(edition,result,flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('editions',nargs='+',choices=['START65H','START65L','STARTL','STARTH','STRT3FX'])
    for k in ('reference','output','build','binary','data'):p.add_argument('--'+k,type=Path,required=True)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        app=measured(args.build,root)
        for edi in args.editions:
            for backend in (('metal','opengl') if edi=='STRT3FX' else ('metal',)):
                key=edi+'-'+backend if edi=='STRT3FX' else edi
                work=root/key
                work.mkdir()
                out=args.output/key
                out.mkdir(parents=True,exist_ok=True)
                compare(args,app,args.reference/edi,out,work,edi,backend)
