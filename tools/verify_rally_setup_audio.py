"""Record menu PCM while editing a setup and compare against the muted control."""
import argparse
from array import array
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import wave


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'))
    p.add_argument('--data',type=Path,default=Path('build/assessment/series/rally-cd'))
    p.add_argument('--output',type=Path,default=Path('build/verification/rally-f2/setup-audio.json'))
    a=p.parse_args()
    report={}
    entry='abcEDDEEEDERRE'+'.'*50
    keys=entry+'E'+'.'*25+'RRRR'+'.'*20+'E'+'.'*25+'RRRRRRE'+'.'*20+'Q'
    with tempfile.TemporaryDirectory() as tmp:
        base=Path(tmp)
        for colour,res in [(c,r) for c in ('256','65k') for r in ('low','high')]+[('3dfx','high')]:
            for backend in (('metal','opengl') if colour=='3dfx' else ('metal',)):
                tag=f'{res}-{colour}-{backend}'
                for take in ('entry','muted','normal'):
                    mute=take=='muted'
                    home=base/(tag+take)
                    home.mkdir()
                    path=home/'setup.wav'
                    cmd=[a.binary.resolve(),'-home',home,'-data',a.data.resolve(),'-game','3','-res',res,'-backend',backend]
                    cmd+=['-renderer','3dfx'] if colour=='3dfx' else ['-colors',colour]
                    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1',
                             OS_RALLY_MENU_SCRIPT=entry+'Q' if take=='entry' else keys,OS_SNDWAV=str(path),OS_CDVOL='0',OS_SFXVOL='0' if mute else '1')
                    subprocess.run(cmd,env=env,text=True,capture_output=True,timeout=90,check=True)
                    with wave.open(str(path),'rb') as wav:
                        assert wav.getsampwidth()==2 and wav.getnchannels()==2
                        raw=wav.readframes(wav.getnframes())
                        step=round(wav.getframerate()*.02)
                    pcm=array('h',raw)
                    if take=='entry':
                        lead=len(pcm)//2
                        assert not any(pcm[-step*2:])
                        entry_pcm=raw
                        continue
                    # The final setup-page confirmation adds thirteen rendered
                    # ticks (4 * .02 per frame) before the garage resumes.
                    assert len(pcm)//2==lead+(len(keys)-len(entry)-1+13)*step
                    if mute:
                        assert not any(pcm)
                    else:
                        assert raw[:len(entry_pcm)]==entry_pcm
                        first=lead+next(i//2 for i,v in enumerate(pcm[lead*2:]) if v)
                        assert lead<=first<lead+step,(tag,first,step)
                        report[tag]=dict(stereo_frames=len(pcm)//2,first_frame=first,peak=max(map(abs,pcm)),
                                         sha256=hashlib.sha256(raw).hexdigest())
        assert len({r['sha256'] for r in report.values()})==1
    a.output.parent.mkdir(parents=True,exist_ok=True)
    a.output.write_text(json.dumps(report,indent=2)+'\n')
    print(report)


if __name__=='__main__':
    main()
