"""Read the six original DTR destinations just after the last startup load."""
import hashlib
import json
from pathlib import Path

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture
from rally_f0_page_routes import decode, profiles, read

WORDS = {'CAR_PARAMS': 20*22, 'CRUSCOTTI': 8*22, 'SKILLS': 21,
         'CD_TRACKS': 7, 'DAMAGES': 3, 'DISTANCER': 3}


def sites(exe):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(exe,exe)
    image=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    row,=[r for r in read(name+'-census') if any(s['text']=='CRUSCOTTI' for s in r['original_strings'])]
    start=int(row['entry'],16)
    ops=list(decode.disasm(image[start:start+640],start))
    result={}
    for i,op in enumerate(ops):
        if op.mnemonic!='call' or i<4:continue
        regs={k.op_str.split(',')[0]:k for k in ops[i-6:i] if k.mnemonic=='mov' and k.op_str.startswith(('ecx, 0x','ebx, 0x'))}
        if regs.keys()!={'ecx','ebx'}:continue
        label=regs['ebx'].operands[1].imm
        if label>=len(image):continue
        section=image[label:label+20].split(b'\0')[0].decode('ascii',errors='replace')
        if section not in WORDS:continue
        result[section]=regs['ecx'].address+1
        if section=='DISTANCER':end=op.address+op.size;break
    assert list(result)==list(WORDS),(exe,result)
    return end,result


def main():
    args=arguments().parse_args()
    args.fresh_profile=False
    args.pro_track=None
    # Leave enough time to attach before the one-time table loader returns.
    args.cycles=1600
    stop,operands=sites(args.exe)
    def observe(out,tmp,base,cmd,arm,wait,read_bytes,word,key):
        arm(stop)
        wait([stop],55)
        tables={name:read_bytes(word(base+at),4*WORDS[name]).hex() for name,at in operands.items()}
        (out/'tables.json').write_text(json.dumps(dict(executable=args.exe,stop=hex(stop),tables=tables),indent=2)+'\n')
        print(args.exe,hex(stop),{k:len(v)//8 for k,v in tables.items()})
    demo,name,main,active,_,_,reader=SITES[args.exe]
    capture(args,attract_probe=observe,menu_sites=(demo,name,main,active,reader+0x52))


if __name__=='__main__':
    main()
