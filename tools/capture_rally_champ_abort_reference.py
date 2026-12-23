"""Trace League 2 abandonment and CHOICE.DAT round persistence in Italian STARTL."""
import json
import re
import time
from capture_rally_attract_reference import arguments,original_session


def main():
    a=arguments().parse_args()
    if a.exe!='STARTL':
        raise ValueError('This DOSBox-X capture is pinned to Italian STARTL.')

    with original_session(a,writable=True) as (cmd,tmp):
        def read(addr,size):
            ans=cmd(f'EXEC REFREAD {addr:x} {size:x} CHAMP.BIN')
            assert '0 inaccessible' in ans,ans
            return (tmp/'CHAMP.BIN').read_bytes()
        def u(addr):
            return int.from_bytes(read(addr,4),'little')
        def key(k):
            cmd(f'EXEC REFKEY {k} 1')
            time.sleep(.17)
            cmd(f'EXEC REFKEY {k} 0')
            time.sleep(.26)
        def reg(*args):
            reply=cmd('EXEC EV '+' '.join(args))
            matches=re.findall(r'(?mi)^([0-9a-f]+(?: [0-9a-f]+)*)\s*$',reply)
            return tuple(int(v,16) for v in matches[-1].split()) if matches else ()
        def here(pc):
            return reg('CS','EIP')==(0x160,base+pc)
        def arm(*pcs):
            cmd('EXEC BPDEL *')
            for pc in pcs:
                cmd(f'EXEC BP 160:{base+pc:x}')
            cmd('EXEC RUN')
        def await_any(pcs,seconds=30):
            stop=time.monotonic()+seconds
            while time.monotonic()<stop:
                if (r:=reg('CS','EIP')) and len(r)==2 and r[0]==0x160 and r[1]-base in pcs:
                    return r[1]-base
                time.sleep(.09)
            cmd('EXEC REFSCREEN')
            raise RuntimeError((tuple(hex(pc) for pc in pcs),reg('CS','EIP')))
        def visit(pc,keys=()):
            arm(pc)
            for k in keys:
                key(k)
            await_any([pc])
            print('at',hex(pc),flush=True)
        def wait_keys(pc):
            arm(pc)
            for _ in range(48):
                if here(pc):
                    return
                key('ENTER')
            cmd('EXEC REFSCREEN')
            raise RuntimeError((hex(pc),reg('CS','EIP')))
        base=None
        end=time.monotonic()+20
        while base is None:
            assert time.monotonic()<end
            time.sleep(.18)
            if reg('CS','EIP')[:1]!=(0x160,):
                continue
            cmd('BREAK')
            image=read(0x100000,0x280000)
            at=0x2fb4f
            signature=bytes.fromhex('5789c8c1e902f2a58ac880e103f2a4')
            bases=[0x100000+i for i in range(0,0x200000,4096) if image[i+at:i+at+len(signature)]==signature]
            if bases:base,=bases
            else:cmd('EXEC RUN')
        active=u(base+0x30a3e)
        unlock=u(base+0x383ba)
        selected=u(base+0x38650)
        quota=u(base+0x38664)
        round_addr=u(base+0x2b950)
        weather=u(base+0x2ba44)
        assert len({active,unlock,selected,quota,round_addr,weather})==6
        def sample(label):
            row=dict(label=label,league=u(selected),round=u(round_addr),quota=u(quota),weather=u(weather))
            print(row,flush=True)
            return row
        arm(0x2f6ec,0x35180)
        for _ in range(18):
            if here(0x2f6ec) or here(0x35180):break
            key('ESC')
        arrived=await_any([0x2f6ec,0x35180],8)
        if arrived==0x2f6ec:
            arm(0x35180)
            time.sleep(.65)
            for _ in range(10):
                if here(0x35180):break
                key('ESC')
            await_any([0x35180],8)
        arm()
        time.sleep(.52)
        cmd('BREAK')
        visit(0x30610,['ENTER'])
        arm()
        time.sleep(1.25)
        for _ in range(7):
            if u(active)==1:
                break
            key('RIGHT')
        assert u(active)==1,u(active)
        cmd('BREAK')
        visit(0x382d8,['ENTER'])
        response=cmd(f'EXEC SMP {unlock:x} d:3')
        assert u(unlock)==3,response
        arm()
        time.sleep(1.25)
        key('DOWN')
        if u(selected)==0:
            key('RIGHT')
        assert u(selected)==1,u(selected)
        cmd('BREAK')
        wait_keys(0x33f4c)
        results=[sample('league preview')]
        # Pin the ordinary one-round seed in the isolated guest so League 2
        # consumes its single adverse-weather race on the first start.
        race_seed=u(base+0x2b9bf)
        cmd(f'EXEC SMP {race_seed:x} d:1')
        assert u(race_seed)==1
        wait_keys(0x2ba81)
        results.append(sample('weather selected'))
        visit(0x25518)
        arm(0x3d838)
        time.sleep(4)
        for _ in range(9):
            if here(0x3d838):
                break
            key('ESC')
            time.sleep(.45)
        await_any([0x3d838],5)
        print('at pause',flush=True)
        arm(0x3db3b)
        time.sleep(.35)
        cmd('EXEC REFSCREEN')
        key('UP')
        key('ENTER')
        await_any([0x3db3b])
        ret,=reg('EAX')
        print('pause returns',ret,flush=True)
        assert ret==3,ret
        visit(0x30113)
        results.append(sample('race returned'))
        flags=u(base+0x3013c)
        results[-1]['dispatch_mode']=u(flags)
        results[-1]['race_flags']=u(u(base+0x25727))
        print('race exit flags',results[-1],flush=True)
        branches=[0x3019d,0x30151,0x30207,0x30219,0x300e1,0x38a44]
        arm(*branches)
        dispatch=await_any(branches)
        results.append(sample('dispatch '+hex(dispatch)))
        assert dispatch==0x3019d
        for address in (0x301f9, 0x30258, 0x3029f, 0x302a4):
            visit(address)
            results.append(sample('trace '+hex(address)))
            if address==0x301f9:
                results[-1]['next_round'],=reg('ESI')
            results[-1]['unlock']=u(unlock)
            results[-1]['selected_physical']=hex(selected)
            results[-1]['round_physical']=hex(round_addr)
        [choice]=[file for file in (tmp/'writes').rglob('*.DAT') if file.name.upper()=='CHOICE.DAT']
        assert choice.stat().st_size==34048,(choice,choice.stat().st_size)
        results[-1]['writable_overlay_profile_bytes']=choice.stat().st_size
        (a.output/'after-race.json').write_text(json.dumps(results,indent=2)+'\n')
        arm(0x382d8,0x33f4c,0x30610,0x314f8,0x38a44,0x2ba81)
        end=await_any([0x382d8,0x33f4c,0x30610,0x314f8,0x38a44,0x2ba81])
        results.append(sample('next page '+hex(end)))
        assert results[-1]==dict(label='next page 0x38a44',league=1,round=1,quota=0,weather=1)
        if end==0x38a44:
            arm(0x3905b,0x391fe,0x390d5,0x382d8,0x33f4c,0x30610,0x314f8)
            time.sleep(1)
            cmd('EXEC REFSCREEN')
            choices=[0x3905b,0x391fe,0x390d5,0x382d8,0x33f4c,0x30610,0x314f8]
            for _ in range(12):
                if any(here(pc) for pc in choices):break
                key('ENTER')
            next_stage=await_any(choices,3)
            results.append(sample('enter on report '+hex(next_stage)))
        (a.output/'results.json').write_text(json.dumps(results,indent=2)+'\n')


if __name__=='__main__':
    main()
