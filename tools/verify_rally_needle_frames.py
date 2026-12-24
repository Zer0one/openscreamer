"""Replay captured DOS dashboard draws into the production framebuffer with identical RPM inputs."""
import argparse
from array import array
import json
from pathlib import Path
import subprocess
import tempfile

from source_tree import SourceTree


def measured(build,tmp):
    tree=SourceTree(tmp)
    # The unmodified dashboard routines write the same framebuffer as the
    # production race. Only the harness owns timing and original input pixels.
    shim=r'''
#undef main
int main(int argc,char **argv)
{
    if(argc!=12)return 2;
    FB_W=atoi(argv[1]);FB_H=atoi(argv[2]);g_s=FB_W/320;g_yd=1;g_oy=0;
    int x0=atoi(argv[3]),y0=atoi(argv[4]),x1=atoi(argv[5]),y1=atoi(argv[6]);
    int bytes=atoi(argv[7]),backend=atoi(argv[8]);
    float angle=strtof(argv[9],NULL);
    fb=calloc((size_t)FB_W*FB_H,sizeof *fb);
    FILE *src=fopen(argv[10],"rb"),*dst=fopen(argv[11],"wb");
    if(!fb || !src || !dst)return 3;
    for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
        uint16_t value=0;if(fread(&value,bytes,1,src)!=1)return 4;
        fb[y*FB_W+x]=bytes==1?value:os_pixel565(value);
    }
    int points[4][2];
    rally_needle_points(points,g_s,168,angle);
    if(backend){
        char err[512];
        g_rally_dial_gpu=os_3dfx_open_backend(backend,128,152,err,sizeof err);
        if(!g_rally_dial_gpu)return 5;
        for(int i=0;i<4;i++)points[i][1]=rally_glide_hud_y(points[i][1]);
        rally_glide_dial(0,points,NULL);
        glide_close();
    }else{
        os_pixel ink=bytes==1?91:os_pixel565(91);
        for(int i=0;i<3;i++)
            rally_software_needle_line(points[i][0],points[i][1],points[3][0],points[3][1],rally_needle_put,&ink);
    }
    for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
        uint16_t value=(uint16_t)fb[y*FB_W+x];
        if(fwrite(&value,bytes,1,dst)!=1)return 6;
    }
    free(fb);fclose(src);return fclose(dst)!=0;
}
'''
    tree.write('main.c','#define main openscreamer_test_entry\n'+tree.text['main.c'])
    file=tree.function('rally_glide_dial')[0]
    tree.write(file,tree.text[file]+shim)
    return tree.link(build)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build',type=Path,required=True)
    parser.add_argument('--reference',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    report={}
    with tempfile.TemporaryDirectory() as d:
        tmp=Path(d)
        probe=measured(args.build,tmp)
        for edi in ('STARTL','STARTH','START65L','START65H','STRT3FX'):
            root=args.reference/edi
            obs=json.loads((root/'frames.json').read_text())
            for backend in (1,2) if edi=='STRT3FX' else (0,):
                rows=[]
                for i,frame in enumerate(obs['frames']):
                    before=root/f'{i}-before.bin'
                    dest=tmp/'after.bin'
                    args_c=[obs['width'],obs['height'],*frame['box'],obs['bytes_per_pixel'],backend,frame['angle']]
                    subprocess.run([probe,*map(str,args_c),before,dest],check=True)
                    fmt='H' if obs['bytes_per_pixel']==2 else 'B'
                    source,original,native=[array(fmt,p.read_bytes()) for p in (before,root/f'{i}-after.bin',dest)]
                    dos={j for j,(a,b) in enumerate(zip(source,original)) if a!=b}
                    rendered={j for j,(a,b) in enumerate(zip(source,native)) if a!=b}
                    common=dos & rendered
                    colours=sum(original[j]!=native[j] for j in common)
                    assert dos and rendered
                    rows.append(dict(angle=frame['angle'],original=len(dos),native=len(rendered),
                                     common=len(common),colour_differences=colours))
                    assert dos==rendered and colours==0,(edi,i,rows[-1])
                report[edi+'-'+str(backend)]=rows
                print(edi,backend,rows,flush=True)
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
