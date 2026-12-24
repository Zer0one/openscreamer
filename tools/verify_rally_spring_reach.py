"""Count actual suspension coefficient reads in seven races, verifying the final state against the installed app."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from source_tree import KEPT, SourceTree


def instrument(build, tmp):
    tree=SourceTree(tmp)
    lookup='w->length=(float)(((double)w->length-w->rest)*in->easing[in->spring_rate[i]]+w->rest);'
    # Count only actual reads by compressed wheels. Compile and link the same
    # target options and every other object from the normal CMake build.
    tree.prepend(lookup,KEPT+'''#include <stdio.h>
#include <stdlib.h>
KEPT static unsigned long hits[50][200];
extern int sr_easing_row(float);
__attribute__((destructor)) static void emit_reads(void) {
    FILE *out=fopen(getenv("RALLY_SPRING_COUNTS"),"w");
    if (!out) abort();
    for (int r=0;r<50;++r) for(int i=0;i<200;++i)
        if(hits[r][i]) fprintf(out,"%d,%d,%lu\\n",r,i,hits[r][i]);
    if(fclose(out)) abort();
}
''')
    tree.before(lookup,'hits[sr_easing_row(in->step)][in->spring_rate[i]]++;\n                ')
    return tree.link(build)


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
            assert records,(track,'no read was counted')
            rows.append(dict(track=track,state_sha256=states[0],finishers=finishers,reads=records))
            print(track,sum(n for r,i,n in records),[(i,n) for r,i,n in records if r==49 and i>=100],flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(dict(installed_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(),tracks=rows),indent=2)+'\n')


if __name__=='__main__':
    main()
