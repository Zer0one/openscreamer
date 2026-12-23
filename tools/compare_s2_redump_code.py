"""Map complete contiguous Italian S2 routine bodies into identified Redump STARTL images.

LE fixups and external relative control transfers may move. Internal branch offsets,
all other instruction bytes, and the positions of all LE fixups must agree.
"""
import argparse
from bisect import bisect_left
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import struct
from zipfile import ZipFile
from capstone import Cs,CS_ARCH_X86,CS_MODE_32,CS_GRP_CALL,CS_GRP_JUMP
from capstone.x86 import X86_OP_IMM
from unle import parse_le, materialize, apply_fixups

def exe_files(archive,track,names=('STARTL.EXE',)):
    with ZipFile(archive) as cd,cd.open(track) as stream:
        cache=bytearray(stream.read(65536))
        stride,offset=next((s,o) for s,o in [(2048,0),(2352,16),(2352,24)]
                           if cache[16*s+o:16*s+o+6]==b'\x01CD001')
        def extent(sector,size):
            n=(size+2047)//2048
            end=(sector+n)*stride
            if len(cache)<end:cache.extend(stream.read(end-len(cache)))
            if end>len(cache):raise ValueError('Truncated ISO extent')
            return b''.join(cache[i*stride+offset:i*stride+offset+2048] for i in range(sector,sector+n))[:size]
        def entries(block):
            at=0
            while at<len(block):
                size=block[at]
                if not size:at=(at//2048+1)*2048;continue
                name=block[at+33:at+33+block[at+32]].decode('ascii').split(';')[0]
                yield name,(struct.unpack_from('<I',block,at+2)[0],struct.unpack_from('<I',block,at+10)[0])
                at+=size
        directory=dict(entries(extent(16,2048)[156:190]))['\0']
        root=dict(entries(extent(*directory)))
        for side in ('START0','START1'):
            contents=dict(entries(extent(*root[side])))
            for name in names:
                yield '/'+side+'/'+name,extent(*contents[name])

def compile_patterns(image,functions,sites,code):
    dis=Cs(CS_ARCH_X86,CS_MODE_32);dis.detail=True
    result={};excluded=Counter()
    for f in functions:
        start=int(f['entry'],16);ranges=f['body_ranges']
        if not code['base']<=start<code['base']+code['vsize']:excluded['outside_object_one']+=1;continue
        if len(ranges)!=1 or int(ranges[0]['start'],16)!=start:
            excluded['noncontiguous']+=1;continue
        end=int(ranges[0]['end'],16)+1
        if end>code['base']+code['vsize']:
            excluded['outside_object_one']+=1;continue
        ins=list(dis.disasm(image[start:end],start))
        if not ins or ins[-1].address+ins[-1].size!=end:
            excluded['incomplete_decode']+=1;continue
        fix=tuple(p-start for p in sites[bisect_left(sites,start):bisect_left(sites,end)])
        mask=bytearray(b'\x01'*(end-start));refs=[]
        for p in fix:mask[p:p+4]=bytes(4)
        for i in ins:
            if not (i.group(CS_GRP_CALL) or i.group(CS_GRP_JUMP)) or not i.imm_size or i.operands[0].type!=X86_OP_IMM:continue
            target=i.operands[0].imm
            if start<=target<end:continue
            pos=i.address-start+i.imm_offset
            mask[pos:pos+i.imm_size]=bytes(i.imm_size)
            refs.append((i.address-start+i.size,pos,i.imm_size,target))
        spans=[(m.start(),image[start+m.start():start+m.end()]) for m in re.finditer(b'\x01+',mask)]
        anchor=max(spans,key=lambda x:len(x[1]),default=(0,b''))
        if len(anchor[1])<4:excluded['short_anchor']+=1;continue
        result[start]=(end-start,fix,spans,anchor,refs)
    return result,dict(excluded)

def map_image(blob,patterns):
    header,objects=parse_le(blob);image=materialize(blob,header,objects)
    fix=apply_fixups(blob,header,objects,image)['sites']
    code=objects[0];lo=code['base'];hi=lo+code['vsize']
    candidates={}
    for entry,(length,sites,spans,(offset,anchor),_) in patterns.items():
        at=lo;matches=[]
        while True:
            found=image.find(anchor,at,hi)
            if found<0:break
            at=found+1;base=found-offset;end=base+length
            if base<lo or end>hi or any(not image.startswith(segment,base+d) for d,segment in spans):continue
            if tuple(p-base for p in fix[bisect_left(fix,base):bisect_left(fix,end)])!=sites:continue
            matches.append(base)
        candidates[entry]=matches
    unique={entry:r[0] for entry,r in candidates.items() if len(r)==1}
    graph={};checks=0;bad=0
    for entry,base in unique.items():
        mapped=[]
        for nxt,d,n,target in patterns[entry][4]:
            if target not in unique:continue
            expected=unique[target];actual=base+nxt+int.from_bytes(image[base+d:base+d+n],'little',signed=True)
            mapped.append(dict(source_target=hex(target),target=hex(actual),matches=actual==expected));checks+=1;bad+=actual!=expected
        if mapped:graph[hex(entry)]=mapped
    return dict(image_sha256=hashlib.sha256(image).hexdigest(),entry=hex(next(o['base'] for o in objects if o['index']==header['eip_obj'])+header['eip']),
                unique=len(unique),ambiguous=sum(len(x)>1 for x in candidates.values()),missing=sum(not x for x in candidates.values()),
                checked_edges=checks,disagreeing_edges=bad,matches={hex(k):[hex(v) for v in values] for k,values in candidates.items()},edges=graph)

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--inventory',type=Path,default=Path('build/verification/rally-f0'));a=p.parse_args()
    root=a.inventory;media=root/'s2-redump';base=Path('build/assessment/rally-re')
    image=(base/'s2-fixed.bin').read_bytes();layout=json.loads((base/'s2-fixed-layout.json').read_text())
    functions=json.loads((root/'page-catalog/s2-functions.json').read_text())
    patterns,excluded=compile_patterns(image,functions,layout['fixup_sites'],layout['objects'][0])
    out={'source_sha256':hashlib.sha256(image).hexdigest(),'total_functions':len(functions),'compared':len(patterns),'excluded':excluded,'images':{}}
    for file in sorted(media.glob('Screamer 2 *.json')):
        disc=json.loads(file.read_text());known={r['iso_path']:r for r in disc['executables']}
        if all(r['md5'] in out['images'] for r in known.values()):continue
        for side,blob in exe_files(disc['archive'],disc['data_track']):
            digest=hashlib.md5(blob).hexdigest()
            assert digest==known[side]['md5'] and hashlib.sha256(blob).hexdigest()==known[side]['sha256']
            if digest in out['images']:continue
            m=map_image(blob,patterns)
            if digest=='4f5c9e664c8af30d9d20444f68935fd7':
                assert m['image_sha256']==out['source_sha256']
                assert all(k in v for k,v in m['matches'].items())
            out['images'][digest]=m
            print(digest,m['unique'],m['ambiguous'],m['missing'],m['checked_edges'],m['disagreeing_edges'],flush=True)
    (media/'routine-correspondences.json').write_text(json.dumps(out,indent=2)+'\n')
if __name__=='__main__':main()
