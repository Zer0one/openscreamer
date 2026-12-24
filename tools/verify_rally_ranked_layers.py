"""Compare the ordered glass writes of the ranked China replay in the two 65K editions."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import tempfile
from types import SimpleNamespace

from verify_rally_ranked_glass import run
from verify_rally_spring_reach import link_probe, source_copy


def instrument(build, work, seam=False):
    source_copy(work)
    src=Path('port/src/main.c').read_text()
    view=Path('port/src/screamerrally/sr_race.h').read_text()
    marker='        g_hide=drive_mode'
    assert view.count(marker)==1
    view=view.replace(marker,'        observed_record=rally_ranked_cursor.index;\n'+marker)
    (work/'screamerrally/sr_race.h').write_text(view)
    marker='static void rally_raster_columns('
    watch=r'''
static int observed_record;
static void observe_layer(int x,int y,int type,int shaded,int index,unsigned colour,unsigned under,unsigned result){
    static const int cells[][2]={{270,253},{290,254},{312,256},{318,256},{320,256},
       {334,257},{354,257},{370,263},{287,245},{304,268},{342,268},{320,246}};
    if(observed_record!=75)return;
    for(unsigned i=0;i<sizeof(cells)/sizeof(*cells);i++){
        if(x==cells[i][0]*FB_W/640 && y==cells[i][1]*FB_W/640)
            printf("LAYER %d,%d,%d,%d,%d,%u,%u,%u\n",x,y,type,shaded,index,colour,under,result);
    }
}
'''
    if seam:
        a,b=watch.index('    static const int cells'),watch.index('\n}',watch.index('    static const int cells'))
        watch=watch[:a]+'''    int scale=640/FB_W;
    if(observed_record==75 && x>=312/scale && x<=324/scale &&
       (y==246/scale || y==256/scale || y==266/scale))
        printf("LAYER %d,%d,%d,%d,%d,%u,%u,%u\\n",x,y,type,shaded,index,colour,under,result);'''+watch[b:]
    assert src.count(marker)==1
    src=src.replace(marker,watch+marker)
    marker='            uint16_t colour = map->palette[index];'
    assert src.count(marker)==1
    src=src.replace(marker,marker+'\n            unsigned background=os_pack565(os_pixel_rgb(fb[pixel],g_pal));')
    for store in ('fb[pixel] = high_fade(os_half565(under,colour),j->fade);','fb[pixel] = high_fade(colour,j->fade);'):
        assert src.count(store)==1
        src=src.replace(store,store+'\n            observe_layer(x,y,j->m->type,j->fade!=NULL,index,colour,background,(uint16_t)fb[pixel]);')
    path=work/'main.c'
    path.write_text(src)
    return link_probe(build.resolve(),work,'main',path)


def paired(rows):
    by_cell={}
    for x,y,material,shaded,index,palette,under,result,*_ in rows:
        by_cell.setdefault((x,y),[]).append((material,shaded,index,under,result))
    pairs={}
    for cell,writes in by_cell.items():
        matches=[(a,b) for a,b in zip(writes,writes[1:]) if (a[0],b[0])==(160,256)]
        # A half-colour window texel uses the already fogged reflection as its backdrop.
        if matches:
            assert all(a[1] and b[1] and a[4]==b[3] for a,b in matches),(cell,matches)
            assert any(b[2]>=240 for _,b in matches),cell
            pairs[cell]=len(matches)
    return pairs


def main(args):
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        app=instrument(args.build,root)
        for edition in ('START65H','START65L'):
            ref=args.reference/('writes-'+edition)
            out=args.output/edition
            out.mkdir(parents=True,exist_ok=True)
            for name in ('dos.png','dos-frame.json'):
                (out/name).write_bytes((ref/name).read_bytes())
            run(SimpleNamespace(exe=edition,condition=2,choice=args.choice,recording=args.recording,
                                data=args.data,binary=app,output=out,reuse_dos=True))
            native=[list(map(int,row[6:].split(','))) for row in (out/'metal.log').read_text().splitlines() if row.startswith('LAYER ')]
            (out/'native-layers.csv').write_text(''.join(','.join(map(str,row))+'\n' for row in native))
            dos=[list(map(int,row)) for row in csv.reader((ref/'dos-layers.csv').read_text().splitlines())]
            for x,y,material,shaded,index,palette,under,result,mixed,quant,converted in dos:
                assert result==(converted if shaded else mixed),(x,y,material,result,mixed,quant,converted)
            a,b=paired(dos),paired(native)
            assert a.keys()==b.keys() and len(a)>=10,(edition,a,b)
            digest=hashlib.sha256((out/'metal.ppm').read_bytes()).hexdigest()
            assert digest==hashlib.sha256((ref/'metal.ppm').read_bytes()).hexdigest()
            result=dict(cells=len(a),original_pairs=sum(a.values()),native_pairs=sum(b.values()),
                        matched_original_colours=len(dos),installed_frame_sha256=digest)
            (out/'layers.json').write_text(json.dumps(result,indent=2)+'\n')
            print(edition,result,flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('build','reference','output','choice','recording','data'):
        p.add_argument('--'+key,type=Path,required=True)
    main(p.parse_args())
