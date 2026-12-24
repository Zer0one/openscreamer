"""Measure the 3Dfx background before any circuit or car draws, using the production GPU code."""
from array import array
import argparse
import ctypes
import json
from pathlib import Path
import shlex
import struct
import subprocess
import tempfile

from rally_f0_page_routes import profiles
from rally_glide_oracle import GlideImage
from verify_rally_glide_backdrop import check_textures, check_draws, setup_viewport, draw_service
from verify_rally_body_pose import verify_table


class View(ctypes.Structure):
    _fields_=[(n,ctypes.c_float) for n in ('left','right','top','horizon','bottom','u_left','u_right','v_top','v_bottom')]+[(n,ctypes.c_int) for n in ('origin_x','origin_y')]


def library(build,tmp):
    # Link the same renderer objects and embedded shaders as the standalone game.
    link=shlex.split((build/'CMakeFiles/os_render_3dfx_test.dir/link.txt').read_text())
    i=link.index('CMakeFiles/os_render_3dfx_test.dir/tests/render_3dfx.c.o')
    shim=tmp/'view.c'
    shim.write_text('#include "screamerrally/sr_draw_backdrop.h"\nos_3dfx_backdrop view(int h,int p,int c,int rows,int mirror,int textured){ return rally_glide_backdrop_view(h,p,c,rows,mirror,textured); }\n')
    link[i:i+1]=['-dynamiclib','-I'+str(Path('port/src').resolve()),str(shim)]
    path=tmp/'backdrop.dylib'
    link[link.index('-o')+1]=str(path)
    subprocess.run(link,cwd=build,check=True)
    lib=ctypes.CDLL(str(path))
    lib.view.argtypes=[ctypes.c_int]*6
    lib.view.restype=View
    lib.os_3dfx_open_backend.argtypes=[ctypes.c_int,ctypes.c_uint,ctypes.c_uint,ctypes.c_char_p,ctypes.c_size_t]
    lib.os_3dfx_open_backend.restype=ctypes.c_void_p
    lib.os_3dfx_profile.argtypes=[ctypes.c_void_p,ctypes.c_int]
    for name in ('os_3dfx_begin','os_3dfx_end'):
        getattr(lib,name).argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t]
    lib.os_3dfx_rally_backdrop.argtypes=[ctypes.c_void_p,ctypes.POINTER(View),ctypes.c_char_p,ctypes.c_uint16]
    lib.os_3dfx_rally_fog_target.argtypes=[ctypes.c_void_p,ctypes.c_uint32]
    lib.os_3dfx_close.argtypes=[ctypes.c_void_p]
    return lib


def render(lib,backend,view,texture,ground,height):
    err=ctypes.create_string_buffer(512)
    ctx=lib.os_3dfx_open_backend(backend,640,height,err,512)
    assert ctx,err.value
    pixels=(ctypes.c_uint32*(640*height))()
    try:
        assert lib.os_3dfx_profile(ctx,1)==0
        if texture is None:
            lib.os_3dfx_rally_fog_target(ctx,0xffb8b8b8)
        assert lib.os_3dfx_begin(ctx,pixels,ctypes.sizeof(pixels))==0
        assert lib.os_3dfx_rally_backdrop(ctx,ctypes.byref(view),texture,ground)==0
        assert lib.os_3dfx_end(ctx,pixels,ctypes.sizeof(pixels))==0
    finally:
        lib.os_3dfx_close(ctx)
    return array('H',((c>>8&0xf800)|(c>>5&0x7e0)|(c>>3&31) for c in pixels))


def compare(native,dos):
    matched=0
    errors=[0,0,0]
    for a,b in zip(native,dos,strict=True):
        matched+=a==b
        for i,(shift,mask,scale) in enumerate(((11,31,8),(5,63,4),(0,31,8))):
            errors[i]+=abs((a>>shift&mask)-(b>>shift&mask))*scale
    return dict(pixels=len(dos),matched=matched,mean_rgb=sum(errors)/(3*len(dos)))


def check_cameras(original,lib):
    table=int(verify_table()['rally-3dfx'],16)
    report={}
    for name,mirror,centre,rows,offset in [('solo',0,260,400,0),('mirror',1,45,70,28),
                                          ('upper',0,128,198,0),('lower',0,128,198,200)]:
        setup_viewport(original,mirror,322*mirror,offset)
        samples=0
        for pitch in range(0,2048,32):
            heading=(pitch*7+505)&2047
            sine=struct.unpack('<h',original.u.mem_read(table+8*pitch,2))[0]>>1
            original.i(0x798ac,sine)
            original.i(0x81e3c,centre)
            original.i(0x81e24,rows)
            original.i(0x81e0c,0x300000)
            original.i(0x300004,heading)
            original.i(0x123740,1)
            original.execute(0x7b218,0x7b30a)
            triangles=draw_service(original,rows)
            v=lib.view(heading,pitch,centre,rows,mirror,1)
            dy=240 if name=='lower' else 0
            corners=[[v.left,v.top+dy,v.u_left,v.v_top],[v.right,v.top+dy,v.u_right,v.v_top],
                     [v.right,v.horizon+dy,v.u_right,v.v_bottom],[v.left,v.horizon+dy,v.u_left,v.v_bottom]]
            for triangle,indices in zip(triangles[:2],((0,1,2),(0,2,3)),strict=True):
                for actual,index in zip(triangle,indices):
                    assert all(abs(a-b)<.0001 for a,b in zip(actual,corners[index])),(name,pitch,index,actual,corners[index])
            if len(triangles)>2:
                assert abs(triangles[-1][2][1]-v.bottom-dy)<.0001
            samples+=1
        report[name]=samples
    return report


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build',type=Path,default=Path('build/macos-arm64'))
    parser.add_argument('--media',type=Path,default=Path('build/assessment/series/rally-dec'))
    parser.add_argument('--texture',default='MAP32/MAP30.BCK',help='BCK path relative to the extracted game data')
    parser.add_argument('--reference',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    state=json.loads((args.reference/'backdrop.json').read_text())
    dos=array('H');dos.frombytes((args.reference/'before-scenery.rgb565').read_bytes())
    original=GlideImage(Path(profiles['rally-3dfx']['image']).read_bytes())
    check_textures(original,args.media)
    trace=check_draws(original,args.reference/'backdrop.json')
    args.output.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        lib=library(args.build.resolve(),Path(d))
        geometry=check_cameras(original,lib)
        (args.output/'geometry.json').write_text(json.dumps(geometry,indent=2)+'\n')
        pitch,heading=state['camera'][:2]
        mirror=state.get('mirror',0)
        textured=state['arguments'][4]==8
        view=lib.view(heading,pitch,state['centre'],state['height'],mirror,textured)
        triangles=trace['triangles']
        battle=state['height']==198
        ybase=round(state.get('y_offset',0)*1.2) if battle else 0
        if textured:
            assert triangles[0][0]==[view.left,view.top+ybase,view.u_left,view.v_top]
            assert all(abs(a-b)<0.0001 for a,b in zip(triangles[0][2],[view.right,view.horizon+ybase,view.u_right,view.v_bottom]))
        assert abs(triangles[-1][2][1]-view.bottom-ybase)<0.0001
        texture=(args.media/args.texture).read_bytes() if textured else None
        reports={}
        for i,name in enumerate(('metal','opengl'),1):
            image=render(lib,i,view,texture,state['arguments'][3]&65535,240 if battle else 480)
            (args.output/(name+'.rgb565')).write_bytes(image.tobytes())
            # The original can retain pixels of the preceding frame in
            # the final scanline. Measure this independently of the sky.
            if mirror:
                x,y=view.origin_x,view.origin_y
                w,h=round(view.right)-x,round(view.bottom)-y
                native=array('H'); reference=array('H')
                for row in range(h):
                    native.extend(image[row*640:row*640+w])
                    offset=(y+row)*640+x
                    reference.extend(dos[offset:offset+w])
                reports[name]=dict(sky=compare(native,reference))
            elif battle:
                ref=dos[ybase*640:(ybase+240)*640]
                cut=round(view.horizon)*640
                end=round(view.bottom)*640
                reports[name]=dict(sky=compare(image[:cut],ref[:cut]),ground=compare(image[cut:end],ref[cut:end]))
            elif not textured:
                mismatches=[i for i,(a,b) in enumerate(zip(image,dos,strict=True)) if a!=b]
                assert all(i%640==639 for i in mismatches)
                reports[name]=dict(solid=compare(image,dos))
            else:
                cut=int(view.horizon)*640
                reports[name]=dict(sky=compare(image[:cut],dos[:cut]),ground=compare(image[cut:-640],dos[cut:-640]),
                                   last_line=compare(image[-640:],dos[-640:]))
            if i==1:first=image
            else:assert first==image
            print(name,reports[name])
    (args.output/'comparison.json').write_text(json.dumps(reports,indent=2)+'\n')
    assert all(r.get('sky',{}).get('mean_rgb',0)<3 and r.get('solid',{}).get('mean_rgb',0)<1 and r.get('ground',{}).get('mean_rgb',0)<1 for r in reports.values())


if __name__=='__main__':
    main()
