"""Check keyboard, name confirmation and main-menu cues in the standalone stereo mix."""
import argparse
from array import array
import json
import os
from pathlib import Path
import subprocess
import tempfile
import wave

from rally_f0_page_routes import decode, profiles, read


def original(name):
    image=Path(profiles[name]['image']).read_bytes()
    pages=read('menu-slot-variants')[name]['page_pointer_correspondences']
    page=int(pages['0x30610']['entry'],16)
    ops=list(decode.disasm(image[page:page+2048],page))
    i=next(i for i,o in enumerate(ops) if o.op_str=='ecx, 0x5622')
    assert ops[i-1].op_str=='1' and ops[i+1].op_str=='edx, 7' and ops[i+2].op_str=='0'
    driver=ops[i+5].operands[0].imm
    moves=[]
    for j in range(i+6,len(ops)):
        if ops[j].mnemonic=='call' and ops[j].operands[0].imm==driver:
            frame=ops[j-6:j]
            assert [v.op_str for v in frame if v.mnemonic=='push']==['1','0']
            assert 'edx, 5' in [v.op_str for v in frame]
            assert 'ecx, ecx' in [v.op_str for v in frame]
            moves.append(hex(ops[j].address))
    assert len(moves)==2
    calls={}
    for role,record in pages.items():
        entry=int(record['entry'],16)
        calls[role]=[]
        # Arcade's availability guard can return before the main body.
        returns=2 if role=='0x36994' else 1
        for op in decode.disasm(image[entry:entry+0x8000],entry):
            if op.mnemonic=='call' and op.operands[0].imm==driver:
                calls[role].append(hex(op.address))
            if op.mnemonic=='ret':
                returns-=1
                if not returns:break
        assert returns==0
    counts=[3,1,0,0,9,9,1,3,7,6,3,4,0,3,0]
    assert [len(calls[k]) for k in sorted(calls)]==counts,(name,calls)
    return dict(confirm=hex(ops[i+5].address),directions=moves,sample_calls=calls)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('binary','data','assets','output'):
        parser.add_argument('--'+name,required=True,type=Path)
    args=parser.parse_args()
    report={'original':{n:original(n) for n in profiles if n!='s2'},'installed':{}}
    with tempfile.TemporaryDirectory() as d:
        for tag,res,col,gpu in [('256l','low','256','metal'),('256h','high','256','metal'),
                                ('65kl','low','65k','metal'),('65kh','high','65k','metal'),
                                ('metal','high','3dfx','metal'),('opengl','high','3dfx','opengl')]:
            report['installed'][tag]={}
            name=[0,0,0,1]
            routes=[
                ('keyboard','RUDLEaEbcERLE',[8]*3+[0]*3+[1,5,5,7]),
                ('arcade','abcEEEDUEDU',name+[7,2,4,4,3,0,0]),
                ('options','abcELEUDEEDDDDDDDE',name+[5,7,10,12,12]+[10]*7+[13]),
                ('league','abcEREDEEE',name+[5,7,6,13,6]),
                ('time-attack','abcERRERLE',name+[5,5,7,12,12,13]),
            ]
            for route,keys,cues in routes:
                home=Path(d)/(tag+route)
                home.mkdir()
                path=home/'main.wav'
                env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',OS_ONETHREAD='1',
                         OS_SFXVOL='1',OS_SFXLP='0',OS_CDVOL='0',OS_SNDWAV=str(path),
                         OS_RALLY_MENU_SCRIPT=('.'*68).join(keys)+'.'*70+'Q')
                flags=['-renderer','3dfx'] if col=='3dfx' else ['-colors',col]
                subprocess.run([args.binary.resolve(),'-game','3','-data',args.data.resolve(),'-home',home,
                                '-res',res,'-backend',gpu,*flags],env=env,capture_output=True,check=True)
                with wave.open(str(path),'rb') as wav:
                    assert wav.getframerate()==22050 and wav.getnchannels()==2
                    stereo=array('h',wav.readframes(wav.getnframes()))
                pcm=stereo[::2]
                assert pcm==stereo[1::2]
                offset=0
                samples=[]
                # Right at the edge, deletion on an empty name and a fourth
                # typed letter are silent. All audible samples are separated.
                for index in cues:
                    sample=index+1
                    stride=2 if index in (6,7,11) else 1
                    raw=(args.assets/'SOUND'/f'MENU{sample}.RAW').read_bytes()[::stride]
                    expected=[v-128 for v in raw for _ in range(2)]
                    nonzero=next(i for i,v in enumerate(expected) if v)
                    start=next((i for i in range(offset,len(pcm)) if pcm[i]),len(pcm))-nonzero
                    actual=pcm[start:start+len(expected)]
                    assert len(actual)==len(expected),(tag,route,index,samples)
                    # Both MENU.DTR rows use 0x7fff. The default profile master
                    # is 24575. The linked HMI mixer keeps IMUL's high word.
                    level=2*((0x7fff*24575)>>16)
                    error=max(abs(x-2*((y*256*level)>>16)) for x,y in zip(actual,expected))
                    assert error==0,(tag,route,sample,error,start,[r["sample"] for r in samples])
                    samples.append(dict(sample=sample-1,frequency=11025*stride,start=start,frames=len(actual),max_error=error))
                    offset=start+len(actual)
                assert not any(pcm[offset:])
                report['installed'][tag][route]=samples
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(len(report['original']),'editions;',sum(map(len,report['installed'].values())),'stereo menu runs')

if __name__=='__main__':
    main()
