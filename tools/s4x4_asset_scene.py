#!/usr/bin/env python3
"""Render a static, independently decoded Defender on cached terrain with POD Metal.

This diagnostic has no PE loader, Win32 services or game loop. It samples
original base textures and stored wheel anchors, with a chosen static pose.
It does not reproduce suspension, glass reflections, lighting or terrain textures.
"""
from __future__ import annotations

import argparse
from collections import defaultdict
from contextlib import ExitStack
import ctypes as C
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import zlib

from s4x4_cod import CodArchive, CodError, CodOverlay
from s4x4_model import analyze_part, counted_records, gl_face_uvs
from s4x4_materials import decode_gl_base, defender_materials
from s4x4_terrain import analyze_terrain, TerrainSettings
from s4x4_terrain_cells import cell_triangles

WIDTH, HEIGHT = 1000, 750


class Vertex(C.Structure):
    _fields_ = [(name,C.c_float) for name in 'x y ooz oow r g b a sow tow q pad'.split()]


class State(C.Structure):
    _fields_ = [('p',C.c_uint32*32),('f',C.c_float*80)]


assert C.sizeof(Vertex) == 48 and C.sizeof(State) == 448


def png(path: Path, rgba: bytes, width: int, height: int) -> None:
    def chunk(tag, data):
        return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data))
    rows=b''.join(b'\0'+rgba[i*width*4:(i+1)*width*4] for i in range(height))
    path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',width,height,8,6,0,0,0))+
                     chunk(b'IDAT',zlib.compress(rows))+chunk(b'IEND',b''))


class MetalPreview:
    def __init__(self, pod: Path, output: Path):
        source=pod/'src/macos/glide_metal.m'
        shader=pod/'build/native-glide/src/portable/glide_shaders.h'
        library=output/'libassetmetal.dylib'
        command=['clang','-dynamiclib','-O2','-fno-objc-arc','-I'+str(pod/'src/portable'),
                 '-I'+str(shader.parent),str(source),'-framework','Foundation','-framework','Metal',
                 '-o',str(library)]
        subprocess.run(command,check=True,capture_output=True,text=True)
        self.provenance=dict(source=str(source),source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                             shader_sha256=hashlib.sha256(shader.read_bytes()).hexdigest(),command=command)
        # The POD MIT notice accompanies the derived private library.
        (output/'POD-LICENSE.txt').write_bytes((pod/'LICENSE').read_bytes())
        self.lib=C.CDLL(str(library))
        signatures={
            'open':([C.c_uint,C.c_uint,C.c_char_p,C.c_size_t],C.c_void_p),
            'close':([C.c_void_p],None),
            'clear':([C.c_void_p,C.c_uint32],C.c_int),
            'texture':([C.c_void_p,C.c_uint,C.c_uint,C.c_uint,C.c_uint,C.c_void_p,C.c_size_t],C.c_int),
            'draw':([C.c_void_p,C.POINTER(State),C.POINTER(Vertex),C.c_uint,C.c_int],C.c_int),
            'read':([C.c_void_p,C.c_void_p,C.c_size_t],C.c_int)}
        for name,(args,result) in signatures.items():
            fn=getattr(self.lib,'pod_glide_gpu_'+name);fn.argtypes=args;fn.restype=result
        error=C.create_string_buffer(512)
        self.gpu=self.lib.pod_glide_gpu_open(WIDTH,HEIGHT,error,len(error))
        if not self.gpu:
            raise RuntimeError(error.value.decode())
        self.check(self.lib.pod_glide_gpu_clear(self.gpu,0xff25394c))

    @staticmethod
    def check(status):
        if status:
            raise RuntimeError('POD Metal rejected the preview operation')

    def texture(self, slot, width, height, rgba):
        # Native API accepts packed BGRA bytes.
        bgra=bytes(v for i in range(0,len(rgba),4) for v in (rgba[i+2],rgba[i+1],rgba[i],rgba[i+3]))
        pixels=C.create_string_buffer(bgra)
        self.check(self.lib.pod_glide_gpu_texture(self.gpu,slot,width,height,1,pixels,len(bgra)))

    def draw(self, vertices, material=None):
        state=State()
        for index,value in {0:WIDTH,1:HEIGHT,2:1,3:1,4:1,9:1,14:1,16:4,18:4,22:WIDTH,23:HEIGHT}.items():
            state.p[index]=value
        if material is not None:
            for index,value in {4:3,5:1,7:1,9:2,15:material+1,24:1,25:1,29:1}.items():
                state.p[index]=value
            state.f[4]=state.f[5]=1
        for start in range(0,len(vertices),4095):
            batch=vertices[start:start+4095]
            array=(Vertex*len(batch))(*batch)
            self.check(self.lib.pod_glide_gpu_draw(self.gpu,C.byref(state),array,len(batch),0))

    def finish(self,path):
        try:
            pixels=C.create_string_buffer(WIDTH*HEIGHT*4)
            self.check(self.lib.pod_glide_gpu_read(self.gpu,pixels,len(pixels)))
            data=pixels.raw
            rgba=bytes(v for i in range(0,len(data),4) for v in (data[i+2],data[i+1],data[i],data[i+3]))
            png(path,rgba,WIDTH,HEIGHT)
            return hashlib.sha256(rgba).hexdigest()
        finally:
            self.lib.pod_glide_gpu_close(self.gpu)
            self.gpu=None


def project(position, target, scale, colour, uv=(0.,0.)):
    x,y,z=(position[k]-target[k] for k in range(3))
    horizontal=.8*x-.6*z
    depth=.6*x+.8*z
    vertical=.94*y+.34*depth
    return Vertex(WIDTH*.5+horizontal*scale,HEIGHT*.52-vertical*scale,
                  32768+( .94*depth-.34*y)*scale*24,1,*colour,*uv,1,0)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archives',nargs='+',type=Path)
    parser.add_argument('--pod',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--terrain',default='terrain/Single/Cloud_Peak_Mountain/demo1.height')
    parser.add_argument('--row',type=int,default=128)
    parser.add_argument('--column',type=int,default=128)
    parser.add_argument('--colour',default='Green')
    parser.add_argument('--driver',default='car/Man/txt/0/BlueWhite/boy.tex')
    parser.add_argument('--codriver',default='car/Man/txt/0/RedBlack/boy.tex')
    args=parser.parse_args();out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
    sources={}
    with ExitStack() as stack:
        resources=CodOverlay([stack.enter_context(CodArchive(p)) for p in args.archives])
        def read(name):
            archive,entry=resources.resolve(name);data=archive.read(entry.name)
            sources[name]=dict(archive=str(archive.path),sha256=hashlib.sha256(data).hexdigest())
            return data
        prefix='car/Land_Rover_Defender/Single/'
        body_meta,body=analyze_part(resources,prefix+'00/')
        wheel_meta,wheel=analyze_part(resources,prefix+'kerek/')
        if body is None or wheel is None:
            raise CodError('Defender geometry is incomplete')
        anchors=counted_records(read(prefix+'jeep.ker'),'<3f')
        if len(anchors)!=4:
            raise CodError('Defender must have four stored wheel anchors')
        terrain_meta,terrain=analyze_terrain(resources,args.terrain)
        settings=TerrainSettings(**terrain_meta['settings'])
        row,col=args.row,args.column
        if not 2<=row<settings.depth-2 or not 2<=col<settings.width-2:
            raise CodError('preview center requires a two-cell border')
        ground=terrain[row*settings.width+col]
        wheel_center=tuple(sum(p[k] for p in wheel.positions)/len(wheel.positions) for k in range(3))
        # Static archival pose. The wheel loader removes the mesh centroid.
        # Dynamic suspension and steering are intentionally outside this probe.
        scale=1.2
        bottom=min(anchor[2]+p[1]-wheel_center[1] for anchor in anchors for p in wheel.positions)*scale
        lift=ground[1]-bottom
        def place(p):
            return ground[0]+p[0]*scale,lift+p[1]*scale,ground[2]+p[2]*scale
        parts=[(body,[place(p) for p in body.positions])]
        for x,z,y in anchors:
            parts.append((wheel,[place((p[0]-wheel_center[0]+x,p[1]-wheel_center[1]+y,
                                        p[2]-wheel_center[2]+z)) for p in wheel.positions]))
        target=(ground[0],ground[1]+10,ground[2]);zoom=8.5
        batches=defaultdict(list)
        for part,positions in parts:
            for i,triangle in enumerate(part.faces):
                material=part.material_ids[i]
                if material not in range(6):
                    raise CodError('unexpected material for the selected Defender')
                a,b,c=(positions[j] for j in triangle)
                u=[b[k]-a[k] for k in range(3)];v=[c[k]-a[k] for k in range(3)]
                normal=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
                length=math.sqrt(sum(n*n for n in normal))
                # Viewer lighting, not the original game's illumination.
                shade=.55+.45*abs(sum(n*l for n,l in zip(normal,(.3,.85,.43)))/length) if length else 1
                colour=(255*shade,255*shade,255*shade,255)
                batches[material].extend(project(p,target,zoom,colour,uv)
                                         for p,uv in zip((a,b,c),gl_face_uvs(part,i)))
        surface=[]
        for r in range(row-2,row+2):
            for c in range(col-2,col+2):
                for triangle in cell_triangles(r,c,settings):
                    surface.extend(project(terrain[k],target,zoom,(85,105,70,255)) for k in triangle)
        gpu=MetalPreview(args.pod.resolve(),out)
        textures={}
        try:
            for material,name in defender_materials(args.colour,args.driver,args.codriver).items():
                w,h,rgba=decode_gl_base(read(name));gpu.texture(material,w,h,rgba)
                textures[material]=dict(resource=name,width=w,height=h)
            gpu.draw(surface)
            # Opaque diagnostic materials; original glass effects are outside
            # this archival view. The decoded texture alpha is retained.
            for material,vertices in sorted(batches.items()):gpu.draw(vertices,material)
            digest=gpu.finish(out/'scene.png')
        finally:
            if gpu.gpu:gpu.lib.pod_glide_gpu_close(gpu.gpu)
        report=dict(image=str(out/'scene.png'),rgba_sha256=digest,renderer=gpu.provenance,
                    body=body_meta,wheel=wheel_meta,textures=textures,sources=sources,
                    terrain=terrain_meta,terrain_triangles=len(surface)//3,
                    vehicle_triangles=sum(len(v)//3 for v in batches.values()),wheel_instances=4,
                    static_pose=dict(anchor_resource=prefix+'jeep.ker',scale=scale,
                                     origin=list(ground),lift=lift),
                    limitations=['Static archival pose, no dynamics or suspension',
                                 'Viewer lighting and neutral terrain, not original illumination/textures',
                                 'No original glass reflection or translucency rendering'])
        (out/'scene.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps({k:report[k] for k in ('image','vehicle_triangles','wheel_instances','terrain_triangles')}))


if __name__=='__main__':main()
