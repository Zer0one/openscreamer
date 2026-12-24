"""Compare the five original far walkers with native clipped positions and texture units."""
import argparse
import ctypes
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_EDI
from rally_menu_fixups import profiles, decoder
from verify_rally_car import Original
from verify_rally_textured_clip import vertex_segments


def far_layout(image,entry,material):
    decoder.detail = True
    ops = list(decoder.disasm(image[entry:entry+1700],entry))
    def address(mnemonic, prefix):
        return next(i.operands[-1].mem.disp for i in ops if i.mnemonic==mnemonic and i.op_str.startswith(prefix))
    surface = address('mov','edi, dword ptr [0x')
    cutoff = address('cmp','eax, dword ptr [0x')
    positive = address('add','ecx, dword ptr [0x')
    divisor = address('idiv','dword ptr [0x')
    mode = next(i.operands[0].mem.disp for i in ops if i.mnemonic=='test' and i.op_str.endswith('], 1'))
    first_div=next(j.address for j in ops if j.mnemonic=='idiv')
    centre = next(i.operands[1].mem.disp for i in ops if i.address>first_div
                  and i.mnemonic=='add' and i.op_str.startswith(('ax, word ptr [0x','eax, dword ptr [0x')))
    xy = next(i.operands[-1].mem.disp for i in ops if i.mnemonic=='mov' and '[ebp + 0x' in i.op_str and
              i.op_str.startswith(('eax, dword ptr [ebp + 0x','eax, dword ptr cs:[ebp + 0x')))
    layout=dict(surface=surface,cutoff=cutoff,positive=positive,divisor=divisor,mode=mode,centre=centre,xy=xy)
    if material!=128:
        # These operands address the current material scales saved by the
        # original walker. Read their relocated pointers in the live DOS guest.
        scale_stores=[i for i in ops if i.mnemonic=='mov' and i.op_str.startswith('dword ptr [0x')]
        scale_u=next(i for i in scale_stores if i.op_str.endswith(', edx'))
        scale_v=next(i for i in scale_stores if i.address>scale_u.address and i.op_str.endswith(', eax'))
        layout['scale_operands']=[i.address+i.disp_offset for i in (scale_u,scale_v)]
        layout['materials']=address('add','eax, dword ptr [0x')
        layout['uv']=address('mov','esi, dword ptr [0x') if material==64 else address('lea','esi, [0x')
    return layout


def compare(name, dispatch, material, cross):
    image = Path(profiles[name]['image']).read_bytes()
    entry = int(dispatch[str(material)][3],16)
    layout = far_layout(image,entry,material)
    surface,cutoff,positive,divisor,mode,centre,xy = (layout[k] for k in ('surface','cutoff','positive','divisor','mode','centre','xy'))
    machine = Original(image)
    u, depths, coords = vertex_segments(machine)
    face, target, scratch = 0x240000, 0x250000, 0x260000
    u.mem_write(face+4,struct.pack('<7H',0,4,0,4,8,12,0))
    uv = 0x270000
    su,sv = 117,256
    if material!=128:
        machine.i(layout['materials'],0x280000)
        machine.i(0x280008,su)
        machine.i(0x28000c,sv)
        if material==64:
            machine.i(layout['uv'],uv)
        else:
            uv = layout['uv']
    scale = 1 if name in ('rally','START65L') else 2
    cases = crossings = 0
    for far in (256,4096,43808,50000):
        machine.i(cutoff,-far)
        machine.i(positive,far)
        machine.i(divisor,-far-128)
        for mirror in (0,1):
            cy = int(35*scale*.65) if mirror else 130*scale
            machine.i(mode,mirror)
            machine.i(centre,cy)
            for offsets in [(-7,-3,203,12),(1,-1,0,3),(0,0,0,0),(-200,11,-7,-2),
                            (205,8,2,1),(-7,-6,9,-2),(3,-5,9,-8)]:
                corners=[]
                for k,d in enumerate(offsets):
                    x,y = [(455,-871),(-178,62),(-620,453),(71,601)][k]
                    tu,tv = [(91,65),(-22,94),(4,6),(90,-37)][k]
                    z=far+d
                    corners.append((x,y,z,tu,tv))
                    machine.i(depths+8*k,-z)
                    u.mem_write(coords+8*k,struct.pack('<2i',-x,y))
                    u.mem_write(xy+4*k,struct.pack('<2h',90+k,70+k))
                    u.mem_write(uv+4*k,struct.pack('<2h',tu,tv))
                machine.i(surface,scratch)
                u.reg_write(UC_X86_REG_EBP,face)
                u.reg_write(UC_X86_REG_EDI,target+8)
                machine.run(entry)
                expected=[]
                for k,a in enumerate(corners):
                    b=corners[(k+1)%4]
                    if a[2]<=far:
                        tu,tv = (a[3],a[4]) if name=="rally-3dfx" else ((a[3]*su)>>5,(a[4]*sv)>>5)
                        expected.append((70+k,90+k,-a[2],tu,tv))
                    if (a[2]<=far)==(b[2]<=far): continue
                    p,q = (a,b) if a[2]<=far else (b,a)
                    output = (ctypes.c_int*5)()
                    cross(material,name not in ('rally','STARTH'),far,scale,mirror,cy,su,sv,name=="rally-3dfx",*p,*q,output)
                    expected.append(tuple(output))
                    crossings+=1
                keep=u.reg_read(UC_X86_REG_EDI)==target+8
                assert keep==(len(expected)>=3),(name,material,offsets,keep,expected)
                if keep:
                    count=machine.geti(scratch+4)
                    assert count==len(expected),(name,material,offsets,count,len(expected))
                    for k,point in enumerate(expected):
                        if material==128:
                            py,px=struct.unpack('<2h',u.mem_read(scratch+12+4*k,4))
                            actual=(px,py)
                            point=point[:2]
                        else:
                            z,z2,py,px,tu,tv=struct.unpack('<2i4h',u.mem_read(scratch+8+16*k,16))
                            assert z==z2
                            actual=(px,py,z,tu,tv)
                        assert actual==point,(name,material,far,mirror,offsets,k,actual,point)
                cases+=1
    return dict(entry=hex(entry),cases=cases,crossings=crossings)


def live_packets(root,cross):
    result={}
    for path in sorted(root.glob('*/far-polygons.json')):
        edition=path.parent.name
        scale=1 if edition in ('STARTL','START65L') else 2
        glide=edition=='STRT3FX'
        rgb=edition not in ('STARTL','STARTH')
        faces=vertices=crossings=0
        for row in json.loads(path.read_text()):
            far,kind=row['far'],row['material']
            su,sv=row['extent']
            points=row['points']
            expected=[]
            for i,a in enumerate(points):
                b=points[(i+1)%len(points)]
                if a[2]<=far:
                    tu,tv=a[3:5] if glide else ((a[3]*su)>>5,(a[4]*sv)>>5)
                    expected.append([a[5],a[6],-a[2],tu,tv])
                if (a[2]<=far)==(b[2]<=far):continue
                first,second=(a,b) if a[2]<=far else (b,a)
                out=(ctypes.c_int*5)()
                cross(kind,rgb,far,scale,row['mirror'],row['centre'],su,sv,glide,*first[:5],*second[:5],out)
                expected.append(list(out))
                crossings+=1
            if kind==128:
                expected=[v[:2] for v in expected]
            if len(expected)<3:expected=[]
            assert row['output']==expected,(edition,faces,row,expected)
            vertices+=len(expected)
            faces+=1
        assert faces and crossings
        result[edition]=dict(faces=faces,vertices=vertices,crossings=crossings)
    assert result
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--live',type=Path,help='directory of far-polygons.json race captures')
    opt=parser.parse_args()
    dispatch=json.loads(Path('build/verification/rally-f0/material-selectors.json').read_text())['profiles']
    with tempfile.TemporaryDirectory() as tmp:
        source=Path(tmp)/'edge.c'
        source.write_text('''#include "screamerrally/sr_draw_projection.h"
void cross(int type,int rgb,int far,int scale,int mirror,int centre,int su,int sv,int glide,
           int x,int y,int z,int u,int v,int qx,int qy,int qz,int qu,int qv,int *out) {
    int distance=far-z,span=qz-z;
    float screen[3];
    rally_material_far(type,rgb,rally_plane_coordinate(x,qx-x,distance,span),
        rally_plane_coordinate(y,qy-y,distance,span),far,scale,mirror,centre,screen);
    out[0]=screen[0]; out[1]=screen[1]; out[2]=-far;
    float unit_u=rally_packet_unit(glide,su),unit_v=rally_packet_unit(glide,sv);
    out[3]=unit_u==0 ? 0 : rally_plane_texel(u*su/256.f,qu*su/256.f,unit_u,distance,span)/unit_u;
    out[4]=unit_v==0 ? 0 : rally_plane_texel(v*sv/256.f,qv*sv/256.f,unit_v,distance,span)/unit_v;
}
''')
        lib=Path(tmp)/'edge.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',source,'-o',lib],check=True)
        cross=ctypes.CDLL(str(lib)).cross
        cross.argtypes=[ctypes.c_int]*19+[ctypes.POINTER(ctypes.c_int)]
        report={name:{kind:compare(name,edition['initial_dispatch'],kind,cross) for kind in (64,128,160)}
                for name,edition in dispatch.items()}
        if opt.live: report['race']=live_packets(opt.live,cross)
    opt.output.parent.mkdir(exist_ok=True,parents=True)
    opt.output.write_text(json.dumps(report,indent=2)+'\n')
    print(report)


if __name__=='__main__':
    main()
