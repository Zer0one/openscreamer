"""Compare the six loaded race tables in real native races with DOSBox-X."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

from capture_rally_race_tables import WORDS
from verify_rally_cd_player import PROFILES
from verify_rally_spring_reach import link_probe


def instrument(build,root):
    source=Path('port/src/main.c').read_text()
    marker='        if(argc<2 && !getenv("OS_NOMENU")'
    assert source.count(marker)==1
    dump='''
        FILE *test_tables=os_fopen(getenv("RALLY_TEST_TABLES"),"wb");
        if(!test_tables)abort();
        fwrite(rally_tables.cars,1,sizeof rally_tables.cars,test_tables);
        fwrite(rally_tables.dashboards,1,sizeof rally_tables.dashboards,test_tables);
        fwrite(rally_tables.competition.skills,1,sizeof rally_tables.competition.skills,test_tables);
        fwrite(rally_tables.cd_tracks,1,sizeof rally_tables.cd_tracks,test_tables);
        fwrite(rally_tables.damage,1,sizeof rally_tables.damage,test_tables);
        fwrite(&rally_tables.competition.spacing_km,sizeof(float),1,test_tables);
        fwrite(&rally_tables.competition.spacing_strength,sizeof(float),1,test_tables);
        fwrite(&rally_tables.competition.overtake_seconds,sizeof(float),1,test_tables);
        if(fclose(test_tables))abort();
'''
    (root/'main.c').write_text(source.replace(marker,dump+marker))
    return link_probe(build.resolve(),root,'main',root/'main.c')


def verify(args,root):
    measured=instrument(args.build,root)
    results={}
    for res,colors,backend in PROFILES:
        exe='STRT3FX' if colors=='3dfx' else ('START65' if colors=='65k' else 'START')+('H' if res=='high' else 'L')
        tables=json.loads((args.original/exe/'tables.json').read_text())['tables']
        expected=b''.join(bytes.fromhex(tables[name]) for name in WORDS)
        assert len(expected)==4*sum(WORDS.values())
        name=f'{res}-{colors}-{backend}'
        images=[]
        for tag,binary in [('probe',measured),('release',args.binary.resolve())]:
            home=root/(name+'-'+tag)
            home.mkdir()
            image=home/'frame.ppm'
            dump=home/'tables.bin'
            env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
                     OS_NOINTRO='1',OS_ONETHREAD='1',OS_RALLY_MENU_SCRIPT='abcEEDDEEEDEQ',
                     OS_RALLY_FRAMES='10',OS_RALLY_RACE_CAPTURE=str(image),OS_MUSICLOG='1',
                     RALLY_TEST_TABLES=str(dump))
            opts=['-renderer','3dfx'] if colors=='3dfx' else ['-colors',colors]
            p=subprocess.run([binary,'-game','3','-data',args.data.resolve(),'-home',home,
                              '-res',res,'-backend',backend,*opts],env=env,capture_output=True,timeout=60)
            assert p.returncode==0 and image.is_file(),(name,p.stdout[-900:],p.stderr[-900:])
            assert b'Rally driving: track=5 ' in p.stdout and b'Rally CD: track=2 playing=1' in p.stdout
            if tag=='probe':assert dump.read_bytes()==expected,name
            images.append(hashlib.sha256(image.read_bytes()).hexdigest())
        assert images[0]==images[1]
        results[name]=dict(original=exe,dwords=len(expected)//4,
                           data_sha256=hashlib.sha256(expected).hexdigest(),frame_sha256=images[0])
    return results


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('build','binary','data','original','output'):
        p.add_argument('--'+key,type=Path,required=True)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        report=verify(args,Path(tmp))
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print({name:r['dwords'] for name,r in report.items()})
