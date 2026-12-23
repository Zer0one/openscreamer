"""Build the read-only 65K framebuffer observer for the shared ranked replay."""
import argparse
from pathlib import Path
from build_rally_spring_observer import compile_observer


def build(project,out,debugger,seam=False):
    out.mkdir(parents=True,exist_ok=True)
    core=(project/'source/src/cpu/core_normal.cpp').read_text()
    debug=debugger.read_text()
    # Camera ownership changes in ranked replay use the game's physical F11 key.
    refkey = debug.find('if (command == "REFKEY")')
    if refkey >= 0 and 'KBD_f11' not in debug[refkey:debug.index('if (command == "REFREAD")')]:
        assert 'i<11;++i) if(!strcmp(names[i],key))' in debug
        assert '"F1","F2"}' in debug and 'KBD_f1,KBD_f2}' in debug
        debug=debug.replace('"F1","F2"}','"F1","F2","F11"}')
        debug=debug.replace('KBD_f1,KBD_f2}','KBD_f1,KBD_f2,KBD_f11}')
        debug=debug.replace('i<11;++i) if(!strcmp(names[i],key))','i<sizeof(keys)/sizeof(*keys);++i) if(!strcmp(names[i],key))')
    entry='Bits CPU_Core_Normal_Run(void) {'
    loop='while (CPU_Cycles-->0) {'
    marker='    if (command == "REFREAD")'
    assert core.count(entry)==core.count(loop)==debug.count(marker)==1
    core=core.replace(entry,r'''
static FILE *glass_trace,*glass_uv,*glass_layers;
static bool glass_low;
static unsigned glass_texel,glass_page;
static uint32_t glass_base,glass_surface_slot,glass_surface,glass_last_pc,glass_ebx,glass_eax,glass_ebp,glass_esi;
struct GlassCell {uint16_t x,y,value;};
static GlassCell glass_cells[]={{270,253},{290,254},{312,256},{318,256},{320,256},
    {334,257},{354,257},{370,263},{287,245},{304,268},{342,268},{320,246}};
bool glass_watch(uint32_t base,uint32_t slot,unsigned width){
    glass_low=width==320;
    if(glass_layers){fclose(glass_layers);glass_layers=NULL;}
    if(glass_trace){fclose(glass_trace);glass_trace=NULL;}
    if(glass_uv){fclose(glass_uv);glass_uv=NULL;}
    glass_surface=glass_last_pc=0;
    glass_base=base;glass_surface_slot=slot;
    if(base){
        glass_trace=fopen("GLASS.CSV","w");
        glass_layers=fopen("LAYERS.CSV","w");
        glass_uv=fopen("GLASSUV.CSV","w");
    }
    return !base || (glass_trace && glass_uv && glass_layers);
}
static void glass_step(){
    uint32_t surface=mem_readd(glass_surface_slot);
    if(!surface || surface>0x2000000-640*400*2)return;
    unsigned pc=reg_eip-glass_base;
    const unsigned stride=glass_low?320:640, scale=glass_low?2:1;
    unsigned refl=pc-(glass_low?0xb20:0),body=pc-(glass_low?0xbd0:0);
    if(refl==0xe356b || refl==0xe367b || body==0xda5db || body==0xda72b){
        glass_texel=reg_ebx;glass_page=reg_eax;
    }
    bool reflection=refl==0xe357d || refl==0xe369c;
    bool shaded=refl==0xe369c || body==0xda7a5;
    if((reflection || body==0xda63d || body==0xda7a5) && reg_edi>=surface){
        unsigned dst=(reg_edi-surface)/2;
        for(auto &cell:glass_cells)if(dst==stride*(cell.y/scale)+cell.x/scale){
            unsigned entry=glass_base+(glass_low?0xe38a8:0xe2d80);
            unsigned count=mem_readd(mem_readd(entry+0x25));
            unsigned face=mem_readd(mem_readd(entry+0x0d));
            unsigned index=mem_readb(glass_page+glass_texel),pal=mem_readw(reg_ebp+2*index);
            unsigned under=mem_readw(reg_edi), colour=(body==0xda63d)?reg_cx:reg_ax;
            unsigned quant=0,converted=0,unshaded=pal;
            if(!reflection && index>=240){
                unsigned r=((under>>11)+(pal>>11))/2;
                unsigned g=(((under>>5)&63)+((pal>>5)&63))/2;
                unsigned b=((under&31)+(pal&31))/2;
                unshaded=(r<<11)|(g<<5)|b;
            }
            if(shaded){
                unsigned quant_table=mem_readd(glass_base+(glass_low?0xe41b0:0xe3690));
                unsigned depth_row=mem_readd(mem_readd(glass_base+(glass_low?0xdb369:0xda799)));
                quant=mem_readb(quant_table+unshaded);
                converted=mem_readw(depth_row+2*quant);
            }
            fprintf(glass_layers,"%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
                cell.x/scale,cell.y/scale,reflection?160:256,shaded,index,pal,under,colour,unshaded,quant,converted);
            fprintf(glass_uv,"%u,%d,%d,%u,%u,%u,%u,%u,%d,%u,%u,%u",
                reflection?160u:256u,cell.x/scale,cell.y/scale,glass_texel&255,glass_texel>>8,mem_readb(glass_page+glass_texel),
                colour,count,(int)mem_readd(entry+0x37),
                mem_readd(face+8),mem_readd(face+12),mem_readd(glass_base+(glass_low?0x6af98:0x6b408)));
            for(unsigned k=0;k<count && k<8;k++){
                unsigned v=mem_readd(entry+0x14)+8*k;
                fprintf(glass_uv,",%d,%d,%d,%d",(int16_t)mem_readw(v+2),(int16_t)mem_readw(v),
                    (int16_t)mem_readw(v+4),(int16_t)mem_readw(v+6));
            }
            fputc('\n',glass_uv);
        }
    }
    // EDI addresses the RGB565 destination in the span writers. Poll only
    // around those rows, including the first instruction after the store.
    bool near=reg_edi>=surface+(244/scale)*stride*2 && reg_edi<surface+(271/scale+1)*stride*2;
    static bool prior;
    if(near || prior || glass_surface!=surface)for(auto &cell:glass_cells){
        uint16_t colour=mem_readw(surface+2*(stride*(cell.y/scale)+cell.x/scale));
        if(glass_surface!=surface || colour!=cell.value){
            fprintf(glass_trace,"%u,%u,%06x,%06x,%04x,%04x,%08x,%08x,%08x,%08x\n",cell.x/scale,cell.y/scale,
                    surface,glass_last_pc,cell.value,colour,glass_ebx,glass_eax,glass_ebp,glass_esi);
            cell.value=colour;
        }
    }
    glass_surface=surface;
    prior=near; glass_last_pc=pc;
    glass_ebx=reg_ebx;glass_eax=reg_eax;glass_ebp=reg_ebp;glass_esi=reg_esi;
}
'''+entry)
    if seam:
        # Keep distinct cells at low resolution. At high resolution include
        # both immediate neighbours of the dark central column in the DOS frame.
        start=core.index('static GlassCell glass_cells[]=')
        end=core.index(';',start)
        cells=[(x,y) for y in (246,256,266) for x in range(312,325)]
        initializer=','.join('{%d,%d}'%point for point in cells)
        core=core[:start]+'static GlassCell glass_cells[]={'+initializer+'}'+core[end:]
        core=core.replace('for(auto &cell:glass_cells)if(dst==',
                          'for(auto &cell:glass_cells)if((!glass_low || !(cell.x&1)) && dst==')
        core=core.replace('uint16_t colour=mem_readw(surface+2*',
                          'if(glass_low && (cell.x&1))continue;\n        uint16_t colour=mem_readw(surface+2*')
    core=core.replace(loop,loop+'\n        if(glass_trace && SegValue(cs)==0x160)glass_step();')
    debug=debug.replace(marker,r'''    if(command=="REFGLASS"){
        extern bool glass_watch(uint32_t,uint32_t,unsigned);
        unsigned base=0,slot=0,width=640;
        int n=sscanf(found,"%x %x %u",&base,&slot,&width);
        if(n==1 || !glass_watch(base,slot,width))return false;
        DEBUG_ShowMsg("Glass observer %s\n",base?"ready":"closed");
        return true;
    }
'''+marker)
    # Observe the timer at emission and the fraction passed to the mesh publisher.
    core=core.replace(entry,r'''
static FILE *smoke_log;
static uint32_t smoke_emit_pc,smoke_pose_pc,smoke_index,smoke_timer;
bool smoke_watch(uint32_t emit,uint32_t pose,uint32_t index,uint32_t timer){
    if(smoke_log){fclose(smoke_log);smoke_log=nullptr;}
    smoke_emit_pc=emit;smoke_pose_pc=pose;smoke_index=index;smoke_timer=timer;
    if(emit)smoke_log=fopen("SMOKE.CSV","w");
    return !emit || smoke_log;
}
'''+entry)
    core=core.replace(loop,loop+r'''
        if(smoke_log && SegValue(cs)==0x160){
            if(reg_eip==smoke_emit_pc)
                fprintf(smoke_log,"wheel,%u,%u,%u,%u\n",mem_readd(smoke_index),
                        mem_readd(reg_esi),(reg_edi-0x70)/0xe0,mem_readd(smoke_timer));
            else if(reg_eip==smoke_pose_pc)
                fprintf(smoke_log,"pose,%u,%u,0,%u\n",mem_readd(smoke_index),
                        mem_readd(reg_eax),mem_readd(reg_esp+4));
        }
''')
    debug=debug.replace(marker,r'''    if(command=="REFSMOKE"){
        extern bool smoke_watch(uint32_t,uint32_t,uint32_t,uint32_t);
        unsigned emit=0,pose=0,index=0,timer=0;
        int n=sscanf(found,"%x %x %x %x",&emit,&pose,&index,&timer);
        if((emit && n!=4) || !smoke_watch(emit,pose,index,timer))return false;
        DEBUG_ShowMsg("Smoke observer %s\n",emit?"ready":"closed");
        return true;
    }
'''+marker)
    # DOSBox-X's software Voodoo presents fbi.frontbuf at vertical retrace.
    # Snapshot both surfaces while the DOS game is stopped at draw return.
    header=project/'source/src/hardware/voodoo_emu.h'
    debug='#include "'+str(header)+'"\n'+debug
    debug=debug.replace(marker,r'''    if(command=="REFVOODOOSURFACE"){
        if(!v || v->ogl || !v->fbi.ram)return false;
        const auto &f=v->fbi;
        if(f.width!=640 || f.height!=480 || f.rowpixels<f.width)return false;
        for(int page=0;page<2;page++){
            unsigned index=page?f.backbuf:f.frontbuf;
            if(index>=3 || f.rgboffs[index]+2*((f.height-1)*f.rowpixels+f.width)>f.mask+1)return false;
            FILE *raw=fopen(page?"BACK.565":"FRONT.565","wb");
            if(!raw)return false;
            const auto *pixels=(const uint16_t*)(f.ram+f.rgboffs[index]);
            bool ok=true;
            for(unsigned y=0;y<f.height;y++)if(fwrite(pixels+y*f.rowpixels,2,f.width,raw)!=f.width){ok=false;break;}
            if(fclose(raw) || !ok)return false;
        }
        DEBUG_ShowMsg("Voodoo surfaces %u %u %u %u %u\n",f.width,f.height,f.frontbuf,f.backbuf,FBZMODE_DRAW_BUFFER(v->reg[0x110/4].u));
        DEBUG_ShowMsg("Voodoo raster %x %x %x %x %d %d %d %d %d %d\n",
            v->reg[0x118/4].u,v->reg[0x11c/4].u,v->reg[0x110/4].u,v->reg[0x108/4].u,
            f.ax,f.ay,f.bx,f.by,f.cx,f.cy);
        return true;
    }
'''+marker)
    compile_observer(project,out,core,debug)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--project',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('--debugger',type=Path,default=Path('build/verification/rally-player-cameras/original/debug.cpp'))
    p.add_argument('--seam',action='store_true',help='Observe consecutive columns across the central rear-glass boundary')
    args=p.parse_args()
    build(args.project.resolve(),args.output.resolve(),args.debugger,args.seam)
