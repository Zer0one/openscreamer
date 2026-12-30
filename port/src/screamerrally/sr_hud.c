#include "engine/state.h"
#include "common/maths.h"
#include "common/own_texts.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/render_format.h"
#include "host/clock.h"
#include "host/port.h"
#include "common/draw.h"
#include "common/glide/render_3dfx.h"
#include "common/needle.h"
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

static void sr_hud_instruments(const sr_session *session,int player,int subject,int view,float easing)
{
    char digits[20];
    int imperial = (sr_game_text[30][0] | 32) == 'm';
    const sr_drive *car = &session->car[subject];
    int split = !!(session->mode & SR_RACE_SPLIT_SCREEN);
    sr_dial_reading dial;
    if (!sr_dial_frame(&sr_dials[player],&dial,split,player,view,imperial,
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
    needle_points(points,g_s,dial.pivot_y,dial.angle);
    if(g_rally_glide_hud){
        for(int i=0;i<4;i++)points[i][1]=glide_hud_y(points[i][1]);
        glide_dial(player,points,NULL);
        return;
    }
    os_pixel colour=os_highcolor()?os_pixel565(0x5b):0x5b;
    for(int i=0;i<3;i++)
        software_needle_line(points[i][0],points[i][1],points[3][0],points[3][1],needle_put,&colour);
}

/* 0x3a4b0, single-player race screen. The time strings carry the original
 * leading 1 for fixed-width digits. GAME.TXT supplies all four labels. */
static void sr_hud_times(const sr_session *s,int subject)
{
    const float values[4]={s->timing[subject].lap_time,s->timing[subject].race_time,
                           s->rules.lap_record,s->rules.race_record};
    char text[40];
    int native=g_hud_native;
    g_hud_native=1;
    for(int i=0;i<4;i++){
        int x=(i<2?8:270)*g_s, y=(56+(i%2)*16)*g_s;
        text[0]=1;
        sr_format_race_time(text+1,sizeof text-1,values[i]);
        s2_text(x,y,sr_game_text[22+i],3,3,-1);
        s2_text(x,y+8*g_s,text,3,1,-1);
    }
    g_hud_native=native;
}

void sr_hud_shade(int x,int y,int w,int h)
{
    int low=y*g_s,high=(y+h)*g_s;
    if(g_rally_glide_hud){low=glide_hud_y(low);high=glide_hud_y(high);}
    /* (STRT3FX 0xc0c34: black over it, 0x60 of 255; START65L: 9 fifteenths of each channel, as Screamer 2's;
     * in 256 colours the table's 0.67) */
    const float keep=g_rally_glide_hud?159.f/255.f:.6f;
    s2_dark_make();
    for(int row=low;row<high;row++){
        os_pixel *line=fb+(size_t)row*FB_W;
        for(int col=x*g_s;col<(x+w)*g_s;col++)
            line[col]=os_pixel_darken(line[col],keep,g_s2_dark[0]);
    }
}

static void sr_hud_positions(const sr_session *s,int player,int y)
{
    if(s->count<=1 && !sr_attack.active)return;
    sr_hud_shade(108,y+1,104,7);
    hud_sprite_draw(108,y-1,33);
    for(int i=0;i<s->count;i++){
        if(i==player)continue;
        int x=sr_battle_marker_x(s->competitor[player].distance,s->competitor[i].distance,g_s);
        hud_sprite_px(x,y*g_s,sr_entrant_model[i]);
    }
    if(sr_attack.active){
        int x=sr_battle_marker_x(s->competitor[player].distance,
                                    sr_attack.session.competitor[0].distance,g_s);
        hud_sprite_px(x,y*g_s,sr_attack.info.choice.car);
    }
    hud_sprite_draw(155,y,5);
}
int sr_battle_choice;
uint32_t sr_battle_blink_origin;
void sr_result_clip(int top,int bottom)
{
    g_clip[2]=g_rally_glide_hud?glide_hud_y(top*g_s):top*g_s;
    g_clip[3]=g_rally_glide_hud?glide_hud_y(bottom*g_s):bottom*g_s;
}
float sr_solo_finish_time;
sr_score_scroll_state sr_result_scroll;

/* STARTL 0x3c36b and 0x3c404 test the current lap against the target.
 * A driver crossing the line backwards can still have the finish flag set. */
sr_champ_standings sr_champ_live_table(const sr_session *s)
{
 sr_champ_standings table={.count=s->count};
 for(int i=0;i<s->count;i++){
  sr_champ_driver *d=table.drivers+i;
  d->rank=s->place[i];
  d->finished=s->timing[i].laps>=s->rules.target_laps;
  d->model=sr_entrant_model[i];
  if(i<s->players){
   const sr_link_player *who=&sr_ui->link.player[i];
   snprintf(d->name,sizeof d->name,"%.3s",who->name);
  }else if(i)snprintf(d->name,sizeof d->name,"CP%d",i);
  else snprintf(d->name,sizeof d->name,"%.3s",sr_ui->profile.name);
  d->time=s->timing[i].race_time;
 }
 return table;
}

/* (`player`: which of the two halves of a screen; a race of linked machines has one, its own player's) */
static void sr_hud_direction(const sr_session *s,int player,float elapsed)
{
 const int *position=s->car[s->own+player].body.position;
 const unsigned mode=s->mode|(sr_ui && sr_ui->order.replay?0x100u:0);   /* (a replay has no arrows: STARTL 0x3a1eb) */
 int sprite,y;
 if(sr_direction_step(&sr_signs,sr_direction_state+player,position[0],position[2],
                         elapsed,mode,player,&sprite,&y)){
  picture_turn(sr_turns&0x10,0);            /* (a mirrored picture: the arrow points to the bend's other side) */
  s2_sprite_centred(y,sprite);
  picture_turn(sr_turns&0x10,0);
 }
}

/* The followed car of a replay (0x255fe writes 0x1207f0) owns the instruments,
 * place, lap, clocks, position bar and wrong-way text. The finish test and the
 * direction signs keep the primary driver (0x1207f8). */
static void sr_race_hud(int view,int subject,float easing,sr_clock_sample time,int paused,int failed,int pause_menu)
{
 float elapsed=time.elapsed;
 sr_session*s=&sr_race_session;char text[128];
 const int own=s->own;
 int old_origin=g_oy,old_clip[4];memcpy(old_clip,g_clip,sizeof old_clip);
 g_oy=0;g_clip[0]=g_clip[2]=0;g_clip[1]=FB_W;g_clip[3]=FB_H;
 int split=!!(s->mode&SR_RACE_SPLIT_SCREEN);
 if(!(s->mode&SR_MODE_ATTRACT)){
  sr_hud_instruments(s,0,split?0:subject,view,easing);
  if(split)sr_hud_instruments(s,1,1,view,easing);
 }
 sr_split_times.gap_time=fmaxf(0.f,sr_split_times.gap_time-elapsed);
 if(split){
  g_oy=0;
  for(int i=0;i<2;i++){
   if(!(s->timing[i].flags&1)){
    sr_hud_direction(s,i,elapsed);
    sr_hud_positions(s,i,5+100*i);
    sr_draw_gap(&sr_split_times,1,i,s->place[i]);
   }
   sr_battle_standing(i,s->timing[i].furthest_lap,s->rules.target_laps,s->place[i],s->timing[i].flags);
  }
 }
 if(!split && view!=1){
  LAY_TOP();
  if(!(s->timing[own].flags&1)){
   sr_hud_direction(s,0,elapsed);
   if((s->count>1 || sr_attack.active) && (!(s->mode&4) || sr_attack.active)){
    int place=sr_attack.active?sr_attack.place:s->place[subject];
    if(place==1)hud_sprite_draw(270,4,51);
    int native=g_hud_native;
    g_hud_native=1;
    s2_text(312*g_s-s2_text_wide(sr_game_text[28],3,-1),2*g_s,sr_game_text[28],3,3,-1);
    g_hud_native=native;
    snprintf(text,sizeof text,"%d",place);
    s2_text(286,11,text,1,1,2);
   }
   sr_draw_gap(&sr_split_times,0,0,s->place[own]);
   if(!(s->rules.mode&SR_RACE_FREE)){
    int lap=s->timing[subject].furthest_lap+1;
    if(lap>s->rules.target_laps)lap=s->rules.target_laps;
    int native=g_hud_native;
    g_hud_native=1;
    s2_text(8*g_s,2*g_s,sr_game_text[29],3,3,-1);
    snprintf(text,sizeof text,"%d:",lap);
    int width=s2_text(8*g_s,11*g_s,text,1,1,2*g_s);
    snprintf(text,sizeof text,"%d",s->rules.target_laps);
    s2_text(width+5*g_s,20*g_s,text,4,1,2*g_s);
    g_hud_native=native;
    sr_hud_times(s,subject);
   }
   sr_draw_best_lap(&sr_split_times,elapsed,sr_game_text[26]);
   if(s->rules.mode&SR_RACE_FREE)
    sr_sector_frame(&sr_split_times,s->timing,&s->rules,elapsed,sr_game_text[22],sr_game_text[24]);
   sr_hud_positions(s,subject,5);
  }
 }
 LAY_TOP();
 for(int i=split?0:subject;i<(split?s->count:subject+1);i++)
  sr_wrong_way(sr_wrong_way_time+i,s->car[i].right_way,elapsed,split?i:0,split,
                  paused || pause_menu,view,sr_game_text[27]);
 /* STARTL 0x3adf0..0x3af7d. The replay reader enables this strip for
  * the whole playback. Its text follows the primary camera. */
 if(sr_ui && sr_ui->order.replay && !(s->mode&4) && !(s->timing[0].flags&1)){
  static const int label[]={0,31,32,33,34,0,35};
  if(view>0 && view<7 && label[view]){
   sr_hud_shade(0,180,320,20);
   s2_text(10,180,sr_game_text[label[view]],0,1,2);
  }
 }
 if(failed)snprintf(text,sizeof text,"%s",os_own_text_of(OS_TEXT_RESET));
 else if(paused)snprintf(text,sizeof text,"%s",os_own_text_of(OS_TEXT_PAUSED));
 else if(split && ((s->timing[0].flags|s->timing[1].flags)&1)){
  sr_battle_results(s,sr_battle_choice,((uint32_t)host_ms()-sr_battle_blink_origin)/10);
  text[0]=0;
 }
 else if(s->timing[own].flags&1){
  const int own_choices=s->players?1:(s->mode&7)==1 && sr_ui && sr_ui->score_replay?3:2;     /* (the linked only leave: 0x3bbf0) */
  if(sr_solo_finish_time<4.f)sr_solo_finish_opening(s,sr_solo_finish_time,0);
  else if(sr_ui && sr_ui->score_ready && ((s->mode&7)==4 || (s->mode&7)==1))sr_solo_score_board(
      &sr_ui->profile.scores,sr_ui->score_group,sr_ui->score_rank,sr_ui->order.choice.track-1,
      (s->mode&7)==1,own_choices,
      sr_battle_choice,((uint32_t)host_ms()-sr_battle_blink_origin)/10,sr_solo_finish_time,time.step,&sr_result_scroll);
  else if(sr_ui && sr_ui->score_ready && (s->mode&7)==2){
    if(!sr_ui->champ_saved)sr_ui->champ_table=sr_champ_live_table(s);
    sr_champ_score_board(&sr_ui->champ_table,sr_ui->champ_saved,sr_ui->order.choice.track-1,
                            !s->players?sr_ui->score_replay:sr_ui->link.league.wait>0.f?-1:0,sr_battle_choice,((uint32_t)host_ms()-sr_battle_blink_origin)/10);
  }
  sr_solo_finish_time+=time.step;
  text[0]=0;
 }
 else {
  int sprite=sr_start_sprite(s->clock,s->mode,s->timing[subject].flags);
  if(sprite>=0)s2_sprite_centred(60,sprite);
  text[0]=0;
 }
 if(text[0])hud_text_centred(FB_H*g_yd/g_s/3,text,7,0);
 g_oy=old_origin;memcpy(g_clip,old_clip,sizeof old_clip);
}


/* STARTL 0x3cfd4, called at 0x23c05 between the main picture and the mirror.
 * An Arcade race (mode bit 0) marks the leading car with sprite 34, unless it
 * is the car the race screen belongs to. In a race of linked machines (mode
 * bits 0x30) every other car has its driver's name over it instead, beside the
 * badge of its team, and dashes when the player has left.
 * 0x3ce00 projects the point 500 above the car with the scene's 128 lens.
 * In a turned picture (sr_turns) the marks are written upright at the turned place, and the picture
 * is left as it was found: the mirror comes over them and then all of it is turned. */
void sr_leader_mark(const sr_session *s,int subject)
{
    const int linked=(s->mode&SR_RACE_LINKED)!=0;
    if((!(s->mode&1) && !linked) || (s->mode&SR_RACE_SPLIT_SCREEN))return;
    picture_turn(sr_turns&0x10,sr_turns&0x20);
    for(int i=0;i<s->count;i++){
        if(i==subject || (!linked && s->place[i]!=1))continue;
        const float top[3]={g_car[i].x,g_car[i].y,g_car[i].z+500.f};
        vtx point;
        to_view(top,&point);
        if(point.z<=-128.f || point.z>20000.f)continue;
        if(sr_turns&0x10)point.x=-point.x;
        const float scale=128.f/(point.z+128.f);
        const int x=(int)((point.x*scale+150.f)*g_s),above=(int)((118.f-point.y*scale)*g_s);
        const int y=sr_turns&0x20?200*g_s-above-g_spr[linked?29:34].h:above;
        const int origin=g_oy,rows=g_3dfx_rows;
        int clip[4];
        memcpy(clip,g_clip,sizeof clip);
        g_rally_glide_hud=rows && FB_H==480 && g_s==2;
        if(g_rally_glide_hud)g_3dfx_rows=0;
        g_oy=0;g_clip[0]=g_clip[2]=0;g_clip[1]=FB_W;g_clip[3]=FB_H;
        if(linked){
            const sr_link_player *who=i<s->players?&sr_ui->link.player[i]:NULL;
            char name[8];
            if(s->timing[i].flags&SR_CAR_LEFT)snprintf(name,sizeof name,"\1---");
            else if(who)snprintf(name,sizeof name,"\1%.3s",who->name);
            else snprintf(name,sizeof name,"\1CP%d",i);
            const int native=g_hud_native,race_text=g_rally_race_text;
            hud_sprite_px(x,y,29);                /* (by the entrant's team, which a race clears: 0x2beb6) */
            g_hud_native=g_rally_race_text=1;
            s2_text(x+g_s,y+g_s,name,3,3,-1);
            g_hud_native=native;g_rally_race_text=race_text;
        }else hud_sprite_px(x,y,34);
        g_oy=origin;memcpy(g_clip,clip,sizeof clip);
        g_3dfx_rows=rows;g_rally_glide_hud=0;
    }
    picture_turn(sr_turns&0x10,sr_turns&0x20);
}

/* The logical anchors are shared with the 640x400 software variant. Each
 * Voodoo service maps its own inputs before writing the physical frame. */
void sr_present_hud(int view,int subject,float easing,sr_clock_sample time,int paused,int failed,int pause_menu)
{
    int extra=g_3dfx_rows;
    g_rally_race_text=1;
    g_rally_glide_hud=extra && FB_H==480 && g_s==2;
    if(g_rally_glide_hud)g_3dfx_rows=0;
    sr_race_hud(view,subject,easing,time,paused,failed,pause_menu);
    g_3dfx_rows=extra;
    g_rally_glide_hud=0;
    g_rally_race_text=0;
}

/* THE RACE SCREEN'S STATE (engine/state.h): the choice under a race's result and when it last
 * moved, how long the finish has stood, how far the table of times has scrolled. */
void sr_hud_state_list(os_state *io)
{
 os_state_var(io,sr_battle_choice);os_state_var(io,sr_battle_blink_origin);
 os_state_var(io,sr_solo_finish_time);os_state_var(io,sr_result_scroll);
}
