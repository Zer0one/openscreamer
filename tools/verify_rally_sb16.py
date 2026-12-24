"""Align the production SDL effects mix with one isolated channel of the original SB16 DMA ring."""
import argparse
from array import array
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import wave

from verify_rally_spring_reach import link_probes

PROBE = '''
#include "common/sound.h"
#include <stdlib.h>
int main(int argc,char **argv){
    if(argc<5 || (argc-2)%3 || snd_init_rally(argv[1])<0 || !snd_open())return 1;
    snd_masters(24575/32767.f,1);
    for(int i=2;i<argc;i+=3){
        int id=snd_add(argv[i],1,-1,0,0);
        int voice=snd_play(id);
        if(voice<0)return 2;
        snd_volume(voice,atoi(argv[i+1])/32767.f);
        snd_pan(voice,(atoi(argv[i+2])-32768)/32768.f);
    }
    snd_render(4);
    snd_close();
    return 0;
}
'''


def match_ring(native, reference):
    # The DMA cursor can split a ring snapshot in two chronological runs.
    # Treat a stereo frame as four indivisible bytes throughout the alignment.
    offset=0
    runs=[]
    while offset<len(reference):
        length=min(64,len(reference)-offset)
        while length>=4:
            start=native.find(reference[offset:offset+length])
            while start>=0 and start%4:
                start=native.find(reference[offset:offset+length],start+1)
            if start>=0:
                break
            length-=4
        assert length>=4,(offset,runs)
        while start+length+4<=len(native) and reference[offset+length:offset+length+4]==native[start+length:start+length+4]:
            length+=4
        runs.append((offset//4,start//4,length//4))
        offset+=length
    assert len(runs)<=3,runs
    return runs


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('capture','assets','build','output'):
        parser.add_argument('--'+key,type=Path,required=True)
    args=parser.parse_args()
    driver=json.loads((args.capture/'driver.json').read_text())
    assert driver['enabled']==1 and driver['samples'] and driver['driver'][1:4]==[11025,2,16]
    bank=args.assets/'SOUND'
    digest=hashlib.sha256((bank/'M_PORSCH.RAW').read_bytes()).hexdigest()
    result=[]
    with tempfile.TemporaryDirectory() as work:
        root=Path(work)
        source=root/'solo.c'
        source.write_text('#define main standalone_main\n#include "main.c"\n#undef main\n'+PROBE)
        probe=link_probes(args.build.resolve(),root,{'main':source})
        for row in driver['calibration']:
            vol,pan=row['volume'],row['pan']
            assert row['sample_sha256']==digest
            wav=root/'solo.wav'
            env=dict(os.environ,OS_SNDWAV=str(wav),OS_SFXVOL='1',OS_SFXLP='0')
            subprocess.run([probe,bank.resolve(),'M_PORSCH',str(vol),str(pan)],env=env,check=True)
            with wave.open(str(wav)) as w:
                assert w.getframerate()==22050 and w.getnchannels()==2 and w.getsampwidth()==2
                stereo=w.readframes(w.getnframes())
            native=b''.join(stereo[i:i+4] for i in range(0,len(stereo),8))
            reference=(args.capture/row['file']).read_bytes()
            assert len(reference)==driver['driver'][17]
            result.append(dict(volume=vol,pan=pan,frames=len(reference)//4,
                               matched_runs=match_ring(native,reference),
                               dma_sha256=hashlib.sha256(reference).hexdigest()))
        ensemble=[]
        for case in driver.get('ensemble',[]):
            params=[]
            for row in case['voices']:
                name='voice'+str(row['handle'])
                (root/(name.upper()+'.RAW')).write_bytes(bytes([row['level']+128])*256)
                params.extend((name,str(row['volume']),str(row['pan'])))
            subprocess.run([probe,root,*params],env=env,check=True)
            with wave.open(str(wav)) as w:
                actual=w.readframes(2048)
            reference=(args.capture/case['file']).read_bytes()
            assert actual==b''.join(reference[i:i+4]*2 for i in range(0,len(reference),4)),case['file']
            ensemble.append(dict(file=case['file'],frames=len(reference)//4,
                                 voices=len(case['voices']),dma_sha256=hashlib.sha256(reference).hexdigest()))
    dma=array('h',(args.capture/'dma.s16').read_bytes())
    summary=dict(driver=driver['driver'][:6],master=driver['master'],sample=digest,cases=result,ensemble=ensemble,
                 unisolated_race_dma=dict(samples=len(dma),saturated=sum(x in (-32768,32767) for x in dma)))
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(summary,indent=2)+'\n')
    print(sum(r['frames'] for r in result),'exact DOS stereo frames')


if __name__=='__main__':
    main()
