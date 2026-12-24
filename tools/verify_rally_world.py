"""Compare Rally's native collision queries with original DOS code using actual track files."""
import argparse
import ctypes as C
import hashlib
import json
import struct
import subprocess
import tempfile
from collections import Counter
from pathlib import Path

from rally_f0_replays import Original, indexed, match
from rally_f0_page_routes import directory, profiles

MMP, UNR, TABLE = 0x800000, 0x1000000, 0x700000


class Bytes(C.Structure):
    _fields_ = [('data', C.c_void_p), ('size', C.c_size_t)]


class Map(C.Structure):
    _fields_ = [('mmp', Bytes), ('objects', Bytes), ('offsets', Bytes),
                ('last_direction', C.c_void_p), ('last_wall', C.c_void_p), ('flags', C.c_uint)]


def u32(data, off):
    return struct.unpack_from('<I', data, off)[0]


def word(value):
    return struct.pack('<I', value & 0xffffffff)


def relocate_track(mmp, unr):
    relocated = bytearray(mmp)
    records = {'road': [], 'wall': [], 'piece': []}
    def relocate(at):
        value = u32(mmp, at)
        valid = value not in (0, 0xffffffff)
        relocated[at:at+4] = word(MMP + value if valid else -1)
        return value if valid else None

    for z in range(256):
        row = relocate(4*z)
        if row is None:
            continue
        for x in range(256):
            cell = relocate(row + 4*x)
            if cell is None:
                continue
            for field in range(5):
                relocate(cell + 4*field)
            for name, field, stride, pos in [('piece',0,64,8), ('road',2,12,4), ('wall',3,28,4)]:
                at = u32(mmp,cell+4*field)
                for i in range(u32(mmp,cell+20+4*field)):
                    off = at + stride*i + pos
                    px = struct.unpack_from('<i',mmp,off)[0]
                    pz = struct.unpack_from('<i',mmp,off+(8 if name=='piece' else 4))[0]
                    records[name].append((px,pz))
    count = u32(unr,4)
    header = 8+4*count
    table = b''.join(word(UNR+header+u32(unr,8+4*i)) for i in range(count))
    return relocated, table, records


def sampled_positions(records):
    points = []
    for name, entries in records.items():
        if not entries:
            continue
        for i in range(min(16,len(entries))):
            x,z=entries[i*(len(entries)-1)//15]
            points.extend([(x,z),(x+137,z-211)])
    return list(dict.fromkeys(points + [(0x90000,0x90000)]))


def check_track(lib, original, fields, ground, nearest, mmp, unr):
    data = Map()
    buffers = [C.create_string_buffer(b) for b in (mmp,unr)]
    assert lib.rally_world_map_init(C.byref(data),*(Bytes(C.addressof(p),len(p)-1) for p in buffers))
    relocated, table, records = relocate_track(mmp,unr)
    uc = original.machine
    for addr, block in ((MMP,bytes(relocated)),(UNR,unr),(TABLE,table)):
        size=(len(block)+4095)&~4095
        uc.mem_map(addr,size)
        uc.mem_write(addr,block)
    def put(addr, value):
        uc.mem_write(fields[addr],word(value))
    def get(addr, fmt):
        return struct.unpack(fmt,uc.mem_read(fields[addr],struct.calcsize(fmt)))
    put(0x1134c8,MMP)
    put(0x1371d0,TABLE)
    put(0x11e510,0)
    counts=Counter()
    for x,z in sampled_positions(records):
        put(0x11e4f4,x)
        put(0x11e4fc,z)
        for only in (0,1):
            hit=original.run(ground,only,0)
            height,normal,kind=C.c_int(),(C.c_int*3)(),C.c_int()
            found=lib.rally_map_ground(C.byref(data),only,x,z,C.byref(height),normal,C.byref(kind))
            assert hit==found,(x,z,only,'ground',hit,found)
            if hit and not only:
                actual=(height.value,*normal,kind.value)
                expected=(*get(0x3fe6c,'<i'),*get(0x3fe74,'<3i'),*get(0x3fec0,'<i'))
                assert actual==expected,(x,z,actual,expected)
            counts['ground_hit' if hit else 'ground_miss']+=1
        for walls,flags in ((0,0),(0,8),(1,0)):
            put(0x132a48,flags)
            data.flags=flags
            hit=original.run(nearest,walls,0)
            record=(C.c_float*7)()
            found=lib.rally_map_nearest(C.byref(data),walls,x,z,record)
            assert found==hit,(x,z,walls,flags,found,hit)
            if walls and data.last_wall:
                ptr,=get(0x11e500,'<I')
                expected=struct.unpack('<f6i',uc.mem_read(ptr,28))
            elif not walls and data.last_direction:
                expected=(*get(0x11e504,'<f'),*get(0x11e508,'<ii'))
            else:
                expected=()
            assert list(record[:len(expected)])==list(map(float,expected)),(x,z,walls,flags,list(record),expected)
            counts[('wall' if walls else 'road')+('_hit' if found else '_miss')]+=1
    for addr,block in ((MMP,mmp),(UNR,unr),(TABLE,table)):
        uc.mem_unmap(addr,(len(block)+4095)&~4095)
    return counts


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets',type=Path,default=Path('build/assessment/series/rally-dec'))
    parser.add_argument('--profile',choices=[k for k in profiles if k!='s2'],action='append')
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        dll=Path(work)/'world.dylib'
        subprocess.run(['cc','-Iport/src','-O2','-ffp-contract=off','-dynamiclib','port/src/screamerrally/sr_world.c','-o',dll],check=True)
        lib=C.CDLL(str(dll))
        lib.rally_world_map_init.argtypes=[C.POINTER(Map),Bytes,Bytes]
        baseline=indexed('rally')
        report={}
        for profile in args.profile or [k for k in profiles if k!='s2']:
            original=Original(profile)
            fields={}
            pcs=[match(original,baseline,pc,fields) for pc in (0x21b00,0x22bfc,0x21b98,0x21d2c)]
            rows={}
            for n in range(1,8):
                for detail in ('L','H'):
                    palette=1 if profile in ('rally','STARTH') else 2
                    stem=args.assets/f'MAP{n}{palette}'/f'MAP{n}{detail}'
                    mmp,unr=[stem.with_suffix(ext).read_bytes() for ext in ('.MMP','.UNR')]
                    counts=check_track(lib,original,fields,*pcs[:2],mmp,unr)
                    assert counts['ground_hit']>0 and counts['ground_miss']>0
                    rows[stem.name]=dict(palette=palette,counts=counts,mmp=hashlib.sha256(mmp).hexdigest(),unr=hashlib.sha256(unr).hexdigest())
            report[profile]=dict(image_sha256=profiles[profile]['image_sha256'],tracks=rows)
            print(profile,len(rows),'track configurations verified',flush=True)
        if not args.profile:
            (directory/'world-original-native.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
