"""Trace the original sky download and both Glide draw calls from Rally's type-eight service."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_EBX, UC_X86_REG_ESP
from rally_f0_page_routes import profiles
from rally_glide_oracle import GlideImage


def check_textures(original,data):
    tables={}
    for path in sorted(data.glob('MAP[1-7]2/MAP[1-7][01].BCK')):
        raw=path.read_bytes()
        assert len(raw)==512*256*2
        src,dest,bp=0x200000,0x250000,0x360000
        original.u.mem_write(src,raw)
        original.i(bp-0x1c,src)
        original.i(0x14734c,dest)
        original.u.reg_write(UC_X86_REG_EBP,bp)
        original.execute(0x54441,0x5447d)
        texture=bytes(original.u.mem_read(dest,256*256*2))
        assert texture[::2]==raw[::4] and texture[1::2]==raw[1::4],path
        original.execute(0x5448a,0x54503)
        assert len(original.calls)==1
        func,(_,_,lod,info)=original.calls[0]
        assert func=='_GRTEXDOWNLOADMIPMAP@16' and lod==3
        assert struct.unpack('<5I',original.u.mem_read(info,20))==(0,0,3,10,dest)
        tables[path.name]=hashlib.sha256(texture).hexdigest()
    assert len(tables)==13
    return tables


def setup_viewport(original,mirror,xoff,yoff):
    original.u.reg_write(UC_X86_REG_EBP,0x360000)
    original.execute(0x551a7,0x55249)
    xs=0xb06cc if mirror else 0xae6cc
    original.i(0xaa6c4,xs)
    original.i(0xaa6b8,xoff)
    original.i(0xaa6bc,yoff)
    original.i(0xaa5b0,mirror)
    return xs


def draw_service(original,rows):
    triangles=[]
    def before(uc,pc,size,user):
        # The three arguments are already on the stack, before CALL pushes its return address.
        sp=uc.reg_read(UC_X86_REG_ESP)
        triangle=[]
        for i in range(3):
            ptr=original.geti(sp+4*i)
            vertex=struct.unpack('<15f',uc.mem_read(ptr,60))
            triangle.append([vertex[j] for j in (0,1,9,10)])
        triangles.append(triangle)
    hooks=[]
    for site in (0xcb99a,0xcb9ae,0xcba34,0xcba48,0xcbb72,0xcbb86):
        hooks.append(original.u.hook_add(UC_HOOK_CODE,before,begin=site,end=site))
    original.u.reg_write(UC_X86_REG_EBX,0xaa5b8)
    try:
        original.execute(0xcb6b0,eax=rows)
    finally:
        for hook in hooks:
            original.u.hook_del(hook)
    return triangles


def check_draws(original,live):
    state=json.loads(live.read_text())
    assert state['service']=='0xcb6b0'
    mirror=state.get('mirror',0)
    xs=setup_viewport(original,mirror,state.get('x_offset',0),state.get('y_offset',0))
    assert [original.getf(xs+i*4) for i in (0,1,319,639)]==state['axes']['x']
    assert [original.getf(0xac6cc+i*4) for i in (0,1,100,267,399)]==state['axes']['y']
    for i,val in enumerate(state['arguments']):
        original.i(0xaa5b8+4*i,val)
    triangles=draw_service(original,state['height'])
    measured=[[v[j] for j in (0,1,9,10)] for v in state['vertices']]
    # Type 9 only writes x/y. Its texture coordinates retain the previous draw.
    fields=4 if state['arguments'][4]==8 else 2
    for actual,indices in zip(triangles[:2],((0,1,2),(0,2,3)),strict=True):
        assert [v[:fields] for v in actual]==[measured[i][:fields] for i in indices]
    return dict(triangles=triangles,glide_commands=original.calls)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--data',type=Path,default=Path('build/assessment/series/rally-dec'))
    p.add_argument('--live',type=Path)
    p.add_argument('--output',type=Path,required=True)
    args=p.parse_args()
    profile=profiles['rally-3dfx']
    blob=Path(profile['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest()==profile['image_sha256']
    original=GlideImage(blob)
    result=dict(textures=check_textures(original,args.data))
    if args.live: result.update(check_draws(original,args.live))
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print(len(result['textures']),'original sky textures')
