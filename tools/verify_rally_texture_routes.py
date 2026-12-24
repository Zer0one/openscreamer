"""Compare material uploads from a 3Dfx race against STRT3FX on both Mac backends."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from rally_glide_oracle import GlideImage,decode
from unicorn.x86_const import UC_X86_REG_ESI
from verify_rally_spring_reach import link_probe

# Read the actual texels passed to os_glide_gpu_texture. Keep the observer in
# a temporary build so texture storage and allocation in the game are unchanged.
UPLOAD = r'''
        FILE *uploads=upload_trace();
        unsigned header[]={1,at+1,m->type,u,v,info.format,info.width,info.height,info.glow,info.key,
                           m->blend_to?m->blend_to[17]:0,m->blend_to?m->blend_to[33]:0};
        size_t used=(v-1)*256+u;
        if(!uploads || used>m->bytes || fwrite(header,sizeof header,1,uploads)!=1 ||
           fwrite(m->palette,512,1,uploads)!=1 || fwrite(m->indices,used,1,uploads)!=1 ||
           fwrite(r->decoded,4,info.width*info.height,uploads)!=info.width*info.height ||
           fflush(uploads)!=0)abort();
'''

DRAW = r'''
    if(s.p[GS_TEXTURE] && r->profile==OS_3DFX_PROFILE_RALLY) {
        unsigned record[]={2,s.p[GS_TEXTURE],m->type,s.p[GS_KEY_MODE],s.p[GS_KEY_COLOR]};
        FILE *trace=upload_trace();
        if(fwrite(record,sizeof record,1,trace)!=1 || fflush(trace)!=0)abort();
    }
'''

def instrument(build,tmp):
    filename=Path('port/src/common/glide/render_3dfx.c')
    source=filename.read_text()
    marker='        upload_w=info.width;'
    draw='    return os_glide_gpu_draw(r->gpu, &s, out, 3, 0);'
    assert source.count(marker)==source.count(draw)==1
    probe=tmp/filename.name
    preamble='#include <stdio.h>\n#include <stdlib.h>\nstatic FILE *upload_trace(void){static FILE *f;if(!f)f=fopen(getenv("RALLY_UPLOADS"),"ab");if(!f)abort();return f;}\n'
    probe.write_text(preamble+source.replace(marker,UPLOAD+marker).replace(draw,DRAW+draw))
    return link_probe(build,tmp,'common/glide/render_3dfx',probe)


def colour444(c):
    return ((c>>12)&0xf00)|((c>>8)&0xf0)|((c>>4)&0xf)


def original(o,kind,u,v,indices,palette,dust,smoke):
    bank,output,colours=0x260000,0x2a0000,0x290000
    payload=bytearray(96+65536)
    struct.pack_into('<8I',payload,0,kind,64,u,v,0,0,0,0)
    struct.pack_into('<4I',payload,64,1,0,96,0)
    payload[96:96+len(indices)]=indices
    o.u.mem_write(bank,bytes(payload))
    o.u.mem_write(colours,palette)
    o.u.mem_write(0x1479d4,bytes(56*3064))
    for addr,value in [(0x14739c,bank),(0x1479cc,output),(0x147348,colours),
                       (0x173fa4,0),(0x173f9c,colour444(dust)),(0x173fa0,colour444(smoke))]:
        o.i(addr,value)
    o.heap=0x200000
    o.f(0x12374c,1.0)
    o.execute(0xccae2,eax=0x40000,edx=7)
    w,h=struct.unpack('<2I',o.u.mem_read(output+8,8))
    fmt=o.geti(0x1479f8)
    rgba=decode(o.geti(0x1479fc),w*h,fmt,o.geti(0x1479e0),o.u)
    return (fmt,w,h,o.geti(0x147a08),o.geti(0x1479e8)&0xffffffff),struct.pack(f'<{w*h}I',*rgba)


def chroma(o,kind,glow,key):
    modes={16:0,64:1,160:5,224:3,256:6,288:7}
    for address,value in [(o.STACK+0x2c,modes[kind]),(0x173fb8,-1),(0x173ff8,-1),
                          (0x12373c,1),(0x147a08,glow),(0x1479e8,key)]:
        o.i(address,value)
    o.u.reg_write(UC_X86_REG_ESI,0x1479d4)
    o.execute(0xcc388,0xcc5e8)
    calls=dict(o.calls)
    return calls['_GRCHROMAKEYMODE@4'][0],calls.get('_GRCHROMAKEYVALUE@4',(None,))[0]


def verify(path,o,cache):
    counts=Counter()
    total=0
    keys=set()
    slots={}
    states={}
    draws=Counter()
    with path.open('rb') as trace:
        while event:=trace.read(8):
            action,slot=struct.unpack('<2I',event)
            if action==2:
                kind,mode,key=struct.unpack('<3I',trace.read(12))
                state=slots[slot]
                assert kind==state[0]
                if state not in states:
                    states[state]=chroma(o,*state)
                original_mode,original_key=states[state]
                assert mode==original_mode and (not mode or key==original_key),(slot,kind,mode,key,states[state])
                draws[mode]+=1
                continue
            assert action==1
            header=trace.read(40)
            kind,u,v,fmt,w,h,glow,key,dust,smoke=struct.unpack('<10I',header)
            assert 0<u<=256 and 0<v<=256 and 0<w<=256 and 0<h<=256
            palette=trace.read(512)
            source=trace.read((v-1)*256+u)
            sent=trace.read(w*h*4)
            assert len(sent)==w*h*4,(kind,w,h,len(sent),'short upload')
            identity=hashlib.sha256(header[:12]+header[32:]+palette+source).digest()
            if identity not in cache:
                fields,pixels=original(o,kind,u,v,source,palette,dust,smoke)
                cache[identity]=(fields,hashlib.sha256(pixels).digest())
            fields,digest=cache[identity]
            assert (fmt,w,h,glow,key)==fields,(kind,u,v,fields,header)
            slots[slot]=(kind,glow,key)
            if hashlib.sha256(sent).digest()!=digest:
                _,pixels=original(o,kind,u,v,source,palette,dust,smoke)
                first=next(i for i in range(0,len(sent),4) if sent[i:i+4]!=pixels[i:i+4])
                raise AssertionError((kind,u,v,fmt,w,h,first//4%w,first//4//w,
                                      sent[first:first+4].hex(),pixels[first:first+4].hex(),identity.hex()))
            keys.add(identity)
            counts[kind]+=1
            total+=w*h
    assert counts and any(k in counts for k in (64,224)) and 160 in counts
    assert draws[0] and draws[1]
    return dict(uploads=sum(counts.values()),materials=len(keys),types=dict(sorted(counts.items())),
                texels=total,keyed_draws=draws[1],unkeyed_draws=draws[0])


def main(args):
    image=args.image.read_bytes()
    assert hashlib.sha256(image).hexdigest()=='a1a839720b3e73381655e7c0db6b3b227935ce4a154e6f2457217645e8597154'
    dos=GlideImage(image)
    cache={}
    result={}
    with tempfile.TemporaryDirectory() as directory:
        tmp=Path(directory)
        probe=instrument(args.build.resolve(),tmp)
        for backend in ('metal','opengl'):
            shots=[]
            for tag,binary in [('probe',probe),('installed',args.binary.resolve())]:
                home=tmp/(backend+'-'+tag);home.mkdir()
                shot=home/'race.ppm'
                uploads=home/'uploads.bin'
                env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                         OS_NOINTRO='1',OS_RALLY_MENU_SCRIPT=args.menu,OS_RALLY_FRAMES=str(args.frames),
                         OS_RALLY_AUTOPILOT='1',OS_RALLY_RACE_CAPTURE=str(shot),RALLY_UPLOADS=str(uploads))
                proc=subprocess.run([binary,'-game','3','-home',home,'-data',args.data.resolve(),
                                     '-res','high','-renderer','3dfx','-backend',backend],
                                    env=env,capture_output=True,timeout=150)
                assert proc.returncode==0 and shot.exists(),proc.stderr[-500:]+proc.stdout[-700:]
                shots.append(hashlib.sha256(shot.read_bytes()).hexdigest())
                if tag=='probe':
                    result[backend]=verify(uploads,dos,cache)
            assert shots[0]==shots[1],(backend,shots)
            result[backend]['frame_sha256']=shots[0]
            print(backend,result[backend],flush=True)
    result['unique_material_inputs']=len(cache)
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('build','data','binary','image','output'):
        p.add_argument('--'+key,type=Path,required=True)
    p.add_argument('--frames',type=int,default=2)
    p.add_argument('--menu',default='abcEEEEE')
    main(p.parse_args())
