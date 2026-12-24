#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/render_format.h"
#include "host/clock.h"
#include "host/port.h"
#include "common/draw.h"
#include "common/glide/render_3dfx.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/scene.h"
#include "common/text.h"
#include "common/view.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_hud.h"
#include "screamerrally/sr_hud.h"
#include "screamerrally/sr_hud_battle_result.h"
#include "screamerrally/sr_hud_champ_result.h"
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_hud_scores.h"
#include "screamerrally/sr_hud_solo_result.h"
#include "screamerrally/sr_hud_split.h"
#include "screamerrally/sr_hud_timing.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_menu_text.h"
#include "screamerrally/sr_race_attack.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_save_choice.h"
#include "screamerrally/sr_save_host.h"
#include "screamerrally/sr_sim.h"
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_clock.h"
#include "screamerrally/sr_sim_competition.h"
#include "screamerrally/sr_sim_drive.h"
#include "screamerrally/sr_sim_laps.h"
#include "screamerrally/sr_world_path.h"

void rally_glide_dial(int player,const int points[4][2],const os_pixel *colour)
{
    /* The tachometer's own blue comes dithered from the board; another colour is laid flat. */
    /* A 60-pixel radius becomes at most 72 rows after Glide maps the
     * anchor. Align the scratch origin to the physical 4x4 dither grid. */
    enum { W=128,H=152 };
    static int previous[2][4][2];
    static uint32_t mask[2][W*H];
    int x0=(points[0][0]&~3)-64,y0=(points[0][1]&~3)-72;
    int local[4][2];
    for(int i=0;i<4;i++){local[i][0]=points[i][0]-x0;local[i][1]=points[i][1]-y0;}
    if(!g_rally_dial_gpu){
        char err[512];
        g_rally_dial_gpu=os_3dfx_open_backend(os_backend(),W,H,err,sizeof err);
        if(!g_rally_dial_gpu)glide_fail(err);
    }
    if(!g_rally_dial_cached[player] || memcmp(local,previous[player],sizeof local)){
        if(os_3dfx_rally_needle(g_rally_dial_gpu,local,mask[player],sizeof mask[player]))
            glide_fail("cannot draw dashboard needle");
        memcpy(previous[player],local,sizeof local);
        g_rally_dial_cached[player]=1;
    }
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        uint32_t ink=mask[player][y*W+x];
        if((ink&0xffffff) && (unsigned)(x0+x)<(unsigned)FB_W && (unsigned)(y0+y+g_oy)<(unsigned)FB_H)
            fb[(y0+y+g_oy)*FB_W+x0+x]=colour?*colour:os_pixel565(os_pack565(ink));
    }
}

void rally_needle_put(void *context,int x,int y)
{
    if(g_yd==2 && (y&1))return;
    y=y/g_yd+g_oy;
    if((unsigned)x<(unsigned)FB_W && (unsigned)y<(unsigned)FB_H)
        fb[y*FB_W+x]=*(const os_pixel *)context;
}

static void rally_hud_instruments(const rally_session *session,int player,int subject,int view,float easing)
{
    char digits[20];
    int imperial = (rally_game_text[30][0] | 32) == 'm';
    const rally_drive *car = &session->car[subject];
    int split = !!(session->mode & RALLY_RACE_SPLIT_SCREEN);
    rally_dial_reading dial;
    if (!rally_dial_frame(&rally_dials[player],&dial,split,player,view,imperial,
                          car->body.speed,car->engine.rpm,car->tuning.spec.max_rpm,
                          car->engine.gear,easing)) return;
    if (split) g_oy = 0;
    else LAY_BOT();
    hud_sprite_draw(238,dial.sprite_y,22);

    /* The speed string keeps one physical pixel between digits in H as well as L. */
    g_hud_native = 1;
    snprintf(digits,sizeof digits,"%03d",dial.speed);
    s2_text(267*g_s,dial.digits_y*g_s,digits,2,4,1);
    snprintf(digits,sizeof digits,"%d",dial.gear);
    s2_text(299*g_s,dial.digits_y*g_s,digits,2,4,2*g_s);
    g_hud_native = 0;

    int points[4][2];
    rally_needle_points(points,g_s,dial.pivot_y,dial.angle);
    if(g_rally_glide_hud){
        for(int i=0;i<4;i++)points[i][1]=rally_glide_hud_y(points[i][1]);
        rally_glide_dial(player,points,NULL);
        return;
    }
    os_pixel colour=os_highcolor()?os_pixel565(0x5b):0x5b;
    for(int i=0;i<3;i++)
        rally_software_needle_line(points[i][0],points[i][1],points[3][0],points[3][1],rally_needle_put,&colour);
}

/* 0x3a4b0, single-player race screen. The time strings carry the original
 * leading 1 for fixed-width digits. GAME.TXT supplies all four labels. */
static void rally_hud_times(const rally_session *s,int subject)
{
    const float values[4]={s->timing[subject].lap_time,s->timing[subject].race_time,
                           s->rules.lap_record,s->rules.race_record};
    char text[40];
    int native=g_hud_native;
    g_hud_native=1;
    for(int i=0;i<4;i++){
        int x=(i<2?8:270)*g_s, y=(56+(i%2)*16)*g_s;
        text[0]=1;
        rally_format_race_time(text+1,sizeof text-1,values[i]);
        s2_text(x,y,rally_game_text[22+i],3,3,-1);
        s2_text(x,y+8*g_s,text,3,1,-1);
    }
    g_hud_native=native;
}

void rally_hud_shade(int x,int y,int w,int h)
{
    int low=y*g_s,high=(y+h)*g_s;
    if(g_rally_glide_hud){low=rally_glide_hud_y(low);high=rally_glide_hud_y(high);}
    /* (STRT3FX 0xc0c34: black over it, 0x60 of 255) */
    const float keep=g_rally_glide_hud?159.f/255.f:.67f;
    s2_dark_make();
    for(int row=low;row<high;row++){
        os_pixel *line=fb+(size_t)row*FB_W;
        for(int col=x*g_s;col<(x+w)*g_s;col++)
            line[col]=os_pixel_darken(line[col],keep,g_s2_dark[0]);
    }
}

static void rally_hud_positions(const rally_session *s,int player,int y)
{
    if(s->count<=1 && !rally_attack.active)return;
    rally_hud_shade(108,y+1,104,7);
    hud_sprite_draw(108,y-1,33);
    for(int i=0;i<s->count;i++){
        if(i==player)continue;
        int x=rally_battle_marker_x(s->competitor[player].distance,s->competitor[i].distance,g_s);
        hud_sprite_px(x,y*g_s,rally_entrant_model[i]);
    }
    if(rally_attack.active){
        int x=rally_battle_marker_x(s->competitor[player].distance,
                                    rally_attack.session.competitor[0].distance,g_s);
        hud_sprite_px(x,y*g_s,rally_attack.info.choice.car);
    }
    hud_sprite_draw(155,y,5);
}
int rally_battle_choice;
uint32_t rally_battle_blink_origin;
void rally_result_clip(int top,int bottom)
{
    g_clip[2]=g_rally_glide_hud?rally_glide_hud_y(top*g_s):top*g_s;
    g_clip[3]=g_rally_glide_hud?rally_glide_hud_y(bottom*g_s):bottom*g_s;
}
float rally_solo_finish_time;
rally_score_scroll_state rally_result_scroll;

/* STARTL 0x3c36b and 0x3c404 test the current lap against the target.
 * A driver crossing the line backwards can still have the finish flag set. */
rally_champ_standings rally_champ_live_table(const rally_session *s)
{
 rally_champ_standings table={.count=s->count};
 for(int i=0;i<s->count;i++){
  rally_champ_driver *d=table.drivers+i;
  d->rank=s->place[i];
  d->finished=s->timing[i].laps>=s->rules.target_laps;
  d->model=rally_entrant_model[i];
  if(i)snprintf(d->name,sizeof d->name,"CP%d",i);
  else snprintf(d->name,sizeof d->name,"%.3s",rally_ui->profile.name);
  d->time=s->timing[i].race_time;
 }
 return table;
}

static void rally_hud_direction(const rally_session *s,int player,float elapsed)
{
 const int *position=s->car[player].body.position;
 int sprite,y;
 if(rally_direction_step(&rally_signs,rally_direction_state+player,position[0],position[2],
                         elapsed,s->mode,player,&sprite,&y))
  s2_sprite_centred(y,sprite);
}

/* The followed car of a replay (0x255fe writes 0x1207f0) owns the instruments,
 * place, lap, clocks, position bar and wrong-way text. The finish test and the
 * direction signs keep the primary driver (0x1207f8). */
static void rally_race_hud(int view,int subject,float easing,rally_clock_sample time,int paused,int failed,int pause_menu)
{
 float elapsed=time.elapsed;
 rally_session*s=&rally_race_session;char text[128];
 int old_origin=g_oy,old_clip[4];memcpy(old_clip,g_clip,sizeof old_clip);
 g_oy=0;g_clip[0]=g_clip[2]=0;g_clip[1]=FB_W;g_clip[3]=FB_H;
 int split=!!(s->mode&RALLY_RACE_SPLIT_SCREEN);
 if(!(s->mode&RALLY_MODE_ATTRACT)){
  rally_hud_instruments(s,0,split?0:subject,view,easing);
  if(split)rally_hud_instruments(s,1,1,view,easing);
 }
 rally_split_times.gap_time=fmaxf(0.f,rally_split_times.gap_time-elapsed);
 if(split){
  g_oy=0;
  for(int i=0;i<2;i++){
   if(!(s->timing[i].flags&1)){
    rally_hud_direction(s,i,elapsed);
    rally_hud_positions(s,i,5+100*i);
    rally_draw_gap(&rally_split_times,1,i,s->place[i]);
   }
   rally_battle_standing(i,s->timing[i].furthest_lap,s->rules.target_laps,s->place[i],s->timing[i].flags);
  }
 }
 if(!split && view!=1){
  LAY_TOP();
  if(!(s->timing[0].flags&1)){
   rally_hud_direction(s,0,elapsed);
   if((s->count>1 || rally_attack.active) && (!(s->mode&4) || rally_attack.active)){
    int place=rally_attack.active?rally_attack.place:s->place[subject];
    if(place==1)hud_sprite_draw(270,4,51);
    int native=g_hud_native;
    g_hud_native=1;
    s2_text(312*g_s-s2_text_wide(rally_game_text[28],3,-1),2*g_s,rally_game_text[28],3,3,-1);
    g_hud_native=native;
    snprintf(text,sizeof text,"%d",place);
    s2_text(286,11,text,1,1,2);
   }
   rally_draw_gap(&rally_split_times,0,0,s->place[0]);
   if(!(s->rules.mode&RALLY_RACE_FREE)){
    int lap=s->timing[subject].furthest_lap+1;
    if(lap>s->rules.target_laps)lap=s->rules.target_laps;
    int native=g_hud_native;
    g_hud_native=1;
    s2_text(8*g_s,2*g_s,rally_game_text[29],3,3,-1);
    snprintf(text,sizeof text,"%d:",lap);
    int width=s2_text(8*g_s,11*g_s,text,1,1,2*g_s);
    snprintf(text,sizeof text,"%d",s->rules.target_laps);
    s2_text(width+5*g_s,20*g_s,text,4,1,2*g_s);
    g_hud_native=native;
    rally_hud_times(s,subject);
   }
   rally_draw_best_lap(&rally_split_times,elapsed,rally_game_text[26]);
   if(s->rules.mode&RALLY_RACE_FREE)
    rally_sector_frame(&rally_split_times,s->timing,&s->rules,elapsed,rally_game_text[22],rally_game_text[24]);
   rally_hud_positions(s,subject,5);
  }
 }
 LAY_TOP();
 for(int i=split?0:subject;i<(split?s->count:subject+1);i++)
  rally_wrong_way(rally_wrong_way_time+i,s->car[i].right_way,elapsed,split?i:0,split,
                  paused || pause_menu,view,rally_game_text[27]);
 /* STARTL 0x3adf0..0x3af7d. The replay reader enables this strip for
  * the whole playback. Its text follows the primary camera. */
 if(rally_ui && rally_ui->replaying && !(s->mode&4) && !(s->timing[0].flags&1)){
  static const int label[]={0,31,32,33,34,0,35};
  if(view>0 && view<7 && label[view]){
   rally_hud_shade(0,180,320,20);
   s2_text(10,180,rally_game_text[label[view]],0,1,2);
  }
 }
 if(failed)snprintf(text,sizeof text,"R TO RESET");
 else if(paused)snprintf(text,sizeof text,"PAUSED");
 else if(split && ((s->timing[0].flags|s->timing[1].flags)&1)){
  rally_battle_results(s,rally_battle_choice,((uint32_t)host_ms()-rally_battle_blink_origin)/10);
  text[0]=0;
 }
 else if(s->timing[0].flags&1){
  if(rally_solo_finish_time<4.f)rally_solo_finish_opening(s,rally_solo_finish_time,0);
  else if(rally_ui && rally_ui->score_ready && ((s->mode&7)==4 || (s->mode&7)==1))rally_solo_score_board(
      &rally_ui->profile.scores,rally_ui->score_group,rally_ui->score_rank,rally_ui->race.track-1,
      (s->mode&7)==1,(s->mode&7)==1 && rally_ui->score_replay?3:2,
      rally_battle_choice,((uint32_t)host_ms()-rally_battle_blink_origin)/10,rally_solo_finish_time,time.step,&rally_result_scroll);
  else if(rally_ui && rally_ui->score_ready && (s->mode&7)==2){
    if(!rally_ui->champ_saved)rally_ui->champ_table=rally_champ_live_table(s);
    rally_champ_score_board(&rally_ui->champ_table,rally_ui->champ_saved,rally_ui->race.track-1,
                            rally_ui->score_replay,rally_battle_choice,((uint32_t)host_ms()-rally_battle_blink_origin)/10);
  }
  rally_solo_finish_time+=time.step;
  text[0]=0;
 }
 else {
  int sprite=rally_start_sprite(s->clock,s->mode,s->timing[subject].flags);
  if(sprite>=0)s2_sprite_centred(60,sprite);
  text[0]=0;
 }
 if(text[0])hud_text_centred(FB_H*g_yd/g_s/3,text,7,0);
 g_oy=old_origin;memcpy(g_clip,old_clip,sizeof old_clip);
}


/* STARTL 0x3cfd4, called at 0x23c05 between the main picture and the mirror.
 * An Arcade race (mode bit 0) marks the leading car with sprite 34, unless it
 * is the car the race screen belongs to. The network modes' numbered labels
 * (mode bits 0x30) share that routine and are not implemented.
 * 0x3ce00 projects the point 500 above the car with the scene's 128 lens. */
void rally_leader_mark(const rally_session *s,int subject)
{
    if(!(s->mode&1) || (s->mode&RALLY_RACE_SPLIT_SCREEN))return;
    for(int i=0;i<s->count;i++){
        if(i==subject || s->place[i]!=1)continue;
        const float top[3]={g_car[i].x,g_car[i].y,g_car[i].z+500.f};
        vtx point;
        to_view(top,&point);
        if(point.z<=-128.f || point.z>20000.f)continue;
        const float scale=128.f/(point.z+128.f);
        const int x=(int)((point.x*scale+150.f)*g_s),y=(int)((118.f-point.y*scale)*g_s);
        const int origin=g_oy,rows=g_3dfx_rows;
        int clip[4];
        memcpy(clip,g_clip,sizeof clip);
        g_rally_glide_hud=rows && FB_H==480 && g_s==2;
        if(g_rally_glide_hud)g_3dfx_rows=0;
        g_oy=0;g_clip[0]=g_clip[2]=0;g_clip[1]=FB_W;g_clip[3]=FB_H;
        hud_sprite_px(x,y,34);
        g_oy=origin;memcpy(g_clip,clip,sizeof clip);
        g_3dfx_rows=rows;g_rally_glide_hud=0;
    }
}

/* The logical anchors are shared with the 640x400 software variant. Each
 * Voodoo service maps its own inputs before writing the physical frame. */
void rally_present_hud(int view,int subject,float easing,rally_clock_sample time,int paused,int failed,int pause_menu)
{
    int extra=g_3dfx_rows;
    g_rally_race_text=1;
    g_rally_glide_hud=extra && FB_H==480 && g_s==2;
    if(g_rally_glide_hud)g_3dfx_rows=0;
    rally_race_hud(view,subject,easing,time,paused,failed,pause_menu);
    g_3dfx_rows=extra;
    g_rally_glide_hud=0;
    g_rally_race_text=0;
}
