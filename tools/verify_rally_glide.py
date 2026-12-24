#!/usr/bin/env python3
"""Compare Rally's typed 3Dfx conversion/state/fog with private STRT3FX code.

No GPU or game executable is used by the native service. Unicorn runs the
supplied original only in this developer oracle, with isolated memory and
intercepted allocation/Glide calls. This does not establish full-scene parity.
"""
import argparse,ctypes as C,hashlib,json,random,struct,subprocess
from pathlib import Path
from unicorn.x86_const import UC_X86_REG_ESI
from rally_glide_oracle import GlideImage, decode

class Info(C.Structure):
    _fields_=[('width',C.c_uint),('height',C.c_uint),('format',C.c_uint),('glow',C.c_int),('key',C.c_uint)]
class State(C.Structure):
    _fields_=[('p',C.c_uint*32),('f',C.c_float*80)]

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--image',type=Path,required=True)
p.add_argument('--s2-image',type=Path)
p.add_argument('--s2-data',type=Path,help="S2 data directory with original GFX containers")
p.add_argument('--output',type=Path,default=Path('build/verification/rally-glide'))
a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
image=a.image.read_bytes();digest=hashlib.sha256(image).hexdigest()
assert digest=='a1a839720b3e73381655e7c0db6b3b227935ce4a154e6f2457217645e8597154'
lib=a.output.resolve()/'rally-glide.dylib'
subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-fno-fast-math','-Iport/src','port/src/screamerrally/sr_draw_glide.c','port/src/screamer2/s2_draw_glide.c','-o',str(lib)],check=True)
l=C.CDLL(str(lib));l.rally_glide_texture.argtypes=[C.POINTER(Info),C.POINTER(C.c_uint),C.c_size_t,C.c_void_p,C.c_size_t,C.POINTER(C.c_ushort),C.c_uint,C.c_uint,C.c_uint,C.c_float,C.POINTER(C.c_uint)]
l.s2_glide_texture.argtypes=[C.c_ushort,*l.rally_glide_texture.argtypes]
l.rally_glide_material_state.argtypes=[C.POINTER(State),C.c_uint,C.c_int,C.c_uint]
l.rally_glide_fog_table.argtypes=[C.POINTER(C.c_ubyte),C.c_int,C.c_int]
l.s2_glide_material_state.argtypes=l.rally_glide_material_state.argtypes
l.s2_glide_fog_table.argtypes=l.rally_glide_fog_table.argtypes
source,out,pal=0x260000,0x2a0000,0x290000
o=GlideImage(image);u=o.u;calls=o.calls;run=o.execute
cross=None
if a.s2_image:
    s2_image=a.s2_image.read_bytes()
    s2_digest=hashlib.sha256(s2_image).hexdigest()
    assert s2_digest=='2da7c103cd9d91537f1b23c6fbe14024d71a6084323b41a31217fd5a42f55957'
    other=GlideImage(s2_image,s2=True)
    cross=dict(s2_sha256=s2_digest,texture_equal=0,texture_different=0,matching_fields={k:0 for k in ("dimensions","format","glow","key","pixels")},formats={},states_equal=0,fog_equal=0)
rng=random.Random(161123);cases=0;formats={};dimensions=[(4,4),(12,45),(254,254),(254,32),(120,45),(12,200),(8,8),(128,128),(32,64),(255,7)]
def game_textures(data):
    import dat_container,lzw
    for archive,names in [('CARS102',('AUTO1','AUTO5')),('MAP1L02',('MISC',)),('ENVP102',('ENV',))]:
        raw,entries=dat_container.read_container(data/'GFX'/(archive+'.DAT'))
        def entry(name):
            e=next(e for e in entries if e['name']==name)
            b=raw[e['offset']:e['offset']+e['stored']]
            return lzw.lzw_decode(b,expected=e['uncompressed']) if e['method'] else b
        for name in names:
            bank,hic=entry(name+'.MLB'),entry(name+'.HIC')
            limit=len(bank);pos=0
            while pos+32<=limit:
                kind,off,w,h,pal_offset=struct.unpack_from('<5I',bank,pos);pos+=32
                if not off:continue
                limit=min(limit,off)
                if kind not in (16,64,160,224,256,288):continue
                colors=struct.unpack_from('<256H',hic,8+pal_offset)
                frames=struct.unpack_from('<I',bank,off)[0]
                seen=set()
                for frame in range(frames):
                    at=struct.unpack_from('<I',bank,off+8+frame*4)[0]
                    if at in seen:continue
                    seen.add(at)
                    assert w and h and at+(h-1)*256+w<=len(bank),(name,frame,w,h)
                    yield kind,w,h,colors,bank[at:at+(h-1)*256+w],f'{archive}/{name}:{pos//32-1}:{frame}'

assets=list(game_textures(a.s2_data)) if a.s2_data else []
verified_assets=[]
for case in range(160+len(assets)):
    kind=[16,64,160,224,256,288][case%6];w,h=dimensions[case%len(dimensions)];quality=[1.,.85,.73,.9][case%4]
    payload=bytearray(96+65536);struct.pack_into('<8i',payload,0,kind,64,w,h,0,0,0,0);struct.pack_into('<4i',payload,64,1,0,96,0)
    # Include all palette indices, keyed borders and the two SMG blend modes.
    for y in range(h):
        for x in range(w):
            index=rng.randrange(256)
            if kind==288 and case%12==5 and 48<=index<64:index=0
            payload[96+y*256+x]=index
    colors=[rng.randrange(65536) for _ in range(256)];colours=(C.c_ushort*256)(*colors)
    if case>=160:
        kind,w,h,colors,texels,label=assets[case-160];quality=1.
        struct.pack_into('<8i',payload,0,kind,64,w,h,0,0,0,0)
        payload[96:]=texels.ljust(65536,b'\0')
        colours=(C.c_ushort*256)(*colors)
        verified_assets.append(label)
    dust=rng.randrange(0x1000);smoke=rng.randrange(0x1000);blend=(C.c_uint*80)()
    def expand444(c):return (c>>8&15)*17<<16|(c>>4&15)*17<<8|(c&15)*17
    for i in range(80):blend[i]=0 if i<16 else expand444(dust) if i<32 else expand444(smoke) if i<48 else 0xffffff
    u.mem_write(source,bytes(payload));u.mem_write(pal,struct.pack('<256H',*colors));u.mem_write(0x1479d4,bytes(56*3064));o.heap=0x200000;calls.clear()
    for addr,value in [(0x14739c,source),(0x1479cc,out),(0x147348,pal),(0x173fa4,0),(0x173f9c,dust),(0x173fa0,smoke)]:o.i(addr,value)
    o.f(0x12374c,quality);run(0xccae2,eax=0x40000,edx=7)
    ow,oh=struct.unpack('<2I',u.mem_read(out+8,8));fmt=o.geti(0x1479f8);glow=o.geti(0x147a08)
    expected=decode(o.geti(0x1479fc),ow*oh,fmt,o.geti(0x1479e0),u)
    info=Info();pixels=(C.c_uint*65536)()
    assert l.rally_glide_texture(C.byref(info),pixels,65536,bytes(payload[96:]),65536,colours,kind,w,h,quality,blend)
    assert (info.width,info.height,info.format,info.glow)==(ow,oh,fmt,glow),(case,kind,tuple(getattr(info,k) for k in ['width','height','format','glow']),(ow,oh,fmt,glow))
    assert list(pixels[:ow*oh])==expected,(case,kind,'texture mismatch',next((i,hex(x),hex(expected[i])) for i,x in enumerate(pixels[:ow*oh]) if x!=expected[i]))
    assert info.key==o.geti(0x1479e8)&0xffffffff,(case,'key')
    if cross:
        other.heap=0x200000
        other.u.mem_write(source,bytes(payload));other.u.mem_write(pal,struct.pack('<256H',*colors))
        other.u.mem_write(0x154da4,bytes(56*3064))
        for addr,value in [(0x15476c,source),(0x154d9c,out),(0x154718,pal),(0x181374,0),(0x18136c,dust),(0x181370,smoke)]:other.i(addr,value)
        other.f(0x13373c,quality);other.execute(0xce542,eax=0x40000,edx=7)
        sw,sh=struct.unpack('<2I',other.u.mem_read(out+8,8));sf=other.geti(0x154dc8)
        assert 0<sw<=256 and 0<sh<=256
        other_pixels=decode(other.geti(0x154dcc),sw*sh,sf,other.geti(0x154db0),other.u)
        fields=dict(dimensions=(sw,sh)==(ow,oh),format=sf==fmt,glow=other.geti(0x154dd8)==glow,
                    key=(other.geti(0x154db8)&0xffffffff)==info.key,pixels=other_pixels==expected)
        s2_info=Info()
        assert l.s2_glide_texture(0,C.byref(s2_info),pixels,65536,bytes(payload[96:]),65536,colours,kind,w,h,quality,blend)
        assert (s2_info.width,s2_info.height,s2_info.format,s2_info.glow,s2_info.key)==(sw,sh,sf,other.geti(0x154dd8),other.geti(0x154db8)&0xffffffff),(case,kind,hex(s2_info.key),hex(other.geti(0x154db8)))
        assert list(pixels[:sw*sh])==other_pixels,(case,kind,'S2 texture mismatch')
        equal=all(fields.values())
        for field,matched in fields.items():cross['matching_fields'][field]+=matched
        cross['texture_equal' if equal else 'texture_different']+=1
        pair=f'{kind}: S2 {sf} / Rally {fmt}'
        cross['formats'][pair]=cross['formats'].get(pair,0)+1
    cases+=1;formats[fmt]=formats.get(fmt,0)+1

# One original upload scans the material bank in file order. Small opaque
# RGB565 textures retain the latest key even though key testing is disabled.
bank_cases=0
if cross:
    l.s2_glide_bank_key.argtypes=[C.POINTER(C.c_ushort),C.c_void_p,C.c_size_t,C.POINTER(C.c_ushort),C.c_uint,C.c_uint]
    records=[(64,1),(16,0),(16,0),(224,2),(16,0)]
    colors=[0xf800,0x7bcf,0x041b]+[0]*253
    # Reserve the four colours above the first average, forcing a downward search.
    colors[3:7]=[0x3d0,0x3d1,0x3d2,0x3d3]
    colours=(C.c_ushort*256)(*colors)
    payload=bytearray(0x1800)
    for i,(kind,index) in enumerate(records):
        off=256+16*i;at=512+1024*i
        struct.pack_into('<8i',payload,32*i,kind,off,4,4,0,0,0,0)
        struct.pack_into('<4i',payload,off,1,0,at,0)
        for y in range(4):payload[at+y*256:at+y*256+4]=bytes([index])*4
    other.heap=0x200000;other.u.mem_write(0x154da4,bytes(56*3064))
    other.u.mem_write(source,bytes(payload));other.u.mem_write(pal,struct.pack('<256H',*colors))
    other.f(0x13373c,1.);other.execute(0xce542,eax=0x40000,edx=7)
    inherited=C.c_ushort(0)
    for i,(kind,index) in enumerate(records):
        at=512+1024*i;src=bytes(payload[at:at+1024]);desc=0x154da4+i*56
        assert l.s2_glide_texture(inherited.value,C.byref(info),pixels,65536,src,len(src),colours,kind,4,4,1.,blend)
        assert info.key==other.geti(desc+20)
        assert list(pixels[:16])==decode(other.geti(desc+40),16,10,0,other.u)
        if kind!=16:assert l.s2_glide_bank_key(C.byref(inherited),src,len(src),colours,4,4)
        bank_cases+=1

state_cases=0
for kind,mode in [(16,0),(64,1),(160,5),(224,3),(256,6),(288,7)]:
    for glow in [0,1]:
        if kind!=288 and glow:continue
        calls.clear();o.i(o.STACK+0x2c,mode);o.i(0x173fb8,-1);o.i(0x173ff8,-1);o.i(0x12373c,1);o.i(0x147a08,glow);o.i(0x1479e8,0x12ab34)
        u.reg_write(UC_X86_REG_ESI,0x1479d4);run(0xcc388,0xcc5e8)
        captured={n:args for n,args in calls};state=State();assert l.rally_glide_material_state(C.byref(state),kind,glow,0x12ab34)
        assert list(state.p[16:20])==list(captured['_GRALPHABLENDFUNCTION@16']),(kind,glow,captured)
        assert list(state.p[26:28])==list(captured['_GRTEXCLAMPMODE@12'][1:])
        assert state.p[10]==captured['_GRCHROMAKEYMODE@4'][0]
        assert list(state.p[24:26])==list(captured['_GRTEXFILTERMODE@12'][1:])
        if cross:
            other.i(other.STACK+0x2c,mode);other.i(0x181388,-1);other.i(0x1813c8,-1);other.i(0x13372c,1)
            other.i(0x154dd8,glow);other.i(0x154db8,0x12ab34)
            other.u.reg_write(UC_X86_REG_ESI,0x154da4);other.execute(0xcdde8,0xce048)
            assert other.calls==calls,(kind,other.calls,calls)
            native=State()
            assert l.s2_glide_material_state(C.byref(native),kind,glow,0x12ab34) and bytes(native)==bytes(state)
            cross['states_equal']+=1
        state_cases+=1
fog_cases=0
for distance in [-1,-800,-6000,-15000,-25000,-35000,-43808,-90000]:
    for coloured in [0,1]:
        calls.clear();u.mem_write(0x173f3c,bytes(64));o.i(0x174000,0);o.i(0x174004,0);o.i(0x174008,coloured)
        run(0x5527a,eax=distance,edx=0);actual=(C.c_ubyte*64)();assert l.rally_glide_fog_table(actual,distance,coloured)
        assert bytes(actual)==u.mem_read(0x173f3c,64),(distance,coloured,list(actual),list(u.mem_read(0x173f3c,64)))
        if cross:
            other.u.mem_write(0x18130c,bytes(64));other.i(0x1813d0,0);other.i(0x1813d4,0);other.i(0x1813d8,coloured)
            other.execute(0x56ca6,eax=distance,edx=0)
            native=(C.c_ubyte*64)()
            assert l.s2_glide_fog_table(native,distance,coloured)
            assert bytes(native)==bytes(actual)==other.u.mem_read(0x18130c,64)
            cross['fog_equal']+=1
        fog_cases+=1
(a.output/'results.json').write_text(json.dumps(dict(passed=True,s2_comparison=cross,s2_native_texture_cases=cases if cross else 0,real_s2_frames=verified_assets,s2_bank_cases=bank_cases,texture_cases=cases,formats=formats,state_cases=state_cases,fog_cases=fog_cases,reference_image_sha256=digest,scope='original texture conversion, resizing, material Glide calls and fog table; not full-scene pixel parity'),indent=2)+'\n')
print('PASS original Glide', 'S2 + Rally' if cross else 'Rally', cases,'textures,',state_cases,'material states,',fog_cases,'fog tables')
