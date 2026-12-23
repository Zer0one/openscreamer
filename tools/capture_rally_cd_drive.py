"""Measure original CD detection with mixed-mode, data-only and non-CD drives."""
import json
from pathlib import Path
import tempfile

from capture_rally_attract_reference import arguments
from capture_rally_race_tables import sites
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture
from rally_f0_page_routes import decode, profiles


def addresses(exe):
    end,_=sites(exe)
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(exe,exe)
    image=Path(profiles[name]['image']).read_bytes()
    ops=list(decode.disasm(image[end:end+100],end))
    compare=next(i for i in ops if i.mnemonic=='cmp' and i.op_str=='eax, 3')
    finish=next(i for i in ops if i.address>compare.address and i.mnemonic=='jmp').operands[0].imm
    enable=next(i for i in ops if i.mnemonic=='mov' and i.op_str.endswith('], ecx'))
    return compare.address,finish,enable.address+2


def main():
    parser=arguments()
    group=parser.add_mutually_exclusive_group()
    group.add_argument('--data-drive',type=Path,help='Mount disc files as a DOS hard drive with no MSCDEX')
    group.add_argument('--music',type=Path,help='Use the nine extracted disc tracks')
    parser.add_argument('--not-ready',type=int,choices=(1,2,3),default=0,
                        help='Return MSCDEX status 2 for the first N ready queries')
    parser.add_argument('--clear-range',action='store_true',help='Start the retry check without a cached TOC')
    args=parser.parse_args()
    if args.not_ready and not args.music:parser.error('--not-ready needs mixed-mode media')
    args.fresh_profile=False
    args.pro_track=None
    args.cycles=1600
    check,finish,operand=addresses(args.exe)
    def observe(out,tmp,base,cmd,arm,wait,read_bytes,word,key):
        before=[]
        if args.not_ready:
            name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
            image=Path(profiles[name]['image']).read_bytes()
            # The original loop calls the driver, checks AL and counts down ECX.
            start=next(decode.disasm(image[check-5:check],check-5)).operands[0].imm
            ops=list(decode.disasm(image[start:start+600],start))
            retry,=[i.address for i in ops if i.mnemonic=='cmp' and i.op_str=='al, 2']
            for attempt in range(args.not_ready):
                arm(retry)
                wait([retry],60)
                state=word(base+operand)
                if args.clear_range and attempt==0:
                    cmd(f'EXEC SMP {state+10:x} d:0')
                    cmd(f'EXEC SMP {state+14:x} d:0')
                before.append(dict(first=word(state+10),last=word(state+14),tray=word(state+4)))
                assert int(cmd('EXEC EV ECX').strip().splitlines()[-1],16)==3-attempt
                cmd('EXEC SR AL 02')
                assert int(cmd('EXEC EV AL').strip().splitlines()[-1],16)==2
        arm(check)
        wait([check],60)
        status=int(cmd('EXEC EV EAX').strip().splitlines()[-1],16)
        enabled=word(base+operand)
        arm(finish)
        wait([finish])
        report=dict(status=status,enabled=word(enabled),tray=word(enabled+4),
                    first=word(enabled+10),last=word(enabled+14))
        if before:report['before_ready']=before
        (out/'drive.json').write_text(json.dumps(report,indent=2)+'\n')
        print(args.exe,report,flush=True)
    demo,name,main,active,_,_,reader=SITES[args.exe]
    with tempfile.TemporaryDirectory() as tmp:
        if args.music:
            cue=Path(tmp)/'RALLY.CUE'
            toc=[f'FILE "{args.cd.resolve()}" BINARY',' TRACK 01 MODE1/2048',' INDEX 01 00:00:00']
            for i in range(2,11):
                path=(args.music/f'track_{i:02}.mp3').resolve()
                assert path.is_file()
                toc.extend([f'FILE "{path}" MP3',f' TRACK {i:02} AUDIO',' INDEX 01 00:00:00'])
            cue.write_text('\n'.join(toc)+'\n')
            args.cd=cue
        capture(args,attract_probe=observe,menu_sites=(demo,name,main,active,reader+0x52))


if __name__=='__main__':
    main()
