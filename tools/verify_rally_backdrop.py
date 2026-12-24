"""Compare complete daylight backdrop buffers with the four original DOS software walkers."""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_ESP
from rally_f0_page_routes import decode, profiles, stack
from rally_f0_replays import Original, STOP, u32


def compare(name, paint, sine, view):
    blob=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest()==profiles[name]['image_sha256']
    sig=bytes.fromhex('60b8782cfffff72d')
    assert blob.count(sig)==1
    entry=blob.index(sig)
    ops=list(decode.disasm(blob[entry:entry+1000],entry))
    ops=ops[:next(i for i,v in enumerate(ops) if v.mnemonic=='ret')+1]
    def locate(instruction):
        return next(v for v in ops if instruction(v))
    uc=Original.from_image(blob,{}).machine
    src,dest,cam=0x500000,0x700000,stack+0x200
    uc.mem_map(src,0x100000)
    uc.mem_map(dest-0x10000,0x100000)
    def set_value(op,value):
        uc.mem_write(op.mem.disp,u32(value&0xffffffff))
    loads=[op for op in ops if op.mnemonic=='mov' and op.op_str.startswith('esi, dword ptr [0x')]
    set_value(loads[0].operands[1],cam)
    set_value(loads[1].operands[1],src)
    set_value(locate(lambda v:v.op_str.startswith('edi, dword ptr [0x')).operands[1],dest)
    set_value(locate(lambda v:v.mnemonic=='test' and v.op_str.startswith('dword ptr [0x')).operands[0],1)
    high='65' in name
    scale=2 if name.endswith('H') else 1
    width=320*scale
    height={'solo':200*scale,'mirror':35*scale,'battle':100*scale-2}[view]
    centre=int(height*.65)
    set_value(ops[7].operands[1],centre)
    set_value(locate(lambda v:v.mnemonic=='cmp' and v.op_str.startswith('ebx, dword ptr [')).operands[1],height)
    ground=0x6ab5 if high else 193
    packed_ground=ground* (0x10001 if high else 0x01010101)
    set_value([v for v in ops if v.mnemonic=='mov' and v.op_str.startswith('eax, dword ptr [0x')][-2].operands[1],packed_ground)
    if not high:
        set_value(locate(lambda v:v.mnemonic=='bt').operands[0],0)
    # A non-repeating pattern distinguishes adjacent source rows and columns.
    source=hashlib.shake_256(b'Rally sky raster').digest(512*256*(1+high))
    uc.mem_write(src,source)
    n=width*height
    rawbuf=(ctypes.c_ubyte*(n*(1+high)))()
    cases=[]
    poses=((0,0),(1958,1542),(1800,1023),(220,1024),(64,1001),(2000,511)) if view=='solo' else ((0,0),(5,518),(64,1001),(2000,511))
    for pitch,heading in poses:
        set_value(ops[2].operands[0],sine(pitch))
        uc.mem_write(cam+4,u32(heading))
        sp=stack+0x8000
        uc.reg_write(UC_X86_REG_ESP,sp)
        uc.mem_write(sp,u32(STOP))
        uc.mem_write(dest,bytes([0xa5])*n*(1+high))
        uc.emu_start(entry,STOP,count=16000000)
        assert uc.reg_read(UC_X86_REG_EIP)==STOP
        expected=bytes(uc.mem_read(dest,n*(1+high)))
        paint(rawbuf,source,width,height,centre,high,heading,pitch,ground)
        actual=bytes(rawbuf)
        if expected!=actual:
            offset=next(i for i,(a,b) in enumerate(zip(expected,actual)) if a!=b)
            raise AssertionError((name,view,pitch,heading,offset//(1+high),expected[offset:offset+8].hex(),actual[offset:offset+8].hex()))
        cases.append(dict(pitch=pitch,heading=heading,sha256=hashlib.sha256(actual).hexdigest()))
    return dict(entry=hex(entry),pixels_per_case=n,cases=cases)


def visible_sky(root,previous,asset_path):
    asset=asset_path.read_bytes()
    result={}
    for edition,scale in [('START65L',1),('START65H',2)]:
        state=json.loads((root/edition/'backdrop.json').read_text())
        width,height=320*scale,200*scale
        original=root/'installed'/edition/'release/dos.png'
        source=subprocess.check_output(['ffmpeg','-v','error','-i',original,'-f','rawvideo','-pix_fmt','rgb24','-'])
        size=subprocess.check_output(['ffprobe','-v','error','-show_entries','stream=width,height',
                                      '-of','csv=p=0:s=x',original]).split(b'x')
        dos_width,dos_height=map(int,size)
        def frame(scope):
            data=(scope/edition/'release/metal.ppm').read_bytes().split(b'\n',3)[-1]
            assert len(data)==width*height*3
            return data
        current,old=frame(root/'installed'),frame(previous)
        visible=current_matches=previous_matches=0
        for y in range(height//2):
            row=abs(state['top'])//scale+y//scale
            # The low 65K DOS surface contains its 200 active rows at the top.
            dos_y=y if scale==1 else y*dos_height//height
            for x in range(width):
                offset=2*(row*512+state['column']//2+x//scale)
                texel=int.from_bytes(asset[offset:offset+2],'little')
                r,g,b=texel>>11,(texel>>5)&63,texel&31
                rgb=bytes([r<<3|r>>2,g<<2|g>>4,b<<3|b>>2])
                k=3*(dos_y*dos_width+x*dos_width//width)
                if rgb!=source[k:k+3]:
                    continue
                j=3*(y*width+x)
                visible+=1
                current_matches+=rgb==current[j:j+3]
                previous_matches+=rgb==old[j:j+3]
        result[edition]=dict(dos_backdrop_pixels=visible,previous_matches=previous_matches,installed_matches=current_matches)
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--scene',type=Path,help='directory with DOS camera captures and installed release frames')
    parser.add_argument('--previous',type=Path,help='previous release frames for the same replay')
    parser.add_argument('--source',type=Path,help='original MAP32/MAP30.BCK')
    opt=parser.parse_args()
    if any((opt.scene,opt.previous,opt.source)):
        if not all((opt.scene,opt.previous,opt.source)):
            parser.error('--scene, --previous and --source must be supplied together')
        mask=visible_sky(opt.scene,opt.previous,opt.source)
        assert all(r['installed_matches']>r['previous_matches'] for r in mask.values())
        (opt.scene/'installed/visible-sky.json').write_text(json.dumps(mask,indent=2)+'\n')
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/'paint.dylib'
        code='''#include "screamerrally/sr_draw_backdrop.h"
int sine(int angle){ return rally_turn_table[angle][0]; }
void paint(void *raw,const uint8_t *src,int w,int h,int centre,int high,int heading,int pitch,int ground){
  static os_pixel fb[640*400];
  rally_software_backdrop(fb,w,h,centre,src,high,heading,pitch,high?os_pixel565(ground):(os_pixel)ground);
  for(int i=0;i<w*h;i++){ if(high)((uint16_t *)raw)[i]=(uint16_t)fb[i]; else ((uint8_t *)raw)[i]=(uint8_t)fb[i]; }
}'''
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',path],input=code,text=True,check=True)
        native=ctypes.CDLL(str(path))
        native.paint.argtypes=[ctypes.c_void_p,ctypes.c_char_p]+[ctypes.c_int]*7
        results={n+'-'+view:compare(n,native.paint,native.sine,view) for n in ('rally','STARTH','START65L','START65H')
                 for view in ('solo','mirror','battle')}
    opt.output.parent.mkdir(exist_ok=True,parents=True)
    opt.output.write_text(json.dumps(results,indent=2)+'\n')
    print(sum(len(v['cases'])*v['pixels_per_case'] for v in results.values()),'original pixels compared')


if __name__=='__main__':
    main()
