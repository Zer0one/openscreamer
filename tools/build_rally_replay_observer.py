"""Sample the original driver's state at each ranked replay fetch without changing game memory."""
import argparse
from pathlib import Path

from build_rally_spring_observer import compile_observer


def build(project,out,debugger):
    out.mkdir(parents=True,exist_ok=True)
    core=(project/'source/src/cpu/core_normal.cpp').read_text()
    entry='Bits CPU_Core_Normal_Run(void) {'
    loop='while (CPU_Cycles-->0) {'
    assert core.count(entry)==core.count(loop)==1
    core=core.replace(entry,r'''
static uint32_t replay_fetch,replay_index,replay_roster,replay_driver;
static FILE *replay_trace, *replay_bodies, *replay_field, *replay_stages, *replay_controls;
static unsigned replay_body_count,replay_body_driver,replay_first_stage,replay_last_stage;
bool replay_observe(uint32_t pc,uint32_t index,uint32_t roster,unsigned bodies,unsigned body_driver,unsigned pilot,unsigned first,unsigned last,unsigned controls) {
    if(replay_trace) {fclose(replay_trace);replay_trace=NULL;}
    if(replay_bodies) {fclose(replay_bodies);replay_bodies=NULL;}
    if(replay_field){fclose(replay_field);replay_field=NULL;}
    if(replay_stages){fclose(replay_stages);replay_stages=NULL;}
    if(replay_controls){fclose(replay_controls);replay_controls=NULL;}
    if(pc && controls)replay_controls=fopen("TRAFFIC.DAT","wb");
    replay_first_stage=first;replay_last_stage=last;
    if(pc && first)replay_stages=fopen("STAGES.DAT","wb");
    if(pc)replay_field=fopen("FIELD.DAT","wb");
    replay_body_count=bodies;replay_body_driver=body_driver;
    if(pc && bodies)replay_bodies=fopen("DRIVER.DAT","wb");
    replay_fetch=pc;replay_index=index;replay_roster=roster;replay_driver=roster+0xcc8*pilot;
    if(pc)replay_trace=fopen("PLAYBACK.DAT","wb");
    return !pc || (replay_trace && replay_field && (!controls || replay_controls) && (!bodies || replay_bodies) && (!first || replay_stages));
}
static void replay_stage(unsigned pc) {
    switch(pc) {
    case 0x24116: case 0x2418e: case 0x241b3: case 0x241d8:
    case 0x241ea: case 0x2425e: case 0x24263: break;
    default: return;
    }
    unsigned tick=mem_readd(replay_index);
    if(tick<replay_first_stage || tick>replay_last_stage)return;
    uint32_t header[]={tick,pc,mem_readd(reg_esp+0x18)};
    fwrite(header,sizeof header,1,replay_stages);
    uint32_t body[0xcc8/4];
    for(unsigned car=0;car<6;car++) {
        for(unsigned j=0;j<sizeof(body)/4;j++)body[j]=mem_readd(replay_roster+car*0xcc8+4*j);
        fwrite(body,sizeof body,1,replay_stages);
    }
}
static void replay_sample() {
    static const unsigned fields[]={0x4d8,0x4dc,0x4e0,0x4e8,0x500,0x660,0xbc,0xc80,0xc7c,
                                    0x4c,0x4a8,0x1ec,0x1e4,0x1e8,0x510,0x44,0x4d4};
    uint32_t row[1+sizeof(fields)/sizeof(*fields)];
    row[0]=mem_readd(replay_index);
    for(unsigned i=0;i<sizeof(fields)/sizeof(*fields);i++)row[i+1]=mem_readd(replay_driver+fields[i]);
    fwrite(row,sizeof row,1,replay_trace);
    for(unsigned racer=0;racer<6;racer++){
        unsigned car=replay_roster+0xcc8*racer;
        const unsigned fields[]={0x4d8,0x4dc,0x4e0,0x4e8,0x500,0x4c,0x4a8,0xc3c};
        uint32_t sample[8];
        for(unsigned i=0;i<8;i++)sample[i]=mem_readd(car+fields[i]);
        fwrite(sample,sizeof sample,1,replay_field);
        if(replay_controls){
            const unsigned offsets[]={0x660,0xbc,0x1ec,0x1e4,0x1e8,0xc80,0xc7c};
            uint32_t inputs[7];
            for(unsigned i=0;i<7;i++)inputs[i]=mem_readd(car+offsets[i]);
            fwrite(inputs,sizeof inputs,1,replay_controls);
        }
    }
    if(replay_bodies && row[0]<replay_body_count) {
        uint32_t body[0xcc8/4];
        for(unsigned i=0;i<sizeof(body)/4;i++)body[i]=mem_readd(replay_roster+0xcc8*replay_body_driver+4*i);
        fwrite(body,sizeof body,1,replay_bodies);
    }
}
'''+entry)
    core=core.replace(loop,loop+'''
        if(replay_stages && SegValue(cs)==0x160)replay_stage(reg_eip-replay_fetch+0x3dcd4);
        if(replay_trace && reg_eip==replay_fetch && SegValue(cs)==0x160)replay_sample();
''')
    marker='    if (command == "REFREAD")'
    debug=debugger.read_text()
    assert debug.count(marker)==1
    debug=debug.replace(marker,r'''    if (command == "REFPLAYBACK") {
        extern bool replay_observe(uint32_t,uint32_t,uint32_t,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned);
        unsigned pc=0,index=0,driver=0,bodies=0,body_driver=0,pilot=0,first=0,last=0,controls=0;
        int n=sscanf(found,"%x %x %x %u %u %u %u %u %u",&pc,&index,&driver,&bodies,&body_driver,&pilot,&first,&last,&controls);
        if((n<3 && n>0) || n==7 || body_driver>=6 || pilot>=6 || first>last)return false;
        if(!replay_observe(pc,index,driver,bodies,body_driver,pilot,first,last,controls))return false;
        DEBUG_ShowMsg("Replay observer %s pilot %u\n",pc?"ready":"closed",pilot);
        return true;
    }
'''+marker)
    compile_observer(project,out,core,debug)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ('project','output','debugger'):
        p.add_argument('--'+arg,required=True,type=Path)
    o=p.parse_args()
    build(o.project.resolve(),o.output.resolve(),o.debugger)
