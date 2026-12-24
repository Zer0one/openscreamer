"""Count actual suspension coefficient reads in seven races, verifying the final state against the installed app."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile


def instrument(build, tmp):
    source=Path('port/src/screamerrally/sr_sim_car.c').read_text()
    lookup='w->length=(float)(((double)w->length-w->rest)*in->easing[in->spring_rate[i]]+w->rest);'
    assert source.count(lookup)==1
    # Count only actual reads by compressed wheels. Compile and link the same
    # target options and every other object from the normal CMake build.
    probe=tmp/'spring.c'
    probe.write_text('''#include <stdio.h>
#include <stdlib.h>
static unsigned long hits[50][200];
extern int rally_easing_row(float);
__attribute__((destructor)) static void emit_reads(void) {
    FILE *out=fopen(getenv("RALLY_SPRING_COUNTS"),"w");
    if (!out) abort();
    for (int r=0;r<50;++r) for(int i=0;i<200;++i)
        if(hits[r][i]) fprintf(out,"%d,%d,%lu\\n",r,i,hits[r][i]);
    if(fclose(out)) abort();
}
''' + source.replace(lookup,'hits[rally_easing_row(in->step)][in->spring_rate[i]]++;\n                '+lookup))
    return link_probe(build,tmp,'screamerrally/sr_sim_car',probe)


def source_copy(folder):
    """All of port/src in folder: a header changed there is found before the original."""
    shutil.copytree('port/src',folder,dirs_exist_ok=True)


def link_probe(build,tmp,module,probe):
    return link_probes(build,tmp,{module:probe})


def link_probes(build,tmp,probes):
    target=build/'CMakeFiles/openscreamer.dir'
    flags=(target/'flags.make').read_text()
    def option(name):
        return shlex.split(re.search(r'^'+name+r' = (.*)$',flags,re.M)[1])
    link=shlex.split((target/'link.txt').read_text())
    for name,source in probes.items():
        obj=f'CMakeFiles/openscreamer.dir/src/{name}.c.o'
        settings=re.search(r'^# Custom options: '+re.escape(obj)+r'_OPTIONS = (.*)$',flags,re.M)
        extra=settings[1].split(';') if settings else []
        built=tmp/(name.replace('/','-')+'-measured.o')
        subprocess.run([link[0],'-I'+str(tmp),*option('C_DEFINES'),*option('C_INCLUDES'),*option('C_FLAGS'),*extra,
                        '-I'+str(Path('port/src').resolve()),'-c',source,'-o',built],cwd=build,check=True)
        assert link.count(obj)==1
        link[link.index(obj)]=str(built)
    link[link.index('-o')+1]=str(tmp/'measured')
    subprocess.run(link,cwd=build,check=True)
    return tmp/'measured'


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('build','binary','data','output'):
        p.add_argument('--'+key,type=Path,required=True)
    args=p.parse_args()
    rows=[]
    with tempfile.TemporaryDirectory() as d:
        tmp=Path(d)
        measured=instrument(args.build.resolve(),tmp)
        for track in range(1,8):
            counts=tmp/'reads.csv'
            states=[]
            for binary in [args.binary.resolve(),measured]:
                with tempfile.TemporaryDirectory() as folder:
                    home=Path(folder)
                    state=home/'final.bin'
                    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                             OS_RALLY_RACE='1',OS_RALLY_ENTRANTS='6',OS_RALLY_RUN='13500',OS_RALLY_LAPS='3',
                             OS_RALLY_UNTIL_FINISH='1',OS_CAR='4',OS_COND='0',OS_DIFF='0',
                             RALLY_SPRING_COUNTS=str(counts),OS_RALLY_STATE=str(state))
                    run=subprocess.run([binary,'-game','3','-home',home,'-data',args.data.resolve(),'-colors','65k',
                                        '-res','high',f'build/dec/MAP{track}',str(track),'--shot',home/'pic.ppm','10','850','0'],
                                       env=env,capture_output=True,text=True,timeout=160)
                    assert run.returncode==0,run.stderr[-600:]
                    entrants=re.findall(r'^Rally entrant (\d+): lap=(-?\d+) finished=(\d+)',run.stdout,re.M)
                    assert [int(i) for i,_,_ in entrants]==list(range(6))
                    finishers=[int(i) for i,lap,flags in entrants if lap=='3' and int(flags)&1]
                    states.append(hashlib.sha256(state.read_bytes()).hexdigest())
            assert states[0]==states[1],(track,states)
            with counts.open() as f:
                records=[list(map(int,line)) for line in csv.reader(f)]
            rows.append(dict(track=track,state_sha256=states[0],finishers=finishers,reads=records))
            print(track,sum(n for r,i,n in records),[(i,n) for r,i,n in records if r==49 and i>=100],flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(dict(installed_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(),tracks=rows),indent=2)+'\n')


if __name__=='__main__':
    main()
