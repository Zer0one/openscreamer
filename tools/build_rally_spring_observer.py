"""Build a private DOSBox-X normal-core observer using the existing diagnostic checkout."""
import argparse
from pathlib import Path
import shlex
import subprocess


def build(project, output, debugger):
    output.mkdir(parents=True, exist_ok=True)
    src = project/'source/src'
    debug = debugger.read_text()
    source = (src/'cpu/core_normal.cpp').read_text()
    # Only the interpreter reads these counters. The debugger starts and dumps them
    # on its own thread of execution while the CPU is stopped.
    marker = 'Bits CPU_Core_Normal_Run(void) {'
    assert source.count(marker) == 1
    decl = r"""
static uint32_t spring_pc, spring_table, spring_selected;
struct SpringSample {
    unsigned site, wheel_y, length, body_y, speed, ground_y, rate;
};
static SpringSample spring_samples[12];
static unsigned spring_sample_count, spring_car, spring_wheel, spring_word;
// Keep the arguments of the actual call, before the first wheel is modified.
// Subsequent samples include the updated inputs from contact and body motion.
struct SpringCall {
    uint32_t before[0xcc8/4], after[0xcc8/4], easing[200], masks[4], step;
};
static SpringCall spring_calls[3];
static unsigned spring_call_count, spring_pending;
static void spring_copy(uint32_t *out, unsigned address, unsigned words) {
    for(unsigned i=0;i<words;++i) out[i]=mem_readd(address+4*i);
}
static void spring_enter(unsigned car) {
    spring_pending=0;
    if(spring_call_count>=3 || (spring_car && spring_car!=car)) return;
    unsigned row=mem_readd(spring_selected);
    if(!spring_car) {
        if(row!=spring_table+49*400) return;
        bool candidate=false;
        for(unsigned i=0;i<4;i++) candidate|=mem_readd(car+0x59c+i*0x70)==114;
        if(!candidate) return;
    }
    spring_pending=car;
    SpringCall &s=spring_calls[spring_call_count];
    spring_copy(s.before,car,0xcc8/4);
    spring_copy(s.easing,row,200);
    unsigned data_base=spring_table-0x120a2c;
    s.step=mem_readd(data_base+0x135d10);
    for(unsigned i=0;i<4;i++) {
        unsigned w=car+0x574+i*0x70, mask=0;
        if(mem_readd(w+8)) {
            unsigned kind=mem_readd(w+0x5c);
            unsigned roughness=mem_readd(data_base+0x11e524+0x24*kind);
            mask=mem_readd(data_base+0x112bb4+4*roughness);
        }
        s.masks[i]=mask;
    }
}
static void spring_leave(unsigned car) {
    if(car!=spring_car || car!=spring_pending || spring_call_count>=3) return;
    spring_copy(spring_calls[spring_call_count++].after,car,0xcc8/4);
    spring_pending=0;
}
static void spring_sample(unsigned site) {
    if (spring_sample_count>=12) return;
    SpringSample &s=spring_samples[spring_sample_count++];
    s.site=site; s.wheel_y=mem_readd(spring_wheel+0x30); s.length=mem_readd(spring_wheel+0x14);
    s.body_y=mem_readd(spring_car+0x4dc); s.speed=mem_readd(spring_car+0x500);
    s.ground_y=mem_readd(spring_wheel+0x44); s.rate=mem_readd(spring_wheel+0x28);
}
static unsigned long spring_reads[50][200], spring_invalid, spring_drivers[6];
void spring_start(uint32_t pc, uint32_t table, uint32_t selected) {
    spring_car=0; spring_sample_count=0; spring_pc=pc; spring_table=table; spring_selected=selected;
    spring_call_count=0; spring_pending=0;
    memset(spring_reads,0,sizeof spring_reads);
    memset(spring_drivers,0,sizeof spring_drivers); spring_invalid=0;
}
static void spring_read(void) {
    uint32_t rate=mem_readd(SegPhys(ss)+reg_esp+4);
    uint32_t offset=mem_readd(spring_selected)-spring_table;
    uint32_t driver=mem_readd(SegPhys(ds)+reg_esi);
    if(driver<6) ++spring_drivers[driver];
    if(rate>=200 || offset%400 || offset/400>=50) ++spring_invalid;
    else ++spring_reads[offset/400][rate];
    if (rate==114 && offset==49*400 && !spring_car) {
        spring_car=SegPhys(ds)+reg_esi; spring_wheel=SegPhys(ds)+reg_ebx;
        spring_word=mem_readd(spring_table+offset+4*rate);
        spring_sample(0x1a055);
    }
}
void spring_dump(FILE *file) {
    if(spring_call_count) {
        FILE *states=fopen("SPRING.DAT","wb");
        if(states) {
            size_t written=fwrite(spring_calls,sizeof(SpringCall),spring_call_count,states);
            fclose(states);
            fprintf(file,"calls,%u\n",(unsigned)written);
        }
    }
    if(spring_car) {
        fprintf(file,"word,%08x\n",spring_word);
        for(unsigned i=0;i<spring_sample_count;++i) {
            const SpringSample &s=spring_samples[i];
            fprintf(file,"sample,%x,%d,%08x,%d,%08x,%d,%u\n",s.site,(int32_t)s.wheel_y,
                    s.length,(int32_t)s.body_y,s.speed,(int32_t)s.ground_y,s.rate);
        }
    }
    fprintf(file,"invalid,%lu\n",spring_invalid);
    for(unsigned d=0;d<6;++d) fprintf(file,"driver,%u,%lu\n",d,spring_drivers[d]);
    for(unsigned r=0;r<50;++r) for(unsigned i=0;i<200;++i)
        if(spring_reads[r][i]) fprintf(file,"read,%u,%u,%lu\n",r,i,spring_reads[r][i]);
}
"""
    source = source.replace(marker, decl+'\n'+marker)
    marker = 'while (CPU_Cycles-->0) {'
    assert source.count(marker) == 1
    source = source.replace(marker, marker+'''
        if (reg_eip == spring_pc && spring_pc && SegValue(cs) == 0x160) spring_read();
        else if (spring_pc && SegValue(cs)==0x160 &&
                 (reg_eip==spring_pc-0x181 || reg_eip==spring_pc-0x413)) {
            if(reg_eip==spring_pc-0x181) spring_enter(SegPhys(ds)+reg_eax);
            else {
                unsigned car=SegPhys(ds)+reg_edx;
                spring_leave(car);
                if(spring_car && spring_car==car) spring_sample(0x19c42);
            }
        } else if (spring_car && spring_sample_count<12 && SegValue(cs)==0x160) {
            unsigned site=reg_eip-spring_pc+0x1a055;
            if ((site==0x1a05a && SegPhys(ds)+reg_ebx==spring_wheel)
                 || ((site==0x19c3d || site==0x19c49)
                     && SegPhys(ds)+reg_edx==spring_car)) spring_sample(site);
        }
''')
    marker = '    if (command == "REFREAD")'
    assert debug.count(marker) == 1
    debug = debug.replace(marker, r'''    if (command == "REFSPRING") {
        extern void spring_start(uint32_t,uint32_t,uint32_t);
        extern void spring_dump(FILE *);
        unsigned pc=0,table=0,row=0;
        if (sscanf(found,"%x %x %x",&pc,&table,&row)==3) {
            spring_start(pc,table,row); DEBUG_ShowMsg("Spring observer ready\n"); return true;
        }
        FILE *file=fopen("SPRING.CSV","w");
        if (!file) return false;
        spring_dump(file); fclose(file); DEBUG_ShowMsg("Spring observer dumped\n"); return true;
    }
'''+marker)
    compile_observer(project, output, source, debug)


def compile_observer(project, output, source, debug):
    src = project/'source/src'
    verification = project/'verification'
    for name, source_text, directory, log in [
            ('core_normal',source,src/'cpu','build-diagnostic-mcp.log'),
            ('debug',debug,src/'debug','build-diagnostic-final.log')]:
        cpp = output/(name+'.cpp')
        cpp.write_text(source_text)
        lines = (verification/log).read_text().splitlines()
        cmd = shlex.split(next(line for line in lines if ' -MT '+name+'.o ' in line).split('&&')[0])
        cmd = cmd[:cmd.index('-MT')]+['-I'+str(directory),'-c','-o',str(output/(name+'.o')),str(cpp)]
        subprocess.run(cmd,cwd=directory,check=True)
    lines = (verification/'build-diagnostic-unique-states.log').read_text().splitlines()
    link = shlex.split(next(line for line in lines if line.startswith('g++') and ' -o dosbox-x ' in line))
    link[link.index('dosbox-x')] = str(output/'observer')
    link.insert(link.index('debug/libdebug.a'),str(output/'debug.o'))
    link.insert(link.index('cpu/libcpu.a'),str(output/'core_normal.o'))
    subprocess.run(link,cwd=src,check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--debugger',type=Path,default=Path('build/verification/rally-player-cameras/original/debug.cpp'))
    options = parser.parse_args()
    build(options.project.resolve(),options.output.resolve(),options.debugger)
