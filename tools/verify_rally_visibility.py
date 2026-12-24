"""Exercise the eight original VIS.TAB decisions for a four-vertex face."""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from capstone.x86 import X86_OP_MEM
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EBP, UC_X86_REG_EIP, UC_X86_REG_FS,
                               UC_X86_REG_GDTR, UC_X86_REG_GS)
from rally_f0_page_routes import decode, profiles, stack
from rally_f0_replays import Original

ROOT = Path('build/verification/rally-f0')
TABLE = Path('build/assessment/series/rally-cd/TABS/VIS.TAB')


def descriptor(base):
    return (0xcf93000000ffff | ((base & 0xffffff) << 16) | ((base >> 24) << 56))


Point=ctypes.c_int32*3
Quad=Point*4


def native_decision(native,table,radius,points):
    data=Quad(*(Point(*p) for p in points))
    loaded=native(table,radius,data)
    computed=native(None,radius,data)
    assert loaded==computed
    return loaded


def verify(name, data, values, facts, native, table, prefix=b'', samples=None):
    blob = Path(profiles[name]['image']).read_bytes()
    starts = facts['recorded_readers']
    assert len(starts)==1 and hashlib.sha256(blob).hexdigest()==profiles[name]['image_sha256']
    start = int(starts[0],16)
    buffer = int(facts['destination'],16)
    instructions = list(decode.disasm(blob[start:start+2300],start))
    reads = [j for j,i in enumerate(instructions)
             if any(op.type==X86_OP_MEM and buffer<=op.mem.disp<buffer+len(data) for op in i.operands)]
    assert len(reads)==8
    indices, offsets = [], []
    targets = set()
    for j in reads:
        vertex = instructions[j-7].operands[1].mem.disp
        indices.append((vertex-8)//2)
        offsets.append(instructions[j-1].operands[1].mem.disp)
        assert instructions[j].operands[1].mem.disp==buffer+0x27300
        assert instructions[j+6].mnemonic=='jge'
        targets.add(instructions[j+6].operands[0].imm)
    assert indices==[0,1,2,3]*2 and offsets==[0,0,0,0,4,4,4,0]
    [keep] = targets
    begin, discard = instructions[reads[0]-8].address, instructions[reads[-1]+7].address
    assert instructions[reads[-1]+7].op_str=='edi, 8'
    machine=Original.from_image(blob,{}).machine
    gdt, face, depths, coords = stack+0xe000, stack+0x1100, stack+0x2000, stack+0x3000
    desc = struct.pack('<QQQQQ',0,0xcf9b000000ffff,descriptor(0),descriptor(depths),descriptor(coords))
    machine.mem_write(gdt,desc)
    machine.reg_write(UC_X86_REG_GDTR,(0,gdt,len(desc)-1,0))
    machine.reg_write(UC_X86_REG_FS,24)
    machine.reg_write(UC_X86_REG_GS,32)
    machine.reg_write(UC_X86_REG_EBP,face)
    if prefix:
        # Keep the captured bytes and the original code in separate ranges.
        # The DOS memory immediately before VIS also contains relocated code.
        assert len(prefix)==65536
        copy=0x800000
        machine.mem_map(copy,0x40000)
        buffer=copy+len(prefix)
        for j in reads:
            op=instructions[j]
            assert op.disp_size==4
            machine.mem_write(op.address+op.disp_offset,struct.pack('<I',buffer+0x27300))
        machine.mem_write(copy,prefix)
    machine.mem_write(buffer,data)
    machine.mem_write(face+8,struct.pack('<4H',0,4,8,12))
    for stop in (keep,discard):
        machine.hook_add(UC_HOOK_CODE,lambda uc,*_:uc.emu_stop(),begin=stop,end=stop)
    count=accepted=0
    def check(radius, z, xy, candidate=False):
        nonlocal count,accepted
        machine.mem_write(face+0x20,struct.pack('<i',radius))
        machine.mem_write(depths,struct.pack('<8i',*(v for p in z for v in (p,0))))
        machine.mem_write(coords,struct.pack('<8i',*(v for p in xy for v in p)))
        machine.emu_start(begin,0,count=200)
        pc=machine.reg_read(UC_X86_REG_EIP)
        assert pc in (keep,discard)
        expected=False
        for v, axis in zip(indices,offsets,strict=True):
            delta=z[v]-radius
            if delta<0:
                index=0x27300//4+delta
                assert index>=0 or -index*4<=len(prefix)
                width=values[index] if index>=0 else struct.unpack_from('<i',prefix,len(prefix)+index*4)[0]
                threshold=ctypes.c_int32(width+radius).value
                expected |= threshold>=abs(xy[v][axis//4])
        points=[[*coord,depth] for coord,depth in zip(xy,z)]
        actual=native_decision(native,table,radius,points)
        if candidate:
            assert actual==-1
        else:
            assert actual==int(pc==keep),(name,radius,points,pc,actual)
        assert (pc==keep)==expected,(name,radius,z,xy,hex(pc))
        accepted+=expected
        count+=1
        return pc==keep
    for r in (0,1,53,512):
        for delta in (-40128,-40127,-1024,-129,-128,-127,-2,-1,0,1):
            edge = r+values[0x27300//4+min(-1,delta)]
            for vertex in range(4):
                z=[r]*4
                z[vertex]=r+delta
                for axis in (0,1):
                    for dist in (edge-1,edge,edge+1):
                        for sign in (-1,1):
                            xy=[[100000,100000] for _ in range(4)]
                            xy[vertex][axis]=sign*dist
                            check(r,z,xy)
    baseline=count,accepted
    candidate_results={}
    for level,rows in (samples or {}).items():
        discarded=[]
        for row in rows['unresolved_examples']:
            points=[row[i:i+3] for i in range(3,15,3)]
            if not check(row[2],[p[2] for p in points],[p[:2] for p in points],True):
                discarded.append(row)
        candidate_results[level]=dict(tested=len(rows['unresolved_examples']),discarded=discarded)
    count,accepted=baseline
    return dict(candidate_results=candidate_results,owner=hex(start),entry=hex(begin),retain=hex(keep),discard=hex(discard),
                test_cases=count,retained=accepted,discarded=count-accepted,
                vertex_order=indices,coordinate_byte_offsets=offsets)


def main():
    facts=json.loads((ROOT/'original-render-tables.json').read_text())
    data=TABLE.read_bytes()
    assert hashlib.sha256(data).hexdigest()==facts['sr_media_sha256']
    values=[v for v, in struct.iter_unpack('<i',data)]
    assert len(values)==40256
    assert all(v==(len(values)-i)*81//128 for i,v in enumerate(values))
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--live',type=Path)
    parser.add_argument('--dispatch',type=Path,help='ranked replay captures with live material dispatch tables')
    parser.add_argument('--prefixes',type=Path,help='directory of DOS captures from the ranked race')
    parser.add_argument('--candidates',type=Path,help='output of verify_rally_visibility_candidates.py')
    args=parser.parse_args()
    if bool(args.prefixes)!=bool(args.candidates):
        parser.error('--candidates and --prefixes must be supplied together')
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)/'vis.dylib'
        source='#include "screamerrally/sr_draw_visibility.h"\nint decide(const int32_t *t,int r,const int32_t p[4][3]){return rally_visibility_decision(t,r,p);}'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',path],input=source,text=True,check=True)
        native=ctypes.CDLL(str(path)).decide
        native.argtypes=[ctypes.POINTER(ctypes.c_int32),ctypes.c_int,Quad]
        table=(ctypes.c_int32*len(values))(*values)
        report={}
        samples=json.loads(args.candidates.read_text()) if args.candidates else None
        for name,f in facts['profiles'].items():
            prefix=b''
            if args.prefixes and name!='s2':
                edition={'rally':'STARTL','rally-3dfx':'STRT3FX'}.get(name,name)
                folder=args.prefixes/edition
                meta=json.loads((folder/'before-vis.json').read_text())
                prefix=(folder/'before-vis.bin').read_bytes()
                assert meta['executable']==edition and meta['table']==int(f['destination'],16)
                assert meta['table_sha256']==facts['sr_media_sha256']
                assert hashlib.sha256(prefix).hexdigest()==meta['sha256']
            report[name]=verify(name,data,values,f,native,table,prefix,samples if prefix else None)
        if args.prefixes:
            (args.prefixes/'decisions.json').write_text(json.dumps({n:r['candidate_results'] for n,r in report.items() if r['candidate_results']},indent=2)+'\n')
            for name,result in report.items():
                for level,cases in result['candidate_results'].items():
                    assert not cases['discarded'],(name,level,cases['discarded'][0])
        if args.live:
            measured={}
            for edition in ('STARTL','STARTH','START65L','START65H','STRT3FX'):
                case=json.loads((args.live/edition/'faces.json').read_text())
                name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(edition,edition)
                assert case['image_sha256']==profiles[name]['image_sha256']
                assert case['table_sha256']==facts['sr_media_sha256']
                for row in case['faces']:
                    actual=native_decision(native,table,row['radius'],row['points'])
                    assert actual==int(row['keep']),(edition,row,actual)
                measured[edition]=dict(faces=len(case['faces']),kept=sum(r['keep'] for r in case['faces']))
                if args.dispatch:
                    catalog=json.loads((ROOT/'material-selectors.json').read_text())['profiles'][name]
                    targets=json.loads((args.dispatch/edition/'poses/live-material-dispatch.json').read_text())
                    for selector in catalog['selectors']:
                        loaded=targets[hex(int(selector))]
                        assert len(loaded)==4 and loaded==catalog['initial_dispatch'][selector],(edition,selector,loaded)
                    measured[edition]['material_selectors']=len(catalog['selectors'])
            (args.live/'decisions.json').write_text(json.dumps(measured,indent=2)+'\n')
    (ROOT/'visibility-decisions.json').write_text(json.dumps(report,indent=2)+'\n')
    for name,result in report.items():
        print(name,result['test_cases'],result['retained'],result['discarded'])


if __name__=='__main__':
    main()
