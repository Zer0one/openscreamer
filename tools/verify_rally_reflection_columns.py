"""Compare complete 65K reflection polygons to the two unmodified DOS span writers."""
import argparse
import ctypes as C
import json
from pathlib import Path
import random
import struct
import subprocess
import tempfile

from rally_menu_fixups import profiles
from verify_rally_car import Original
from verify_rally_visibility import descriptor
from unicorn.x86_const import UC_X86_REG_GDTR, UC_X86_REG_SS, UC_X86_REG_DS, UC_X86_REG_CS, UC_X86_REG_EFLAGS


class Vertex(C.Structure):
    _fields_=[(s,C.c_int) for s in ('x','y','u8','v8')]+[('inv_z',C.c_float)]


def adapter(root):
    source=root/'columns.c'
    source.write_text('''
#include "screamerrally/sr_draw_column.h"
#include "screamerrally/sr_draw_clip.h"
#include "common/reflection_uv.h"
void columns(rally_column_vertex *v,int count,int lo,int hi,int pitch,int glass,int indexed,unsigned short *image){
    for(int x=lo;x<=hi;x++){
        rally_column_span s;
        if(!rally_reflection_column(v,count,x,hi,glass,&s))continue;
        for(int y=s.top;y<s.bottom+indexed;y++){
            int k=(y==s.bottom?y-1:y)-s.top;
            unsigned texel=rally_column_texel(&s,k,glass);
            image[y*pitch+x]=1+(texel&127)+((texel>>8)&127)*128;
        }
    }
}
void clipped_columns(rally_column_vertex *v,int count,int right,int bottom,int glass,int indexed,unsigned short *image){
    rally_screen_vertex points[RALLY_CLIP_CAPACITY];
    for(int i=0;i<count;i++)
        points[i]=(rally_screen_vertex){{v[i].x,v[i].y},v[i].u8,v[i].v8,128.f-1.f/v[i].inv_z};
    count=rally_screen_clip(points,count,right,bottom,0);
    if(count<3)return;
    rally_column_vertex clipped[RALLY_CLIP_CAPACITY];
    int lo=right,hi=0;
    for(int i=0;i<count;i++){
        int x=points[i].xy[0];
        if(lo>x)lo=x;
        if(hi<x)hi=x;
        clipped[i]=(rally_column_vertex){x,points[i].xy[1],lrintf(points[i].u),lrintf(points[i].v),1.f};
    }
    columns(clipped,count,lo,hi,right+1,glass,indexed,image);
}
int observed_texel(rally_column_vertex *v,int count,int x,int y,int glass){
    int hi=v[0].x;
    for(int i=1;i<count;i++)if(hi<v[i].x)hi=v[i].x;
    rally_column_span s;
    if(!rally_reflection_column(v,count,x,hi,glass,&s) || y<s.top || y>=s.bottom)return -1;
    return (int)rally_column_texel(&s,y-s.top,glass);
}
float packed_texel(float direction,int slide,int extent){
    return os_reflection_texel(direction,slide,extent,OS_REFLECTION_RALLY_SOFTWARE);
}
''')
    lib=root/'columns.dylib'
    subprocess.run(['cc','-O2','-dynamiclib','-Iport/src',source,'-o',lib],check=True)
    lib=C.CDLL(str(lib))
    lib.columns.argtypes=[C.POINTER(Vertex)]+[C.c_int]*6+[C.POINTER(C.c_ushort)]
    lib.clipped_columns.argtypes=[C.POINTER(Vertex)]+[C.c_int]*5+[C.POINTER(C.c_ushort)]
    lib.observed_texel.argtypes=[C.POINTER(Vertex)]+[C.c_int]*4
    lib.packed_texel.argtypes=[C.c_float,C.c_int,C.c_int]
    lib.packed_texel.restype=C.c_float
    return lib


def verify(name,native,glass=False,edges=False):
    data=Path(profiles[name]['image']).read_bytes()
    word=lambda a:struct.unpack_from('<I',data,a)[0]
    indexed=name in ('rally','STARTH')
    entry=({'rally':0xcbd48,'STARTH':0xcb260}[name] if indexed else
           data.index(bytes.fromhex('668b0413c1e00366894714'))-0x17f)
    lookup=data.index(bytes.fromhex('81e37f7f0000'),entry)
    def before(pattern):
        return data.rindex(bytes.fromhex(pattern),entry,lookup)
    assert data[entry:entry+6]==bytes.fromhex('8bf00fbf4604')
    world=word(entry+8)
    uv=word(entry+0x1a)
    jump=data.index(b'\xe9',entry+0x28,entry+0x40)
    first=jump+5+struct.unpack_from('<i',data,jump+1)[0]
    screen=word(data.index(bytes.fromhex('8b83'),first)+2)
    depth=word(data.index(bytes.fromhex('8b045d' if indexed else '8b0c5d'),first)+3)
    surface_slot=word(before('0335')+2)
    row_table=word(before('8b3cbd')+3)
    fog=word(before('f705')+2)
    env=word(data.index(bytes.fromhex('ffffff0f'),entry,lookup)-4)
    phase=word(before('0faf15')+3)
    machine=Original(data)
    cpu=machine.u
    stride=640 if name in ('START65H','STARTH') else 320
    bpp=1 if indexed else 2
    surface,material,palette=0x200000,0x295000,0x2a8000
    machine.i(surface_slot,surface)
    machine.i(world,material)
    for k,v in [(4,256),(8,128),(12,128),(16,palette),(256,1),(264,4096)]:
        machine.i(material+k,v)
    cpu.mem_write(palette,struct.pack('<256H',*range(1,257)))
    for y in range(100):machine.i(row_table+4*y,y*stride*bpp)
    if indexed:
        mode=word(data.rindex(bytes.fromhex('0fba25'),entry,lookup)+3)
        machine.i(mode,0)
    for a in (fog,env,phase):machine.i(a,0)
    if glass:
        # Keep zero reserved for the transparent texel. The coordinate ramp
        # must be opaque even when its U or V coordinate is zero.
        cpu.mem_write(palette,struct.pack('<256H',*range(256)))
        writer={'START65H':0xda73b,'START65L':0xdb30b}[name]
        entry=data.rindex(bytes.fromhex('8bf00fbf46040305'),0,writer)
        assert word(entry+8)==world
        uv=0x284000
        machine.i(word(entry+0x1a),uv)
        # GS/FS/ES are loaded from these real selectors by the pixel writer.
        # These fixtures use opaque indices. The half-colour tables are
        # exercised separately by the day/night/fog material comparison.
        gdt=0x2b0000
        cpu.mem_write(gdt,struct.pack('<4Q',0,0xcf9b000000ffff,descriptor(0),descriptor(0)))
        cpu.reg_write(UC_X86_REG_GDTR,(0,gdt,31,0))
        cpu.reg_write(UC_X86_REG_CS,8)
        cpu.reg_write(UC_X86_REG_DS,16)
        cpu.reg_write(UC_X86_REG_SS,16)
        for sig in ('668e2d','668e25','668e05'):
            site=data.index(bytes.fromhex(sig),entry,writer)
            machine.i(word(site+3),24)
        # The base phase operand immediately precedes the 0x60000 mask.
        phase=word(data.index(bytes.fromhex('8b1081e100000600'),entry,writer)-4)
        machine.i(phase,0)
        recip=word(data.rindex(bytes.fromhex('0faf04ad'),entry,writer)+4)
        for h in range(1,100):machine.i(recip+h*4,32767//h)
    rng=random.Random(301126)
    shapes=[[(15,20),(70,20),(70,60),(15,60)],[(40,9),(83,27),(59,77),(17,68)],
            [(7,60),(21,19),(68,11),(77,71)],[(10,24),(39,10),(70,74)],
            [(35,9),(38,72),(23,60)],[(16,12),(27,12),(27,31),(16,31)]]
    shapes.append(list(reversed(shapes[1])))
    yy,xx=90,100
    if edges:
        from verify_rally_screen_clip import material_walkers,screen_layout
        clip,_=material_walkers(name)
        _,right,operand=screen_layout(data,clip)
        lower=word(operand)
        assert right==stride-1
        # Run the original viewport setters, including their self-modifying
        # material branches, for a 64-row viewport in the isolated fixture.
        bottom=63
        stores=bytes([0xa3])+struct.pack('<I',lower)+bytes.fromhex('61c3')
        store=data.index(stores)
        setter=data.rindex(bytes.fromhex('60a1'),store-100,store)
        view_height=word(setter+2)
        machine.i(view_height,bottom)
        prefix=bytes.fromhex('60a1')+struct.pack('<I',view_height)+bytes.fromhex('66a3')
        start=0
        while (setter:=data.find(prefix,start))>=0:
            machine.run(setter)
            start=setter+len(prefix)
        assert machine.geti(lower)==bottom
        yy,xx=bottom+1,stride
        shapes=[[(-11,6),(44,13),(35,50),(-8,37)],[(right-34,4),(right+7,15),(right+9,53),(right-16,40)],
                [(21,-9),(57,-3),(48,24),(12,17)],[(22,bottom-13),(67,bottom-8),(53,bottom+9),(15,bottom+6)],
                [(-7,-12),(63,4),(42,71),(-8,36)]]
    cases=pixels=0
    for shape in shapes:
        count=len(shape)
        for bank in range(4):
            coords=[(rng.randrange(-180,240),rng.randrange(-180,240)) for _ in shape]
            if bank==0:coords=[(-36,65)]*count
            if glass:coords=[(abs(u)%120,abs(v)%120) for u,v in coords]
            native_pixels=(C.c_ushort*(xx*yy))()
            depths=[-(300+71*i) if edges else -300 for i in range(count)]
            vertices=(Vertex*count)(*(Vertex(x,y,8*u,8*v,1./(128-z)) for ((x,y),(u,v),z) in zip(shape,coords,depths)))
            if edges:
                native.clipped_columns(vertices,count,right,bottom,int(glass),int(indexed),native_pixels)
            else:native.columns(vertices,count,min(x for x,_ in shape),max(x for x,_ in shape),xx,int(glass),int(indexed),native_pixels)
            face=struct.pack('<Ihh',0,0,count)+struct.pack('<'+'H'*count,*range(0,12*count,12))
            cpu.mem_write(machine.CAR,face)
            for k,((x,y),(u,v)) in enumerate(zip(shape,coords)):
                cpu.mem_write(screen+12*k,struct.pack('<hh',y,x))
                machine.i(depth+24*k,depths[k])
                factor=2 if glass else 1  # 128-square authored material
                cpu.mem_write(uv+12*k,struct.pack('<hh',u*factor,v*factor))
            for axis in (0,1):
                values=range(256)
                if glass:
                    values=[1+(i&127) for i in values]
                elif indexed:
                    values=[(i+1)&255 for i in values]
                height=256 if glass else 128
                page=b"".join(bytes([values[v]])*256 if axis else bytes(values) for v in range(height))
                cpu.mem_write(material+4096,page)
                cpu.mem_write(surface,bytes(yy*stride*2))
                cpu.reg_write(UC_X86_REG_EFLAGS,2)
                machine.run(entry,max_instructions=550000)
                out=struct.unpack('<'+('B' if indexed else 'H')*(yy*stride),cpu.mem_read(surface,yy*stride*bpp))
                mismatches=[]
                for y in range(yy):
                    for x in range(xx):
                        n=native_pixels[y*xx+x]
                        expected=(1+(((n-1)>>(7*axis))&127)) if n else 0
                        if expected!=out[y*stride+x]:mismatches.append((x,y,expected,out[y*stride+x]))
                assert not mismatches,(name,shape,axis,len(mismatches),mismatches[:7])
            pixels+=sum(bool(n) for n in native_pixels)
            cases+=1
    for size in (8,128,256):
        for direction in (-1.,-.5,0.,.5,1.):
            for slide in (0,124,255):
                assert native.packed_texel(direction,slide,size)==127+round(127*direction)-slide
    return dict(polygons=cases,covered_pixels=pixels,texture_axes=2,entry=hex(entry))


def live_sample(file,native):
    counts={160:0,256:0}
    for line in file.read_text().splitlines():
        material,x,y,u,v,index,colour,count,branch,width,height,phase,*points=map(int,line.split(','))
        assert len(points)==4*count
        vertices=(Vertex*count)(*(Vertex(*pos,1.) for pos in zip(*[iter(points)]*4)))
        texel=native.observed_texel(vertices,count,x,y,material==256)
        assert texel==u+256*v,(material,x,y,(u,v),(texel%256,texel//256))
        counts[material]+=1
    assert min(counts.values())>=12,counts
    return counts


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('--live',type=Path)
    p.add_argument('--edges',action='store_true',help='also exercise the complete original screen clip and span writers at every edge')
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        native=adapter(Path(tmp))
        result={n:{'reflection':verify(n,native),'glass':verify(n,native,True)}
                for n in ('START65H','START65L')}
        for n in ('rally','STARTH'):
            result[n]={'reflection':verify(n,native)}
        if args.edges:
            for n in ('START65H','START65L','rally','STARTH'):
                result[n]['clipped_reflection']=verify(n,native,edges=True)
                if n.startswith('START65'):result[n]['clipped_glass']=verify(n,native,True,True)
        if args.live:result['live_texels']=live_sample(args.live,native)
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print(result)
