"""Identify the spline actually used by each opening-demo car and check its cursor in DOSBox-X."""
import ctypes as C
import hashlib
import json
import re
import struct
import subprocess
import tempfile
import time
from pathlib import Path

from capture_rally_attract_reference import arguments, original_session
from rally_f0_page_routes import profiles
from rally_f0_replays import indexed


class PathView(C.Structure):
    _fields_ = [('data',C.c_void_p),('size',C.c_size_t),('count',C.c_int)]


class Cursor(C.Structure):
    _fields_ = [('progress',C.c_float),('laps',C.c_int),('node',C.c_int),('half',C.c_int),
                ('share',C.c_float),('lateral',C.c_float),('point',C.c_int*3),('lap_delta',C.c_int)]


def identify(assets, records):
    # The loader writes cumulative distance into the last word of each record.
    def authored(data):
        return b''.join(data[i:i+44] for i in range(0,len(data),56))
    wanted = authored(records)
    paths = [p for p in assets.glob('MAP*/*.SPL') if p.stat().st_size==8+len(records)
             and authored(p.read_bytes()[8:])==wanted]
    assert len(paths)==1, paths
    return paths[0]


def main():
    parser=arguments()
    parser.add_argument('--assets',type=Path,default=Path('build/assessment/series/rally-dec'))
    parser.add_argument('--diagnose',action='store_true')
    args=parser.parse_args()
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    basefun=indexed('rally')[0x146f8]
    [entry]=[pc for pc,fn in indexed(name).items() if fn['candidate_sha256']==basefun['candidate_sha256']]
    image=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    # Stop after both timing callbacks and before the routine restores registers.
    last=entry+0x1561f-0x146f8
    assert image[last:last+3]==bytes.fromhex('89ec5d') or image[last:last+3]==bytes.fromhex('8be55d')
    with tempfile.TemporaryDirectory() as scratch, original_session(args) as (cmd,tmp):
        dll=Path(scratch)/'path.dylib'
        subprocess.run(['cc','-Iport/src','-O2','-ffp-contract=off','-dynamiclib','port/src/screamerrally/sr_world_path.c','-o',dll],check=True)
        native=C.CDLL(str(dll))
        native.rally_path_track.argtypes=[C.POINTER(PathView),C.POINTER(Cursor),C.POINTER(C.c_float),C.c_float]
        def read(addr,size):
            assert '0 inaccessible' in cmd(f'EXEC REFREAD {addr:x} {size:x} ROUTE.BIN')
            data=(tmp/'ROUTE.BIN').read_bytes()
            assert len(data)==size
            return data
        def regs(query):
            text=cmd('EXEC EV '+query)
            values=re.findall(r'(?mi)^([0-9a-f]+(?: [0-9a-f]+)*)\s*$',text)
            return tuple(int(v,16) for v in values[-1].split()) if values else ()
        def visit(pc):
            cmd('EXEC BPDEL *')
            cmd(f'EXEC BP 160:{pc:x}')
            cmd('EXEC RUN')
            deadline=time.monotonic()+110
            capture=deadline-100 if args.diagnose else None
            while regs('CS EIP')!=(0x160,pc):
                if capture and time.monotonic()>=capture:
                    cmd('EXEC REFSCREEN')
                    capture=None
                assert time.monotonic()<deadline, (hex(pc),regs('CS EIP'))
                time.sleep(.06)
        base=None
        # Wait for the DOS loader to finish copying the LE image.
        time.sleep(1.5)
        for _ in range(120):
            time.sleep(.15)
            if regs('CS EIP')[:1]!=(0x160,):
                continue
            cmd('BREAK')
            mem=read(0x100000,0x280000)
            matches=[i+0x100000 for i in range(0,0x200000,4096)
                     if mem[i+entry:i+entry+44]==image[entry:entry+44] and mem[i+last:i+last+9]==image[last:last+9]]
            if len(matches)==1:
                base=matches[0]
                break
            cmd('EXEC RUN')
        assert base
        rows=[]
        cache={}
        for _ in range(6):
            visit(base+entry)
            (car,)=regs('EAX')
            record=read(car,0x500)
            def get(off,fmt='i'):
                return struct.unpack_from('<'+fmt,record,off)[0]
            route=get(0xc4)
            pointer=struct.unpack('<I',read(base+entry+0x14771-0x146f8,4))[0]
            tables=struct.unpack('<I',read(pointer,4))[0]
            descriptor=read(tables+36*route,32)
            data=struct.unpack_from('<I',descriptor)[0]
            nodes=struct.unpack_from('<i',descriptor,28)[0]
            assert 1<nodes<=4096
            if data not in cache:
                file=identify(args.assets,read(data,56*nodes))
                raw=file.read_bytes()
                buf=C.create_string_buffer(raw)
                cache[data]=(file,buf,PathView(C.cast(buf,C.c_void_p),len(raw),nodes))
            file,_,view=cache[data]
            cursor=Cursor(progress=get(0x4b8,'f'),laps=get(0x4a8))
            cursor.point[1]=get(0xd8)
            position=(C.c_float*3)(*struct.unpack_from('<3i',record,0x4d8))
            assert native.rally_path_track(C.byref(view),C.byref(cursor),position,get(0x4c4,'f'))
            visit(base+last)
            previous_progress=get(0x4b8,'f')
            before=get(0x4a8)
            record=read(car,0x500)
            actual=(get(0xc8),get(0xd0),get(0xcc,'f'),get(0x4b8,'f'),get(0x4c0,'f'),*struct.unpack_from('<3i',record,0xd4))
            expected=(cursor.node,cursor.half,cursor.share,cursor.progress,cursor.lateral,*cursor.point)
            assert actual==expected,(actual,expected)
            assert get(0x4a8)==before+cursor.lap_delta
            rows.append(dict(driver=get(0),car=hex(car),route=route,file=file.name,position=list(position),
                             node=cursor.node,half=cursor.half,share=cursor.share,progress=cursor.progress,lateral=cursor.lateral,
                             previous_progress=previous_progress,previous_laps=before,laps=get(0x4a8),wrap=cursor.lap_delta))
        assert len({r['car'] for r in rows})==6,rows
        (args.output/'tracking.json').write_text(json.dumps(dict(exe=args.exe,entry=hex(entry),rows=rows),indent=2)+'\n')
        print(args.exe,[(r['driver'],r['route'],r['file']) for r in rows],flush=True)


if __name__=='__main__':
    main()
