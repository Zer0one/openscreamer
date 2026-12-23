"""Capture the original mirror off/on/off in a read-only, isolated DOSBox-X race."""
import json
from pathlib import Path
import time

from capture_rally_attract_reference import arguments, original_session
from rally_f0_page_routes import profiles

parser=arguments()
parser.add_argument('--clip-limits',action='store_true',help='read the active lower clipping plane in both race views')
args=parser.parse_args()
game={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe)
if game is None:parser.error('Use STARTL or STRT3FX for the pinned keyboard and race addresses.')
glide=game=='rally-3dfx'
race=0x34af4 if glide else 0x23b50
image=Path(profiles[game]['image']).read_bytes()
signature_at=0x45fc8 if glide else 0x2fb4f
signature=image[signature_at:signature_at+(16 if glide else 14)]
with original_session(args) as (cmd,tmp):
    def read(at,n):
        assert '0 inaccessible' in cmd(f'EXEC REFREAD {at:x} {n:x} DATA.BIN')
        return (tmp/'DATA.BIN').read_bytes()
    def key(key):
        cmd('EXEC REFKEY '+key+' 1');time.sleep(.16);cmd('EXEC REFKEY '+key+' 0');time.sleep(.30)
    base=None
    for _ in range(40):
        time.sleep(.4)
        if '\n160 ' not in cmd('EXEC EV CS EIP'):continue
        cmd('BREAK');data=read(0x100000,0x280000)
        for start in range(0,0x200000,4096):
            if data[start+signature_at:start+signature_at+len(signature)]==signature:base=0x100000+start;break
        cmd('EXEC RUN')
        if base:break
    if base is None:raise RuntimeError('Original image not loaded')
    # The attract uses the same race dispatcher. Enter the single-player menus
    # before arming the race breakpoint, then wait for a non-attract call.
    time.sleep(2)
    key('ESC');time.sleep(1);key('ENTER');time.sleep(.7)
    from rally_f0_page_routes import decode
    def live_operand(op):
        return int.from_bytes(read(base+op.address+op.disp_offset,4),'little')
    ops=list(decode.disasm(image[race:race+1050],race))
    mode=live_operand(next(i for i in ops if i.mnemonic=='test'))
    mirror=live_operand(next(i for i in ops if i.mnemonic=='cmp' and i.op_str.startswith('dword ptr [0x')))
    scan_bytes=(0x110034 if glide else 0x100034).to_bytes(4,'little')
    keyboard_ref=image.index(b'\x80\x3d'+scan_bytes+b'\x00')+2
    held=int.from_bytes(read(base+keyboard_ref,4),'little')
    pc=base+race
    cmd('BREAK');cmd(f'EXEC BP 160:{pc:x}');cmd('EXEC RUN')
    for _ in range(36):
        time.sleep(.25)
        if f'\n160 {pc:x}\n' in cmd('EXEC EV CS EIP'):
            if int.from_bytes(read(mode,4),'little')&0x80:
                cmd('EXEC BPDEL *');cmd('EXEC RUN');key('ESC');time.sleep(.8)
                cmd('BREAK');cmd(f'EXEC BP 160:{pc:x}');cmd('EXEC RUN')
            else:break
        key('ENTER')
    else:raise RuntimeError('Single-player race was not reached')
    records={}
    def step(target=pc):
        cmd('EXEC RUN')
        deadline=time.monotonic()+9
        while time.monotonic()<deadline:
            if f'\n160 {target:x}\n' in cmd('EXEC EV CS EIP'):return
            time.sleep(.06)
        raise RuntimeError(('race dispatch timeout',cmd('EXEC EV CS EIP')))
    def capture(label,expected):
        for _ in range(6):
            step()
            status=int.from_bytes(read(mirror,4),'little')
            if status!=expected:continue
            before=set(args.output.glob('*.png'))
            cmd('EXEC REFSCREEN')
            step();step()
            found=set(args.output.glob('*.png'))-before
            if found:
                records[label]=dict(selected=status,frame=max(found).name)
                return
        raise RuntimeError((label,status))
    selector=base+keyboard_ref-2
    def switch_at_keyboard(down):
        cmd('EXEC BPDEL *');cmd(f'EXEC BP 160:{selector:x}');step(selector)
        cmd(f'EXEC SM 168:{held:x} {down:02x}')
        assert read(held,1)==bytes([down]),(hex(held),read(held,1))
        cmd('EXEC BPDEL *');cmd(f'EXEC BP 160:{pc:x}');step()
    # Wait through the opening fade and countdown so that the original
    # input poll and the visible race are both active before the baseline.
    cmd('EXEC BPDEL *');cmd('EXEC RUN');time.sleep(4)
    cmd('BREAK');cmd(f'EXEC BP 160:{pc:x}');step()
    assert int.from_bytes(read(mode,4),'little')&0x4f
    capture('off',0)
    for label,expected in [('on',1),('off-again',0)]:
        switch_at_keyboard(1)
        capture(label,expected)
        if expected and args.clip_limits:
            from capture_rally_object_order import sites
            sort=base+sites(image)[2]
            clip=0xdf49d if glide else 0xd5790+(0xdf49d-0xded50)
            op=next(decode.disasm(image[clip:clip+10],clip))
            assert op.mnemonic=='mov' and op.op_str.startswith('ebx, dword ptr')
            lower=live_operand(op)
            cmd('EXEC BPDEL *');cmd(f'EXEC BP 160:{sort:x}')
            limits=[]
            for _ in range(6):
                step(sort)
                limits.append(int.from_bytes(read(lower,4),'little',signed=True))
            records['clip_limits']=limits
            cmd('EXEC BPDEL *');cmd(f'EXEC BP 160:{pc:x}');step()
        switch_at_keyboard(0)
    (args.output/'reference.json').write_text(json.dumps(records,indent=2)+'\n')
    print(records,flush=True)
