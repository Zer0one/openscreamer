"""Observe resolved menu archives and VGA display mode at original DOS page boundaries."""
import json
import re
import time
from pathlib import Path

from capture_rally_attract_reference import arguments, original_session
from rally_f0_page_routes import profiles, directory, decode

def main():
    args=arguments().parse_args()
    n={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[n]['image']).read_bytes()
    # These polling sites are also used by the two-player reference route.
    routes={'rally':(0x2f6ec,0x35180,0x30610,0x36994,0x35e45,0x39650),
            'rally-3dfx':(0x40946,0x463e8,0x418a0,0x47c10,0x4709e,0x4a918)}
    if n not in routes:
        raise ValueError('Live polling sites are identified for STARTL and STRT3FX')
    demo,name,main_menu,circuit,cars,loader=routes[n]
    census=json.loads((directory/(n+'-census.json')).read_text())
    owner=next(f for f in census if int(f['entry'],16)==loader)
    strings={int(s['address'],16):s['text'] for s in owner['original_strings'] if '\\gfx\\' in s['text']}
    calls={}
    for r in owner['body_ranges']:
        a,b=int(r['start'],16),int(r['end'],16)
        ins=list(decode.disasm(image[a:b+1],a))
        for j,i in enumerate(ins):
            if i.mnemonic=='push' and i.op_str.startswith('0x') and int(i.op_str,16) in strings:
                dest=next(op for op in ins[j+1:] if op.mnemonic=='call')
                calls[dest.address+dest.size]=strings[int(i.op_str,16)]
    assert len(calls)>=8
    trace=[]
    with original_session(args) as (cmd,tmp):
        def read(at,sz):
            assert '0 inaccessible' in cmd(f'EXEC REFREAD {at:x} {sz:x} DATA.BIN')
            return (tmp/'DATA.BIN').read_bytes()
        def regs(expr):
            answer=cmd('EXEC EV '+expr)
            rows=[r for r in answer.splitlines() if re.fullmatch(r'[0-9a-fA-F]+(?: [0-9a-fA-F]+)*',r.strip())]
            return [int(x,16) for x in rows[-1].split()] if rows else [-1]*len(expr.split())
        signature_at=0x2fb4f if n=='rally' else 0x45fc8
        signature=image[signature_at:signature_at+(14 if n=='rally' else 16)]
        base=None
        for _ in range(65):
            time.sleep(.4)
            if regs('CS EIP')[0]!=0x160:continue
            cmd('BREAK')
            ram=read(0x100000,0x280000)
            base=next((0x100000+p for p in range(0,0x200000,4096)
                       if ram[p+signature_at:p+signature_at+len(signature)]==signature),None)
            if base:break
            cmd('EXEC RUN')
        if base is None:raise RuntimeError('DOS image not found')
        def arm(sites):
            cmd('EXEC BPDEL *')
            for pc in sites:cmd(f'EXEC BP 160:{base+pc:x}')
        def visit(label,goal,press=None,read_path=False):
            arm([goal]);cmd('EXEC RUN')
            if press:cmd('EXEC REFKEY '+press+' 1')
            repeat=time.monotonic()+1.5
            end=time.monotonic()+35
            while regs('CS EIP') != [0x160,base+goal]:
                if time.monotonic()>=end:raise TimeoutError((label,hex(goal)))
                if press and time.monotonic()>=repeat:
                    cmd('EXEC REFKEY '+press+' 0');time.sleep(.25)
                    cmd('EXEC REFKEY '+press+' 1');repeat=time.monotonic()+1.5
                time.sleep(.08)
            if press:cmd('EXEC REFKEY '+press+' 0')
            mode=re.search(r'mode=(\w+)',cmd('EXEC VGA MODE')).group(1)
            stage=dict(stage=label,original_pc=hex(goal),mode=mode)
            if read_path:
                sp,=regs('ESP')
                ptr=int.from_bytes(read(sp,4),'little')
                stage.update(format=calls[goal],archive=read(ptr,128).split(b'\0',1)[0].decode('ascii'))
            trace.append(stage);print(stage,flush=True)
            (args.output/'colour.json').write_text(json.dumps(trace,indent=2)+'\n')
        def frame():
            cmd('EXEC BPDEL *');cmd('EXEC RUN');time.sleep(.65)
            cmd('EXEC REFSCREEN');time.sleep(.2);cmd('BREAK')
        logos=sorted(pc for pc,fmt in calls.items() if 'logo%' in fmt)
        visit('demo',demo)
        frame()
        visit('name-letters-archive',logos[-1],'ESC',True)
        visit('name',name)
        frame()
        visit('main',main_menu,'ENTER')
        def ready_site(page):
            # The page's repeated 0x302e0 input handler follows its frame clock.
            for i in decode.disasm(image[page:page+0x600],page):
                if i.mnemonic=='call' and i.op_str==hex(input_poll):return i.address
            raise ValueError(f'No input polling site on page {page:#x}')
        input_poll=0x302e0 if n=='rally' else 0x41570
        visit('main-ready',ready_site(main_menu))
        # Release the previous key before the polling loop consumes the next one.
        cmd('EXEC BPDEL *');cmd('EXEC RUN');time.sleep(.6);cmd('BREAK')
        visit('arcade-circuit',circuit,'ENTER')
        visit('arcade-circuit-ready',ready_site(circuit))
        cmd('EXEC BPDEL *');cmd('EXEC RUN');time.sleep(.6);cmd('BREAK')
        visit('car',cars,'ENTER')
        frame()

if __name__=='__main__':
    main()
