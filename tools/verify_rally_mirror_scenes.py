"""Compare original mirror frame artwork with a normal solo race with M held and released."""
import argparse
from unicorn.x86_const import (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP,UC_X86_REG_EIP)
from rally_f0_replays import Original,STOP,stack,u32
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from verify_rally_battle_camera_keys import keyboard_shim


def trim(w,high,track):
    assets=Path('build/assessment/series/rally-dec')
    raw=(assets/f"GAME{2 if high else 1}/MIRROR_{'H' if w==640 else 'L'}.PKC").read_bytes()
    dac=(assets/f'MAP{track}1/MAP{track}.COL').read_bytes()
    p=516 if high else 0
    offset=0
    mask={}
    while p+4<=len(raw):
        count=struct.unpack_from('<i',raw,p)[0];p+=4
        if count==0:break
        if count>0:
            for i,idx in enumerate(raw[p:p+count]):
                if high:
                    word=struct.unpack_from('<H',raw,idx*2)[0]
                    r,g,b=word>>11,word>>5&63,word&31
                    rgb=bytes(((r<<3)|(r>>2),(g<<2)|(g>>4),(b<<3)|(b>>2)))
                else:rgb=bytes((v<<2)|(v>>4) for v in dac[idx*3:idx*3+3])
                mask[offset+i]=rgb
            p+=count
        offset+=abs(count)
    return mask


def glide_rows():
    machine=Original('rally-3dfx').machine
    src,dst=0x500000,0x600000
    for address in (src,dst):machine.mem_map(address,0x100000)
    # Encode each row into its first two pixels. Execute the actual PKC loader's scaler.
    machine.mem_write(src,b''.join(struct.pack('<H',row)+bytes(638) for row in range(400)))
    sp=stack+0x8000;machine.mem_write(sp,u32(STOP)+u32(src)+u32(dst))
    for reg,value in [(UC_X86_REG_ESP,sp),(UC_X86_REG_EAX,640),(UC_X86_REG_EDX,400),
                      (UC_X86_REG_EBX,640),(UC_X86_REG_ECX,480)]:machine.reg_write(reg,value)
    machine.emu_start(0xdb470,STOP,count=8000000)
    assert machine.reg_read(UC_X86_REG_EIP)==STOP
    return [int.from_bytes(machine.mem_read(dst+y*640,2),'little') for y in range(480)]


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ('binary','data','output'):p.add_argument('--'+arg,required=True,type=Path)
    p.add_argument('--italy',action='store_true',help='Use the Arcade Italy grid of the DOSBox reference')
    p.add_argument('--reference',type=Path,help='Directory containing dosbox-startl and dosbox-3dfx captures of Italy')
    p.add_argument('--measure-existing',action='store_true')
    a=p.parse_args()
    report={}
    with tempfile.TemporaryDirectory() as t:
        lib=keyboard_shim(Path(t),a.binary)
        for res,render,backend in ([(r,c,'metal') for c in ('256','65k') for r in ('low','high')]+
                                   [('high','3dfx',b) for b in ('metal','opengl')]):
            dest=a.output.resolve()/f'{res}-{render}-{backend}';dest.mkdir(parents=True,exist_ok=True)
            frames=[]
            for on in (False,True):
                pic=dest/('on.ppm' if on else 'off.ppm')
                if not a.measure_existing:
                    with tempfile.TemporaryDirectory() as home:
                        env=dict(os.environ,DYLD_INSERT_LIBRARIES=str(lib),SDL_VIDEODRIVER='dummy',
                                 SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1',OS_RALLY_FRAMES='8',
                                 OS_RALLY_MENU_SCRIPT='abcEEDDEEEDEQ' if a.italy else 'abcEDDEEEEEQ',OS_RALLY_RACE_CAPTURE=str(pic))
                        if on:env['OS_TEST_MIRROR_KEY']='1'
                        cmd=[a.binary.resolve(),'-data',a.data.resolve(),'-game','3','-home',home,
                             '-res',res,'-backend',backend,*(['-renderer','3dfx'] if render=='3dfx' else ['-colors',render])]
                        with pic.with_suffix('.log').open('w') as out:subprocess.run(cmd,env=env,stdout=out,stderr=subprocess.STDOUT,check=True,timeout=90)
                assert f'Rally driving: track={5 if a.italy else 3}' in pic.with_suffix('.log').read_text()
                _,dims,_,pixels=pic.read_bytes().split(b'\n',3);w,h=map(int,dims.split())
                frames.append(pixels)
            raw=trim(w,render!='256',5 if a.italy else 3)
            if render=='3dfx':
                mask={y*w+x:raw[src*w+x] for y,src in enumerate(glide_rows()) for x in range(w) if src*w+x in raw}
            else:mask=raw
            # In Arcade the competitor strip is drawn over the top-middle
            # of the frame after the mirror. The Free Driving route covers the full trim.
            s=w//320
            visible={i:v for i,v in mask.items() if not (a.italy and 108*s<=i%w<212*s and i//w<=(34 if render=='3dfx' else 14*s))}
            hits=sum(frames[1][3*i:3*i+3]==v for i,v in visible.items())
            interior=outside=0;s=w//320
            y0,y1=(34,118) if render=='3dfx' else (14*s,49*s)
            for i in range(w*h):
                if frames[0][3*i:3*i+3]==frames[1][3*i:3*i+3] or i in mask:continue
                if 80*s<i%w<=240*s and y0<=i//w<y1:interior+=1
                else:outside+=1
            report[dest.name]=dict(frame_pixels=len(visible),covered_by_strip=len(mask)-len(visible),matching=hits,changed_interior=interior,changed_outside=outside)
            if a.reference and a.italy and (render=='3dfx' or (w==320 and render=='256')):
                folder=a.reference/('dosbox-3dfx' if render=='3dfx' else 'dosbox-startl')
                ref=json.loads((folder/'reference.json').read_text())
                def native_size(label):
                    return subprocess.check_output(['ffmpeg','-v','error','-i',str(folder/ref[label]['frame']),
                        '-vf',f'scale={w}:{h}:flags=neighbor','-pix_fmt','rgb24','-f','rawvideo','-'])
                on=native_size('on');off=native_size('off')
                matches=lambda pic,i: max(abs(x-y) for x,y in zip(pic[3*i:3*i+3],visible[i]))<=8
                reference_hits=sum(matches(on,i) for i in visible)
                off_hits=sum(matches(off,i) for i in visible)
                # Compare the full central glass and report the mean absolute RGB difference.
                idx=[i for i in range(w*h) if 85*s<=i%w<235*s and y0+3*s<=i//w<y1-3*s]
                error=sum(sum(abs(x-y) for x,y in zip(on[i*3:i*3+3],frames[1][i*3:i*3+3])) for i in idx)
                report[dest.name].update(original_trim_matches=reference_hits,original_off_matches=off_hits,
                                         glass_pixels=len(idx),mean_absolute_rgb=round(error/(3*len(idx)),2))
                assert reference_hits>off_hits and reference_hits>=.97*len(visible)
            print(dest.name,report[dest.name],flush=True)
    (a.output/'scenes.json').write_text(json.dumps(report,indent=2)+'\n')
    assert all(r['matching']==r['frame_pixels'] and r['changed_interior']>1000 and r['changed_outside']==0 for r in report.values())
