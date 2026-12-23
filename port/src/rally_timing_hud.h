/* STARTL 0x1c97c, 0x1cb64, 0x3a4b0. The callbacks update a single gap
 * shared by both viewports. Only the second-place driver sees it in Battle. */
typedef struct {
    char gap[32];
    float gap_time, best_time, sector_hold;
    char sector_time[5][32], sector_delta[5][32];
} rally_timing_hud;

/* Both columns use fixed-width digits. The right column reserves a sign. */
static void rally_sector_reset(rally_timing_hud *hud,float first_record)
{
    for(int i=0;i<5;i++){
        strcpy(hud->sector_time[i],"\1--:--:--");
        strcpy(hud->sector_delta[i],"\1 --:--:--");
    }
    rally_format_race_time(hud->sector_delta[0]+2,sizeof hud->sector_delta[0]-2,first_record);
}

static void rally_sector_event(rally_timing_hud *hud,const rally_race_event *event,
                               const rally_race_car *car,const float records[5])
{
    if(event->events&RALLY_EVENT_LAP)hud->sector_hold=4.f;
    if(!(event->events&RALLY_EVENT_SPLIT))return;
    int i=event->slot;
    rally_format_race_time(hud->sector_time[i]+1,sizeof hud->sector_time[i]-1,car->split_time[i]);
    if(records[i]==3599.999f)return;
    hud->sector_delta[i][1]=event->gap_sign>0?'+':'-';
    rally_format_race_time(hud->sector_delta[i]+2,sizeof hud->sector_delta[i]-2,event->gap);
    if(i+1<5){
        hud->sector_delta[i+1][1]=' ';
        rally_format_race_time(hud->sector_delta[i+1]+2,sizeof hud->sector_delta[i+1]-2,records[i+1]);
    }
}

/* The original HUD refreshes the active split on presentation. The physics
 * callback consumes that value when comparing the next crossing to its record. */
static void rally_sector_frame(rally_timing_hud *hud,rally_race_car *car,
                               const rally_race_rules *rules,float elapsed,
                               const char *this_lap,const char *best_lap)
{
    int refresh=1;
    if(hud->sector_hold>0.f){
        hud->sector_hold-=elapsed;
        refresh=hud->sector_hold<0.f;
        if(refresh)rally_sector_reset(hud,rules->split_record[0]);
    }
    if(refresh){
        int i=car->furthest_split%5;
        car->split_time[i]=car->lap_time;
        rally_format_race_time(hud->sector_time[i]+1,sizeof hud->sector_time[i]-1,car->lap_time);
    }
    int old_native=g_hud_native;
    g_hud_native=1;
    for(int i=0;i<5;i++){
        int y=(56+i*8)*g_s;
        char letter[2]={(char)('A'+i),0};
        s2_text(8*g_s,y,letter,3,3,-1);
        s2_text(261*g_s,y,letter,3,3,-1);
        s2_text(18*g_s,y,hud->sector_time[i],3,1,-1);
        s2_text(266*g_s,y,hud->sector_delta[i],3,1,-1);
    }
    char time[32]={1};
    rally_format_race_time(time+1,sizeof time-1,car->lap_time);
    s2_text(8*g_s,16*g_s,this_lap,3,3,-1);
    s2_text(8*g_s,24*g_s,time,3,1,-1);
    rally_format_race_time(time+1,sizeof time-1,rules->lap_record);
    s2_text(270*g_s,16*g_s,best_lap,3,3,-1);
    s2_text(270*g_s,24*g_s,time,3,1,-1);
    g_hud_native=old_native;
}

static void rally_timing_event(rally_timing_hud *hud,const rally_race_event *event,int player)
{
    if(event->gap_sign){
        hud->gap[0]=1;
        hud->gap[1]=event->gap_sign>0?'+':'-';
        rally_format_race_time(hud->gap+2,sizeof hud->gap-2,event->gap);
        hud->gap_time=4.f;
    }
    if(!player && (event->events&RALLY_EVENT_LAP_RECORD))hud->best_time=4.f;
}

static void rally_draw_gap(const rally_timing_hud *hud,int split,int player,int place)
{
    if(hud->gap_time<=0.f || (split && place!=2))return;
    int positive=hud->gap[1]=='+';
    s2_text_centred(35+100*player,hud->gap,positive?8:7,positive?3:1,-1);
}

static void rally_draw_best_lap(rally_timing_hud *hud,float elapsed,const char *label)
{
    hud->best_time=fmaxf(0.f,hud->best_time-elapsed);
    if((int)(hud->best_time*2.f)&1)s2_text_centred(15,label,0,1,2);
}

/* 0x3ad20: the pause flag and primary trackside view bypass both the draw
 * and timer update. A driver facing the right way clears their own timer. */
static void rally_wrong_way(float *timer,float direction,float elapsed,int player,
                            int split,int paused,int view,const char *label)
{
    if(paused || view==1 || (!split && player))return;
    *timer=direction==-1.f?*timer+elapsed:0.f;
    if((int)*timer&1)s2_text_centred(split?10+100*player:15,label,0,1,2);
}
