#include "common/maths.h"
#include "common/detail.h"
#include "common/own_texts.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/flow.h"
#include "engine/keys.h"
#include "engine/player_input.h"
#include "engine/render_format.h"
#include "host/clock.h"
#include "host/controls.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/glide/render_3dfx.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/sound.h"
#include "common/text.h"
#include "screamer/s1_menu_records.h"
#include "screamer2/s2_hud.h"
#include "screamerrally/sr_hud.h"
#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_menu.h"
#include "screamerrally/sr_menu_banks.h"
#include "screamerrally/sr_menu_fade.h"
#include "screamerrally/sr_menu_league_report.h"
#include "screamerrally/sr_menu_page_banks.h"
#include "screamerrally/sr_menu_records.h"
#include "screamerrally/sr_menu_scene.h"
#include "screamerrally/sr_menu_scene_host.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_menu_text.h"
#include "screamerrally/sr_race.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_replay_dos.h"
#include "screamerrally/sr_save_choice.h"
#include "screamerrally/sr_save_host.h"
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_drive.h"
#include "screamerrally/sr_sound.h"

enum { SR_MENU_MULTIPLAYER = 21, SR_MENU_DISPATCH = 22 };

/* Rally standalone frontend: original localized text, fonts and BKK artwork,
 * native input/navigation and typed persistent state. No converted x86 UI. */
sr_text_line sr_strings[260];
static const char*sr_label(int i,const char*fallback){return i>=0 && i<260 && sr_strings[i][0]?sr_strings[i]:fallback;}
static const char*sr_tracks[7]={"WALES","SWEDEN","CHINA","CANADA","ITALY","ARIZONA","STADIUM"};
static const char*sr_teams[4]={"CONDOR","ANGELS","WASP","ZEUS"};
/* Bank 4 belongs to the original page callback. Pages within the same
 * callback (car and transmission, or report and prize) keep the bitmap. */
static int sr_menu_scene_id(int page);
typedef struct {
 sr_bkk picture;
 int owner;
} sr_menu_bkk;

/* the picture of the bank's owner, read */
static int sr_menu_background_load(sr_menu_bkk *bank)
{
 const char *name;
 switch(bank->owner){
  case 20: name="BKG_5";break;
  case 4: name="HISCORE";break;
  case 8: case 12: name="BKG_2";break;
  case 10: name="BKG_3";break;
  case 6: case 9: case 11: case SR_MENU_MULTIPLAYER: name="BKG_4";break;
  default: name="BKG_1";break;
 }
 char file[96];
 snprintf(file,sizeof file,"build/dec/GRAF2/%s%c.BKK",name,g_s==2?'H':'L');
 return sr_bkk_load(&bank->picture,file);
}
static int sr_menu_background(sr_menu_bkk *bank,int page)
{
 int owner=sr_menu_scene_id(page);
 if(bank->owner!=owner){
  free(bank->picture.pixels);
  bank->picture=(sr_bkk){0};
  bank->owner=owner;
 }
 /* STARTL 0x30610, 0x31ff4 and 0x333dc use the room sky. */
 if(owner==0 || owner==1 || owner==2)return 1;
 if(!bank->picture.pixels && !sr_menu_background_load(bank))return 0;
 sr_bkk_draw(&bank->picture);
 return 1;
}
static void sr_menu_row(int y,const char*text,int selected)
{
 if(selected){int top=y*SY,bottom=(y+12)*SY;for(int r=top;r<bottom && r<FB_H;r++)for(int x=18*g_s;x<FB_W-18*g_s;x++)fb[r*FB_W+x]=os_pixel565(0x1082);}
 hud_text(24,y,text,3,selected?1:3,1);
}
static void sr_menu_setup_draw(int kind,int id,int x,int y)
{
 if(kind==SR_SETUP_CENTRE)s2_sprite_centred(y,id);
 else if(kind==SR_SETUP_SPRITE)hud_sprite_px(x,y,id);
 else{
  int native=g_hud_native;g_hud_native=1;
  s2_text(x,y,sr_strings[id],2,1,2*g_s);
  g_hud_native=native;
 }
}
static void sr_menu_option_text(void *context,int x,int y,int string,int font,int colour)
{
 (void)context;
 s2_text(x,y,string==SR_OPTION_ULTRA?":ULTRA":string==SR_OPTION_ULTRA_PLUS?":ULTRA+":string<0?":":sr_strings[string],font,colour,2);
}
static void sr_menu_clock(char*out,size_t n,uint32_t ms){if(!ms)snprintf(out,n,"--:--.--");else snprintf(out,n,"%02u:%02u.%02u",ms/60000,ms/1000%60,ms/10%100);}
/* These three garage selections belong to the same original page. */
static int sr_menu_scene_id(int page)
{
 return page==13?12:page==14 || page==15?1:page==18 || page==19?6:page;
}

static void sr_menu_label_centred(int x,int y,int width,int label,int font,int colour,int spacing);
/* STARTL 0x32de6..0x33235, after the heading. */
static void sr_garage_panel_draw(const sr_garage *garage,const sr_profile *profile,const sr_choice *choice,int banner,unsigned ticks)
{
 int slots=garage->car<4;
 s2_sprite_centred(banner,94+garage->car);
 if(!garage->stage)return;
 if(slots){
  sr_hud_shade(100,84,120,68);
  for(int i=0,y=88;i<5;i++,y+=g_font[2].height){
   int lit=i==garage->slot && ((ticks&63)<32 || garage->stage==SR_GARAGE_ACTION);
   s2_text_centred(y,sr_strings[33+i],lit?3:2,lit?3:1,2);
  }
  if(garage->slot){
   const sr_car_setup *s=&profile->setups[choice->team][garage->car][garage->slot-1];
   const int icon[6][3]={{273,76,123+s->steering},{301,76,123+s->brake_balance},{273,108,128+s->tyre},
                         {301,108,123+s->gearing},{273,140,123+s->front_spring},{301,140,123+s->rear_spring}};
   hud_sprite_px(255*g_s,53*g_s,99);
   for(int i=0;i<6;i++)hud_sprite_px(icon[i][0]*g_s,icon[i][1]*g_s,icon[i][2]);
  }
 }
 if(garage->stage!=SR_GARAGE_ACTION)return;
 int attack=choice->mode==SR_TIME_ATTACK,three=attack && slots && garage->slot;
 int count=three?3:2,width=three?106:160;
 int label[3]={attack?89:38,attack?90:39,39};
 for(int i=0;i<count;i++){
  int lit=i==garage->action && !(ticks&32);
  sr_menu_label_centred(i*width,155,width,label[i],lit?3:2,lit?3:1,2*g_s);
 }
}

enum { SR_FADE_BLACK,SR_FADE_WHITE,SR_CLEAR_WHITE };
static os_pixel shaded[FB_MAXW*(FB_MAXH+TALL_ROWS)];     /* the faded picture last made */
static const os_pixel *sr_faded_menu(int operation,float opacity)
{
 size_t count=(size_t)FB_W*FB_H;
 int level=sr_menu_fade_level(opacity);
 if(os_renderer()){
  static uint32_t pixels[FB_MAXW*(FB_MAXH+TALL_ROWS)];
  size_t bytes=count*sizeof *pixels;
  glide_prepare_target();
  for(size_t i=0;i<count;i++)pixels[i]=os_pixel_rgb(fb[i],g_pal);
  if(os_3dfx_profile(g_glide,OS_3DFX_PROFILE_RALLY) ||
     os_3dfx_begin(g_glide,pixels,bytes) || (operation==SR_CLEAR_WHITE?os_3dfx_rally_menu_clear_white(g_glide):
      os_3dfx_rally_menu_fade(g_glide,operation==SR_FADE_WHITE,level)) ||
     os_3dfx_end(g_glide,pixels,bytes))glide_fail("cannot draw Rally menu fade");
  for(size_t i=0;i<count;i++)shaded[i]=os_pixel565(os_pack565(pixels[i]));
  /* STRT3FX 0x54bab..0x54bbd erases the last scanline before the swap. */
  os_pixels_fill(shaded+count-FB_W,os_pixel565(0),FB_W);
 }else{
  uint16_t rb[32],green[64];
  sr_menu_fade_channels(level,operation==SR_FADE_WHITE,rb,green);
  for(size_t i=0;i<count;i++){
   uint16_t pixel=os_pack565(os_pixel_rgb(fb[i],g_pal));
   shaded[i]=os_pixel565((uint16_t)((rb[pixel>>11]<<11)|green[(pixel>>5)&63]|rb[pixel&31]));
  }
 }
 return shaded;
}

static void sr_menu_launcher(void)
{
 sr_ui_save();
 sr_ui->name_player_after_demo=0;
 sr_ui->startup_seen=0;
 sr_ui->random_state=1;
 sr_ui->variant_set=0;
 os_return_to_launcher();
}
/* RGB565 shade tables used by the software menu. STRT3FX uses black
 * with constant alpha 0x60 and ONE_MINUS_SRC_ALPHA for the destination. */
static void sr_league_preview_shade(int glide)
{
 size_t count=(size_t)FB_W*FB_H;
 if(glide){
  static uint32_t pixels[FB_MAXW*(FB_MAXH+TALL_ROWS)];
  size_t bytes=count*sizeof *pixels;
  glide_prepare_target();
  for(size_t i=0;i<count;i++)pixels[i]=os_pixel_rgb(fb[i],g_pal);
  if(os_3dfx_profile(g_glide,OS_3DFX_PROFILE_RALLY) ||
     os_3dfx_begin(g_glide,pixels,bytes) || os_3dfx_rally_menu_shade(g_glide) ||
     os_3dfx_end(g_glide,pixels,bytes))glide_fail("cannot shade Championship preview");
  for(size_t i=0;i<count;i++)fb[i]=os_pixel565(os_pack565(pixels[i]));
  return;
 }
 for(size_t i=0;i<count;i++){
  uint16_t pixel=os_pack565(os_pixel_rgb(fb[i],g_pal));
  unsigned r=pixel>>11,g=(pixel>>5)&63,b=pixel&31;
  fb[i]=os_pixel565((uint16_t)((r*3/5<<11)|(g*3/5<<5)|(b*3/5)));
 }
}

static void sr_menu_label_centred(int x,int y,int width,int label,int font,int colour,int spacing)
{
 const char *text=sr_strings[label];
 int native=g_hud_native,race_text=g_rally_race_text;
 g_hud_native=1;
 g_rally_race_text=1;
 int logical_width=s2_text_wide(text,font,spacing)/g_s;
 int left=(x+((width-logical_width)>>1))*g_s;
 s2_text(left,y*g_s,text,font,colour,spacing);
 g_rally_race_text=race_text;
 g_hud_native=native;
}

/*
 * THE MENU, FROM ONE PICTURE TO THE NEXT.  What it keeps while it lasts -- the page and the line,
 * the player choosing, what is being left and how far it has faded, the clocks -- is this record:
 * memory of the part, made when it begins and gone with it (engine/flow.h).
 */
enum { NAME_ACCEPT,NAME_MULTIPLAYER,NAME_ATTRACT,NAME_QUIT };
typedef struct {
 sr_ui_state *k;
 int stage;                              /* which piece is next (sr_menu_step) */
 int clears,after_clear;                 /* black pictures still to show, and the piece after them */
 /* where it stands */
 int page,sel,league,edit;
 int lap_values[4];
 sr_garage garage,garage_seen;
 sr_name_entry name_entry;
 int name_return,name_commit,name_action;
 float name_idle,name_opacity;
 sr_setup_editor setup_editor;
 int battle_player,last_player,selector_player,trace_player,trace_quit;
 sr_choice battle_choices[2],previous_choice;
 /* the screen, the tests' switches, the sound */
 int shown;                              /* there is a window with a picture in it */
 int shot,headless,menu_audio,menu_height;
 const char *script;
 sr_menu_audio cues;
 /* what is loaded for the page shown */
 sr_record_page records;
 unsigned record_blink_origin;
 uint64_t connection_until;
 /* the network game (sr_link.h) */
 int link_mode,link_ready;               /* ARCADE or CHAMPIONSHIP; the car is chosen */
 int link_key,link_next;                 /* the key of the exchange in hand; one pressed since, for the next */
 char typed[6];int ntyped;                /* the letters of a code word so far (sr_menu_letter) */
 sr_menu_bkk background;
 unsigned geometry_banks;
 int resource_page,reenter_resources;
 sr_league_preview league_preview;
 /* the page being left */
 int previous_page,previous_selection;
 float exit_opacity;
 /* what moves on a page */
 int sprite_page,sprite_selection;
 unsigned garage_ticks,circuit_ticks,option_ticks;
 float sprite_x[7],sprite_y[7],picture_x;
 /* the clock */
 uint64_t menu_ticks;
 int clock_first; /* no frame yet since menu_ticks was set (sr_clock_wait) */
 float menu_step;
 /* the turn in hand: what its later pieces take from the earlier ones */
 unsigned elapsed_ticks;
 int requested_page,requested_selection,prior_scene,next_scene,new_car_callback,departing;
 sr_choice *c;
 int n;
} sr_menu_state;
/* DETAIL is the value of the three games (common/detail.h); the profile has the game's own three of it */
static int sr_menu_detail(sr_menu_state *m)
{
 const int level=detail_menu(m->k->profile.choice.detail);
 m->k->profile.choice.detail=detail_own(level);
 return level;
}
/* 3Dfx: the card's other page as the name's page goes white and then black: the two pages are
 * darkened in turn.  A state's while the name is being given (sr_menu_state_list) */
static os_pixel name_front[FB_MAXW*(FB_MAXH+TALL_ROWS)];

/* what a piece answers: 0 or more, the menu is over with that answer; or */
enum {
 SR_MENU_GO=-1,                          /* on to the piece it named in `stage` */
 SR_MENU_PICTURE=-2,                     /* a picture was handed over: the host shows it, then that piece */
 SR_MENU_ROUND=-3                        /* the turn is over: the next one */
};
enum { SR_MENU_TURN,SR_MENU_CLEARING,SR_MENU_CLEARED,SR_MENU_NAME_FADE,SR_MENU_NAME_FADED,SR_MENU_NAME_GONE,
       SR_MENU_DRAW,SR_MENU_LEFT,SR_MENU_WHITE,SR_MENU_KEYS,SR_MENU_MEET };

/* STARTL 0x2d414 presents one cleared page. STRT3FX 0x3e534
 * clears and swaps twice to leave both Voodoo buffers black. */
static void sr_menu_clear_pages(sr_menu_state *m,int then)
{
 m->clears=m->shown?os_renderer()?2:1:0;
 m->after_clear=then;
 m->stage=SR_MENU_CLEARING;
}

static int sr_menu_clearing(sr_menu_state *m)
{
 os_pixels_fill(fb,os_pixel565(0),(size_t)FB_W*FB_H);     /* (each of the pages by itself: none is read back from the one before) */
 if(m->clears){m->clears--;show_pixels(fb,FB_H);return SR_MENU_PICTURE;}
 m->stage=m->after_clear;
 return SR_MENU_GO;
}

/* A TURN, first piece: the clock, and whether the page shown is being left */
static int sr_menu_turn(sr_menu_state *m)
{
 sr_ui_state *k=m->k;
 uint64_t next_tick;
 if(m->script || m->shot)next_tick=m->menu_ticks+2;
 else{
  while((next_tick=host_ms()/10)<m->menu_ticks+sr_clock_wait(m->clock_first))host_wait(1);
 }
 m->clock_first=0;
 m->elapsed_ticks=(unsigned)(next_tick-m->menu_ticks);
 m->menu_step=sr_menu_clock_step(m->menu_step,m->elapsed_ticks);
 m->menu_ticks=next_tick;
 if(m->menu_audio)sr_cd_poll(m->script?k->cd_clock+m->elapsed_ticks:(uint32_t)m->menu_ticks);
 m->requested_page=m->page;m->requested_selection=m->sel;
 m->prior_scene=sr_menu_scene_id(m->previous_page);m->next_scene=sr_menu_scene_id(m->page);
 m->new_car_callback=m->prior_scene==12 && m->next_scene==12 && m->last_player!=m->battle_player;
 m->departing=m->previous_page>=0 && (m->prior_scene!=m->next_scene || m->new_car_callback);
 if(m->departing && m->exit_opacity<1.f){
  m->page=m->previous_page;
  m->sel=m->previous_selection;
 }else if(m->departing){
  sr_menu_clear_pages(m,SR_MENU_CLEARED);
  return SR_MENU_GO;
 }else{
  m->previous_page=m->page;
  m->exit_opacity=0;
 }
 m->stage=m->name_commit==2?SR_MENU_NAME_FADE:SR_MENU_DRAW;
 return SR_MENU_GO;
}

/* the page left and the screen black: out to a race, or the new page */
static int sr_menu_cleared(sr_menu_state *m)
{
 const sr_link *link=&m->k->link;
 if(m->page==SR_MENU_DISPATCH && link->started && !link->racing){m->link_ready=1;m->stage=SR_MENU_MEET;return SR_MENU_GO;}
 if(m->page==SR_MENU_DISPATCH){
  if(!sr_menu_geometry_list(&m->geometry_banks,sr_banks_for_page(m->previous_page)->exit_release,0))return 1;
  free(m->background.picture.pixels);
  return 0;
 }
 const int meet=link->started && (m->page==8 || m->page==12 || m->page==10 || m->page==11 || (m->page==1 && m->previous_page==11));
 m->reenter_resources=m->new_car_callback;
 m->menu_step=.02f;
 m->previous_page=m->page;
 m->exit_opacity=0;
 m->departing=0;
 m->stage=m->name_commit==2?SR_MENU_NAME_FADE:meet?SR_MENU_MEET:SR_MENU_DRAW;
 return SR_MENU_GO;
}

/* ---- the network game's side of the menu (sr_link.h) ---- */

static const int sr_link_keys[][2]={{1,OS_KEY_UP},{2,OS_KEY_DOWN},{4,OS_KEY_LEFT},{8,OS_KEY_RIGHT},{16,OS_KEY_RETURN},{32,OS_KEY_ESCAPE}};
enum { SR_LINK_KEYS=sizeof sr_link_keys/sizeof *sr_link_keys };

/* what this player says at a picture of the menu (0x2e254) */
static sr_link_player sr_menu_words(const sr_menu_state *m,int key)
{
 const sr_profile *p=&m->k->profile;
 const sr_choice *c=&p->choice;
 sr_link_player w={.model=c->car,.open_circuits=p->open_tracks-3,.laps=sr_lap_slot(c->laps),.automatic=!p->manual[0],
                   .team=c->team,.ready=m->link_ready,.setup={2,2,-1,2,2,2},.difficulty=2-c->difficulty,.opponents=p->battle_opponents};
 if(m->k->link.championship){w.automatic=c->automatic;w.setup=c->setup;}         /* (the garage's: 0x2e2f3) */
 player_input held=g_player[0];             /* (the steering a race would begin with; looked at, not taken) */
 controls_state now;
 controls_read(0,&held,&now);
 w.steering=now.steer_analog;
 if(key==OS_KEY_KP_ENTER || key==OS_KEY_SPACE)key=OS_KEY_RETURN;
 for(int i=0;i<SR_LINK_KEYS;i++)if(sr_link_keys[i][1]==key)w.key=sr_link_keys[i][0];
 memcpy(w.name,p->name,sizeof w.name);
 return w;
}
static int sr_menu_leader_key(const sr_link *link)
{
 for(int i=0;i<SR_LINK_KEYS;i++)if(sr_link_keys[i][0]==link->player[0].key)return sr_link_keys[i][1];
 return 0;
}
/* 0x2e920: one who leaves ends the game for all of them; the page is the multiplayer one again */
static void sr_menu_link_over(sr_menu_state *m)
{
 sr_link_leave(&m->k->link);
 m->k->result=0;
 m->link_mode=m->link_ready=0;
 m->page=SR_MENU_MULTIPLAYER;m->sel=0;m->k->message[0]=0;
}
/* 0x318b8: the text stands for five seconds, whatever is pressed */
static void sr_menu_no_network(sr_menu_state *m)
{
 snprintf(m->k->message,sizeof m->k->message,"%s",sr_strings[96]);
 m->connection_until=m->menu_ticks+500;
}
/* THE RACE THEY HAVE AGREED ON (0x2b3f7, 0x2b94f): the first player's laps, level and opponents, no
   damage; a championship's circuit and level are its league's */
static int sr_menu_link_race(sr_menu_state *m)
{
 sr_ui_state *k=m->k;
 const sr_link_player *leader=&k->link.player[0];
 sr_choice race=k->profile.choice;
 race.mode=SR_ARCADE;
 race.laps=m->lap_values[leader->laps];race.difficulty=2-leader->difficulty;
 race.car=leader->model;race.automatic=leader->automatic;
 race.condition=0;race.disable_damage=1;
 if(k->link.championship){
  const sr_championship *league=&k->link.league.now;
  race.mode=SR_CHAMPIONSHIP;
  race.track=sr_track_order[league->round]+1;race.difficulty=sr_league[league->league][4];
 }
 k->link.racing=1;
 if(k->link.championship)sr_link_league_begin(&k->link);
 return sr_ui_launch(race,0);
}

/* The others are waited for between two pages: at a page's beginning, and before the race until
 * each has its car.  From the cars on the screen says so (0x2f2cc). */
static int sr_menu_meeting(sr_menu_state *m)
{
 sr_ui_state *k=m->k;
 const int race=m->page==SR_MENU_DISPATCH;
 const int silent=m->page==8 || m->page==10 || m->page==11;
 const int place=m->page==8?SR_MEET_CIRCUIT:m->page==10?SR_MEET_LEAGUES:m->page==11?SR_MEET_ROUND:
                 m->page==1 || (race && k->link.championship)?SR_MEET_GARAGE:race?SR_MEET_CAR:SR_MEET_SELECTOR;
 os_event event;
 int key=0,answer;
 while(host_poll_all(&event)){if(event.type==OS_EVENT_QUIT)return 0;if(event.type==OS_EVENT_KEY_DOWN && !event.repeat){key=event.key;break;}}
 if(!m->script)key=controls_rally_menu_key(&g_player[0],key,0);
 const sr_link_player words=sr_menu_words(m,0);
 for(;;){
  answer=key==OS_KEY_ESCAPE?SR_LINK_LEFT:
         sr_link_meet(&k->link,SR_LINK_ENTER,place,&words);
  if(answer!=SR_LINK_DONE || !race)break;
  int ready=1;
  for(int i=0;i<k->link.players;i++)if(!k->link.player[i].ready)ready=0;
  if(ready)break;
 }
 if(answer==SR_LINK_WAIT){
  if(!m->shown)return SR_MENU_PICTURE;
  os_pixels_fill(fb,os_pixel565(0),(size_t)FB_W*FB_H);
  if(!silent){
   const int glide=g_rally_glide_hud;
   g_rally_glide_hud=os_renderer() && FB_W==640;
   g_oy=0;g_clip[0]=g_clip[2]=0;g_clip[1]=FB_W;g_clip[3]=FB_H;
   s2_text_centred(100,sr_strings[103],1,1,2);
   g_rally_glide_hud=glide;
  }
  show_pixels(fb,FB_H);
  return SR_MENU_PICTURE;
 }
 m->stage=SR_MENU_DRAW;
 if(answer==SR_LINK_LEFT){sr_menu_link_over(m);m->previous_page=m->page;}
 else if(race){if(!sr_menu_link_race(m))return 1;m->stage=SR_MENU_CLEARED;}
 return SR_MENU_GO;
}

/* A picture's worth of the network game on the page shown, with the key pressed at it: the list
 * of who is there, or the exchange.  0: nothing more for this picture; -1: the others are still
 * waited for; 1: the page takes *key, which is the leader's on the pages they share. */
static int sr_menu_link_turn(sr_menu_state *m,int *key)
{
 sr_ui_state *k=m->k;
 sr_link *link=&k->link;
 const int enter=*key==OS_KEY_RETURN || *key==OS_KEY_KP_ENTER || *key==OS_KEY_SPACE;
 if(!link->started){
  const sr_link_player words=sr_menu_words(m,0);
  m->link_next=0;
  if(*key==OS_KEY_ESCAPE){sr_menu_link_over(m);m->sel=1;return 0;}
  const int answer=sr_link_lobby(link,&words);
  if(answer==SR_LINK_LEFT){sr_menu_link_over(m);sr_menu_no_network(m);}
  else if(answer==SR_LINK_WAIT && enter && link->players>1)sr_link_start(link,&words,network_fixes(),rally_physics());
  if(link->started)m->link_mode=0;
  return 0;
 }
 if(m->page==6 || m->page==18 || m->page==19)return 1;    /* (the standings: each player's own) */
 if(!link->busy){m->link_key=*key?*key:m->link_next;m->link_next=0;}
 else if(*key==OS_KEY_ESCAPE){sr_menu_link_over(m);return 0;}
 else if(*key)m->link_next=*key;
 const int garage=m->page==1 || m->page==2 || m->page==14 || m->page==15;
 const int cars=m->page==12 || m->page==13 || garage;
 const sr_link_player words=sr_menu_words(m,m->link_key);
 const int answer=sr_link_meet(link,cars?SR_LINK_ENTER:SR_LINK_PAGE,
                               garage?SR_MEET_GARAGE:cars?SR_MEET_CAR:m->page==8?SR_MEET_CIRCUIT_KEYS:
                               m->page==10?SR_MEET_LEAGUES_KEYS:m->page==11?SR_MEET_ROUND_KEYS:SR_MEET_MODE,&words);
 if(answer==SR_LINK_WAIT)return -1;
 if(answer==SR_LINK_LEFT){sr_menu_link_over(m);return 0;}
 *key=cars || !link->me?m->link_key:sr_menu_leader_key(link);
 if(m->page!=SR_MENU_MULTIPLAYER){
  if(*key==OS_KEY_ESCAPE && m->page!=13 && m->page!=11 && !garage){sr_menu_link_over(m);return 0;}
  return 1;
 }
 if(*key==OS_KEY_ESCAPE)link->started=0;                  /* (the list again) */
 else if(*key==OS_KEY_UP)m->link_mode=0;
 else if(*key==OS_KEY_DOWN)m->link_mode=1;
 else if(*key==OS_KEY_RETURN){
  m->link_ready=0;m->sel=0;
  link->championship=m->link_mode;
  m->page=m->link_mode?10:8;k->profile.choice.mode=m->link_mode?SR_CHAMPIONSHIP:SR_ARCADE;
 }
 return 0;
}

/* the list (0x2e99c), and the choice of the game (0x31b0f) */
static void sr_menu_link_draw(const sr_menu_state *m)
{
 const sr_link *link=&m->k->link;
 char line[16];
 if(link->started){
  s2_sprite_centred(2,13);
  for(int i=0;i<2;i++)if(i!=m->link_mode || (m->menu_ticks&32))s2_text_centred(70+20*i,sr_strings[7+i],1,1,2);
  return;
 }
 s2_sprite_centred(2,39);
 for(int i=0;i<link->players;i++){
  snprintf(line,sizeof line,"\1%d.%.3s",i+1,i==link->me?m->k->profile.name:link->player[i].name);
  s2_text_centred(40+22*i,line,1,1,2);
 }
 s2_text_centred(168,sr_strings[99],2,1,2);
 if(link->players>1)s2_text_centred(184,sr_strings[15],3,3,2);
}
/* a page the leader chooses on: the others look on, and are told whose choice it is */
static void sr_menu_link_shade(const sr_menu_state *m)
{
 char line[96];
 if(!m->k->link.me)return;
 sr_hud_shade(0,0,320,200);
 if(!(m->menu_ticks&64))return;
 snprintf(line,sizeof line,"%.3s %s",m->k->link.player[0].name,sr_strings[100]);
 s2_text_centred(140,line,1,1,2);
}

/* the name given: its white page goes to black */
static int sr_menu_name_fade(sr_menu_state *m)
{
 picture_stands();                       /* (the white page is drawn once and darkened picture by picture: it is a state's) */
 float shade=sr_menu_fade_step(&m->name_opacity,m->menu_step,3,1);
 m->stage=SR_MENU_NAME_FADED;
 if(m->shown){
  show_pixels(sr_faded_menu(SR_FADE_BLACK,shade),FB_H);
  if(os_renderer()){                     /* (the pages change places: the next one is darkened from the other) */
   size_t bytes=(size_t)FB_W*FB_H*sizeof *fb;
   memcpy(fb,name_front,bytes);
   memcpy(name_front,shaded,bytes);
  }
  return SR_MENU_PICTURE;
 }
 return SR_MENU_GO;
}

static int sr_menu_name_faded(sr_menu_state *m)
{
 if(m->menu_audio)snd_render(m->elapsed_ticks*.01f);
 if(m->shown && host_closing())return 0;
 if(m->name_opacity<1.f)return SR_MENU_ROUND;
 sr_menu_clear_pages(m,SR_MENU_NAME_GONE);
 return SR_MENU_GO;
}

/* black: the name is kept, and the page it leads to */
static int sr_menu_name_gone(sr_menu_state *m)
{
 sr_ui_state *k=m->k;
 do{                                     /* (the loop's text: its `continue` ends the turn) */
 if(m->name_action==NAME_QUIT || m->name_action==NAME_ATTRACT){
  if(!sr_menu_geometry_list(&m->geometry_banks,sr_banks_for_page(17)->exit_release,0))return 1;
  free(m->background.picture.pixels);
  if(m->name_action==NAME_QUIT){sr_menu_launcher();return 0;}
  k->name_player_after_demo=m->battle_player;
  return sr_ui_attract_launch(k)?0:1;
 }
 if(m->name_action==NAME_MULTIPLAYER){
  m->battle_player=0;m->name_commit=0;m->previous_page=m->page=SR_MENU_MULTIPLAYER;m->sel=0;
  m->menu_step=.02f;
  continue;
 }
 char *saved=m->battle_player==2?k->profile.second_name:k->profile.name;
 if(m->battle_player!=2)memset(saved,0,sizeof k->profile.name);
 memcpy(saved,m->name_entry.name,4);
 k->name_needed=0;sr_ui_save();m->name_commit=0;
 if(m->battle_player==1){
  m->reenter_resources=1;
  m->battle_player=2;m->name_idle=30.f;sr_room_page=-1;
  sr_name_init(&m->name_entry,k->profile.second_name);
 }else if(m->battle_player==2){
  m->battle_player=1;m->page=12;m->sel=m->battle_choices[0].car;
 }else{m->page=m->name_return;m->sel=m->page==3?4:0;}
 m->previous_page=m->page;m->last_player=m->battle_player;
 m->menu_step=.02f;
 continue;
 }while(0);
 return SR_MENU_ROUND;
}

/* the last league that may be chosen (the linked have the first three, whatever each has won: 0x38377), and
   the round a championship is at */
/* THE CODE WORDS (0x2e0e4, called by the page of the five games alone, 0x30cee; table at 0x112d84, the
 * same in every edition and program).  Letters that begin no word start again.  No sound and no message. */
static void sr_menu_letter(sr_menu_state *m,int key)
{
 static const char word[3][6]={"TRAMO","CARBO","LEALL"};
 sr_profile *p=&m->k->profile;
 int fits=0;
 m->typed[m->ntyped++]=(char)('A'+key-'a');
 for(int i=0;i<3;i++)fits|=!strncmp(word[i],m->typed,(size_t)m->ntyped)?1<<i:0;
 if(fits && m->ntyped<5)return;
 m->ntyped=0;
 if(fits==1)p->open_tracks=7;            /* 0x12a3ac = 4: every circuit */
 if(fits==2)p->fifth[0]=1;               /* 0x12a450 = 1: the first team's fifth car */
 if(fits==4)p->open_league=3;            /* 0x12a3b0 = 3: every league */
 if(fits)sr_ui_save();                   /* (they are of the words CHOICE.DAT keeps) */
}

static int sr_menu_open_league(const sr_ui_state *k){return k->link.championship?2:k->profile.open_league;}
static int sr_menu_round(const sr_ui_state *k)
{
 return k->link.championship?k->link.league.now.round:k->continuing?k->profile.championship.round:0;
}

/* THE PAGE DRAWN.  It ends with the picture handed over: the page fading out, the name's page
   going white, or the page as it is. */
static int sr_menu_draw(sr_menu_state *m)
{
 sr_ui_state *k=m->k;
 do{                                     /* (the loop's text: its `continue` ends the turn) */
 /* Every STRT3FX page fills the 480 lines of the Voodoo back buffer: places
  * and sprites are stretched, letters keep their own height. */
 int glide_selector=os_renderer() && FB_W==640;
 int height=glide_selector?480:m->menu_height;
 if(height!=FB_H){
  if(m->shown){
   m->shown=host_picture(FB_W,height);
   if(!m->shown)return 1;
  }
  FB_H=height;
  g_clip[3]=height;
 }
 char lines[28][96]={{0}},title[96]="SCREAMER RALLY",hint[96]="FRECCE   INVIO   ESC";m->n=0;
 m->c=m->battle_player?&m->battle_choices[m->battle_player-1]:&k->profile.choice;
 if(m->departing)m->c=&m->previous_choice;
 const int linked=k->link.started;
 if((m->page==8 || m->page==9) && m->sprite_page!=m->page && !linked){
  if(k->profile.circuit_slot>=k->profile.open_tracks)k->profile.circuit_slot=0;
  m->sel=k->profile.circuit_slot;
 }
 int option_values[8];
 if(m->page==0){const char*items[]={sr_label(7,"ARCADE"),sr_label(8,"CHAMPIONSHIP"),sr_label(9,"TIME ATTACK"),sr_label(10,"MULTIPLAYER"),sr_label(11,"OPTIONS")};m->n=5;for(int i=0;i<m->n;i++)snprintf(lines[i],96,"%s",items[i]);}
 else if(m->page==SR_MENU_MULTIPLAYER)m->n=2;
 else if(m->page==8 || m->page==9){snprintf(title,sizeof title,"%s",sr_label(14,"CIRCUIT SELECTION"));m->n=k->profile.open_tracks;
  if(linked){m->n=6;for(int i=0;i<k->link.players;i++)if(k->link.player[i].open_circuits==4)m->n=7;}      /* (0x36a50) */
  for(int i=0;i<m->n;i++)snprintf(lines[i],96,"%s",sr_tracks[sr_track_order[i]]);}
 else if(m->page==10){strcpy(title,"LEAGUE SELECTION");m->n=4;for(int i=0;i<m->n;i++)snprintf(lines[i],96,"LEAGUE %d%s",i+1,i>k->profile.open_league?" - BLOCCATA":"");}
 else if(m->page==11){snprintf(title,sizeof title,"LEAGUE %d - %s",m->league+1,sr_tracks[m->c->track-1]);m->n=1;snprintf(lines[0],96,"%s",sr_label(15,"ACCELERATE TO CONTINUE"));}
 else if(m->page==12){snprintf(title,sizeof title,"%s",sr_label(12,"CAR SELECTION"));m->n=4+k->profile.fifth[m->c->team];for(int i=0;i<m->n;i++)snprintf(lines[i],96,"AUTO %d",i+1);m->c->car=m->sel<m->n?m->sel:0;}
 else if(m->page==13){snprintf(title,sizeof title,"%s",sr_label(16,"TRANSMISSION"));m->n=2;snprintf(lines[0],96,"%s",sr_label(17,"AUTOMATIC"));snprintf(lines[1],96,"%s",sr_label(18,"MANUAL"));}
 else if(m->page==20){
  int lap_index=sr_lap_slot(m->c->laps);
  const int level=sr_menu_detail(m);
  const int value[]={m->c->automatic?121:122,!detail_in_menu()?SR_OPTION_HIDDEN:level==DETAIL_ULTRA?SR_OPTION_ULTRA:level==DETAIL_ULTRA_PLUS?SR_OPTION_ULTRA_PLUS:123+level,126+lap_index,132-m->c->difficulty,133+k->profile.battle_opponents,
                     m->c->hide_ghost?136:135,m->c->disable_damage?137:138,m->c->music?139:140};
  m->n=9;memcpy(option_values,value,sizeof option_values);
 }else if(m->page==16){snprintf(title,sizeof title,"%s",sr_label(12,"CAR SELECTION"));m->n=9;
  snprintf(lines[0],96,"TEAM: %s",sr_teams[m->c->team]);snprintf(lines[1],96,"AUTO: %d%s",m->c->car+1,m->c->car==4 && !k->profile.fifth[m->c->team]?" - BLOCCATA":"");
  if(m->c->mode==SR_CHAMPIONSHIP)snprintf(lines[2],96,"LEAGUE: %d / %d GARE%s",m->league+1,sr_league[m->league][0],m->league>k->profile.open_league?" - BLOCCATA":"");
  else snprintf(lines[2],96,"CIRCUITO: %s%s",sr_tracks[m->c->track-1]," ");
  snprintf(lines[3],96,"CONDIZIONI: %s",m->c->condition==0?"GIORNO":m->c->condition==1?"NOTTE":"NEBBIA");snprintf(lines[4],96,"GIRI: %d",m->c->laps);snprintf(lines[5],96,"%s: %s",sr_label(16,"TRANSMISSION"),sr_label(m->c->automatic?17:18,m->c->automatic?"AUTO":"MANUAL"));snprintf(lines[6],96,"%s",sr_label(40,"CAR SETUP"));snprintf(lines[7],96,"%s",sr_label(38,"PLAY"));strcpy(lines[8],"INDIETRO");
 }else if(m->page==1){snprintf(title,sizeof title,"%s",sr_label(12,"CAR SELECTION"));m->n=4+k->profile.fifth[m->c->team];for(int i=0;i<m->n;i++)snprintf(lines[i],96,"AUTO %d",i+1);m->sel=m->c->car;}
 else if(m->page==14){snprintf(title,sizeof title,"%s",sr_label(40,"CAR SETUP"));m->n=5;snprintf(lines[0],96,"%s",sr_label(33,"STANDARD"));for(int i=1;i<5;i++)snprintf(lines[i],96,"%s",sr_label(33+i,"SETUP"));m->sel=m->garage.slot;}
 else if(m->page==15){snprintf(title,sizeof title,"AUTO %d - %s %d",m->c->car+1,m->garage.slot?"SETUP":"STANDARD",m->garage.slot);m->n=m->c->mode==SR_TIME_ATTACK && m->garage.slot && m->c->car<4?3:2;strcpy(lines[0],m->c->mode==SR_TIME_ATTACK?"TIME ATTACK":"PLAY");strcpy(lines[1],m->c->mode==SR_TIME_ATTACK?"FREE DRIVING":"CONFIGURE");if(m->n==3)strcpy(lines[2],"CONFIGURE");m->sel=m->garage.action;}
 else if(m->page==17){snprintf(title,sizeof title,"%s",sr_label(91,"PLAYER NAME"));m->n=28;m->sel=m->name_entry.selected;for(int i=0;i<26;i++)snprintf(lines[i%12],96,"%c",'A'+i);snprintf(hint,sizeof hint,"%s",m->name_entry.quit?(m->name_entry.answer?"NO - CONTINUA":"SI - ANNULLA"):"FRECCE / A-Z   INVIO   CANC");}
 else if(m->page==2){m->n=8;m->sel=m->setup_editor.selected;
 }else if(m->page==3){snprintf(title,sizeof title,"%s",sr_label(11,"OPTIONS"));m->n=8;snprintf(lines[0],96,"%s: %s",sr_label(119,"MUSIC"),m->c->music?"ACCESA":"SPENTA");snprintf(lines[1],96,"%s: %s",sr_label(115,"ARCADE AI"),m->c->difficulty==2?"ROOKIE":m->c->difficulty==1?"NORMAL":"PRO");snprintf(lines[2],96,"RIPRENDI LEGA%s",k->profile.championship.active?"":" - NON DISPONIBILE");strcpy(lines[3],"REPLAY");snprintf(lines[4],96,"%s",sr_label(91,"PLAYER NAME"));strcpy(lines[5],"CONFIGURAZIONE GARA");strcpy(lines[6],"SALVA E INDIETRO");strcpy(lines[7],os_both_games()?"LAUNCHER":"ESCI");
 }else if(m->page==4){
  if(m->sprite_page!=m->page)sr_records_load(&m->records,&k->profile.scores);
  m->n=5;
 }else if(m->page==5){strcpy(title,"REPLAY");m->n=8;for(int i=0;i<7;i++){char name[1200];sr_ui_replay_path(name,sizeof name,i+1,0);FILE*f=fopen(name,"rb");snprintf(lines[i],96,"%s%s",sr_tracks[i],f?"":" - NON DISPONIBILE");if(f)fclose(f);}strcpy(lines[7],"INDIETRO");
 }else if(m->page==6 && k->order.choice.mode==SR_CHAMPIONSHIP){m->n=1;
 }else if(m->page==6){snprintf(title,sizeof title,"RISULTATI");m->n=3;strcpy(lines[0],"CONTINUA");strcpy(lines[1],"VEDI REPLAY");strcpy(lines[2],"MENU PRINCIPALE");
 }else if(m->page==18 || m->page==19){m->n=1;}
 if(m->sel>=m->n)m->sel=m->n-1;if(m->sel<0)m->sel=0;
 int owner=sr_menu_scene_id(m->page);
 if(m->resource_page!=owner || m->reenter_resources){
  if(m->reenter_resources){
   free(m->background.picture.pixels);
   m->background=(sr_menu_bkk){.owner=-1};
   m->reenter_resources=0;
  }
  const sr_page_banks *next=sr_banks_for_page(owner);
  if(!sr_room_ready && !sr_room_init(m->c->team))return 1;
  if(m->resource_page>=0 && !sr_menu_geometry_list(&m->geometry_banks,sr_banks_for_page(m->resource_page)->exit_release,0))return 1;
  if(!sr_menu_geometry_list(&m->geometry_banks,next->enter_release,0) ||
     !sr_menu_geometry_list(&m->geometry_banks,next->acquire,1))return 1;
  memset(sr_active_palette,0,sizeof sr_active_palette);
  m->resource_page=owner;
 }
 if(!sr_menu_background(&m->background,m->page))os_pixels_fill(fb,os_pixel565(0x1082),(size_t)FB_W*FB_H);
 if(m->page==12 || m->page==13){
  float ease[100];
  int rate=sr_easing_row(m->menu_step);
  sr_easing_coefficients(rate,ease);
  int restart=(m->sprite_page!=12 && m->sprite_page!=13) || m->selector_player!=(m->departing?m->last_player:m->battle_player);
  sr_car_selector_step(&sr_selector,m->c->car,m->page==13,restart,m->elapsed_ticks,m->menu_step,ease);
  if(m->page==13 && m->sprite_page==13 && m->sprite_selection!=m->sel)sr_selector.ticks=32;
  m->selector_player=m->departing?m->last_player:m->battle_player;
 }
 int room=m->page==17?sr_room_name_draw(&m->name_entry,m->menu_step,m->name_commit):sr_room_draw(m->page,m->sel,m->c,m->menu_step,m->departing,m->departing?m->exit_opacity:0);if(room<0){fprintf(stderr,"Rally menu: original room/layout could not be loaded\n");return 1;}
 /* Keep artwork visible; the original font is drawn over a darkened panel. */
 g_oy=0;g_clip[0]=0;g_clip[1]=FB_W;g_clip[2]=0;g_clip[3]=FB_H;g_hud_native=0;
 int menu_glide_hud=g_rally_glide_hud;g_rally_glide_hud=glide_selector;
 if(!room && m->page!=4 && m->page!=10 && m->page!=8 && m->page!=20 && m->page!=SR_MENU_MULTIPLAYER){s1_champ_darken(12,6,296,188);s1_champ_darken(12,6,296,188);}if(m->page==0)s2_sprite_centred(2,6);else if(m->page==1 || m->page==14 || m->page==15)s2_sprite_centred(2,7);else if(m->page==2){}else if(m->page==17 || m->page==18 || m->page==19 || m->page==10 || m->page==8 || m->page==9 || m->page==11 || m->page==20 || m->page==12 || m->page==13 || m->page==SR_MENU_MULTIPLAYER){}else if(m->page!=4 && (m->page!=6 || k->order.choice.mode!=SR_CHAMPIONSHIP))hud_text_centred(10,title,0,1);
 if(m->page==6 && k->order.choice.mode!=SR_CHAMPIONSHIP){
  int count=k->order.choice.mode==SR_TIME_ATTACK?1+k->ghost_present:6,order[SR_ENTRANTS]={0,1,2,3,4,5};
  for(int i=0;i<count;i++)for(int j=i+1;j<count;j++){
   int before=k->places[order[j]]<k->places[order[i]];
   if(before){int t=order[i];order[i]=order[j];order[j]=t;}
  }
  for(int row=0;row<count;row++){
   int i=order[row];char line[96],time[24],who[24];if(i && k->order.choice.mode==SR_TIME_ATTACK)snprintf(who,sizeof who,"GHOST");else if(i)snprintf(who,sizeof who,"CPU %d",i);else snprintf(who,sizeof who,"%s",k->profile.name);
   sr_menu_clock(time,sizeof time,(uint32_t)lroundf(k->times[i]*1000));
   snprintf(line,sizeof line,"%d. %s  %s",k->places[i],who,time);
   hud_text(28,42+row*15,line,3,1,1);
  }

 }
 if(m->page==4){
  sr_records_draw(&m->records,&k->profile.scores,m->menu_ticks-m->record_blink_origin);
 }else if(m->page==6 && k->order.choice.mode==SR_CHAMPIONSHIP){
  const sr_championship *ch=sr_ui_championship(k);
  char names[SR_ENTRANTS][4]={{0},"CP1","CP2","CP3","CP4","CP5"};
  memcpy(names[0],k->profile.name,3);
  if(linked)memcpy(names,k->link.league.name,sizeof names);
  int previous_glide=g_rally_glide_hud,spacing=g_rally_race_text;
  g_rally_glide_hud=glide_selector;g_rally_race_text=1;
  sr_league_report(ch->points,(const char (*)[4])names,linked?k->link.league.count:SR_ENTRANTS,ch->round,sr_league[ch->league][0],m->menu_ticks);
  g_rally_glide_hud=previous_glide;g_rally_race_text=spacing;
 }else if(m->page==0){
  s2_sprite_centred(175,m->sel);
 }else if(m->page==SR_MENU_MULTIPLAYER){
  /* 0x31afb, sprite 13 and centered localized rows.  The original's third, the serial cable's game,
   * is not among them: there is no cable here (docs/MENU_ENTRIES.md, SR-9). */
  if(k->link.open)sr_menu_link_draw(m);
  else{
  s2_sprite_centred(2,13);
  for(int i=0;i<2;i++)if(i!=m->sel || (m->menu_ticks&32))
   s2_text_centred(70+20*i,sr_strings[93+i],1,1,2);
  if(m->menu_ticks>=m->connection_until)k->message[0]=0;
  if(k->message[0])s2_text_centred(180,k->message,3,3,2);
  }
  if(linked)sr_menu_link_shade(m);
 }
 else if(m->page==1 || m->page==14 || m->page==15){
  int restart=sr_menu_scene_id(m->sprite_page)!=1 || m->garage_seen.car!=m->garage.car || m->garage_seen.slot!=m->garage.slot || m->garage_seen.action!=m->garage.action;
  m->garage_ticks=restart?0:m->garage_ticks+m->elapsed_ticks;m->garage_seen=m->garage;
  sr_garage_panel_draw(&m->garage,&k->profile,m->c,(int)sr_garage_banner,m->garage_ticks);
 }
 else if(m->page==12 || m->page==13){
  int saved_glide_hud=g_rally_glide_hud;
  g_rally_glide_hud=glide_selector;
  int lit=(sr_selector.ticks&32)!=0;
  if(m->page==12){
   for(int i=0;i<5;i++){
    int sprite=i==4 && !k->profile.fifth[m->c->team]?52:42+i+(i==m->sel && lit?0:5);
    hud_sprite_draw(22,34+i*32,sprite);
   }
   hud_sprite_px(112*g_s,(int)(sr_selector.caption_y*g_s),94+m->c->car);
  }else{
   hud_sprite_draw(32,46,m->sel==0 && lit?61:60);
   hud_sprite_draw(34,120,m->sel==1 && lit?63:62);
   int label=37+m->sel;
   if(label<g_nspr)hud_sprite_px(100*g_s+((220*g_s-g_spr[label].w)>>1),170*g_s,label);
  }
  hud_sprite_px((int)(sr_selector.car_title_x*g_s),2*g_s,7);
  hud_sprite_px((int)(sr_selector.gear_title_x*g_s),(int)(sr_selector.gear_title_y*g_s),8);
  if(!m->battle_player)hud_sprite_draw(261,4,86);
  else if(sr_selector.ticks&16)
   s2_text(260,1,m->battle_player==2?k->profile.second_name:k->profile.name,0,1,2);
  g_rally_glide_hud=saved_glide_hud;
  m->sprite_selection=m->sel;
 }
 else if(m->page==9){
  int saved_glide_hud=g_rally_glide_hud;
  g_rally_glide_hud=glide_selector;
  if(m->sprite_page!=m->page || m->sprite_selection!=m->sel)m->circuit_ticks=0;
  else m->circuit_ticks+=m->elapsed_ticks;
  hud_sprite_draw(4,2,10);
  hud_sprite_draw(216,0,87+m->sel);
  if(!(m->circuit_ticks&64)){
   if(m->sel>0)hud_sprite_draw(10,172,136);
   if(m->sel+1<m->n)hud_sprite_draw(298,172,137);
  }
  m->sprite_selection=m->sel;
  g_rally_glide_hud=saved_glide_hud;
 }
 else if(m->page==11){
  int saved_glide_hud=g_rally_glide_hud;
  g_rally_glide_hud=glide_selector;
  if(m->sprite_page!=m->page){
   m->league_preview=(sr_league_preview){0,1};
   m->circuit_ticks=0;
  }else m->circuit_ticks+=m->elapsed_ticks;
  int round=sr_menu_round(k);
  hud_sprite_draw(2,4,24+m->league);
  hud_sprite_draw(216,0,87+round);
  if(m->league_preview.question){
   sr_league_preview_shade(glide_selector);
   sr_menu_label_centred(0,80,160,50,2,1,2*g_s);
   sr_menu_label_centred(0,95,160,51,2,1,2*g_s);
   for(int answer=0;answer<2;answer++){
    int lit=answer==m->league_preview.answer && (m->circuit_ticks&63)<=32;
    sr_menu_label_centred(answer*80,115,80,52+answer,lit?3:2,lit?3:1,2*g_s);
   }
  }else if(!(m->circuit_ticks&64) && !(linked && k->link.me))sr_menu_label_centred(0,184,320,15,2,1,2*g_s);
  if(linked)sr_menu_link_shade(m);
  g_rally_glide_hud=saved_glide_hud;
 }
 else if(m->page==18){
  int previous_glide=g_rally_glide_hud;g_rally_glide_hud=glide_selector;
  s2_sprite_centred((int)sr_cup_heading_y,24+sr_ui_championship(k)->league);
  s2_sprite_centred((int)sr_cup_caption_y,14);
  g_rally_glide_hud=previous_glide;
 }else if(m->page==19){
  int previous_glide=g_rally_glide_hud;g_rally_glide_hud=glide_selector;
  sr_menu_label_centred(0,66,320,108,1,1,2);
  sr_menu_label_centred(0,90,320,109,1,1,2);
  if(!(m->menu_ticks&64))sr_menu_label_centred(0,188,320,15,2,1,2);
  g_rally_glide_hud=previous_glide;
 }else if(m->page==8 || m->page==10){
  int saved_glide_hud=g_rally_glide_hud;
  g_rally_glide_hud=glide_selector;
  float dt=m->menu_step;
  int rate=sr_easing_row(dt);
  float ease[100];sr_easing_coefficients(rate,ease);
  int scroll=m->sel<2?0:m->sel<5?m->sel-1:3;
  int entering=m->sprite_page!=m->page;
  if(m->page==8)m->circuit_ticks=entering?0:m->sprite_selection!=m->sel?32:m->circuit_ticks+m->elapsed_ticks;
  if(entering || (m->page==8 && m->sprite_selection!=m->sel))m->picture_x=entering?120:640;
  for(int i=0;i<7;i++){
   int x=18,y=42+(i-scroll)*40;
   if(m->page==10){
    int rounds=sr_league[m->sel][0];
    x=112+(i%2)*100;y=rounds==4?56+(i/2)*70:(rounds==7?46:64)+(i/2)*38;
    if(i>=rounds){x=162;y=300;}
    else if((rounds==5 || rounds==7) && i==rounds-1){x=162;y=rounds==5?140:160;}
   }
   if(entering){m->sprite_x[i]=m->page==8?-64:162;m->sprite_y[i]=m->page==8?y:300;}
   float decay=ease[m->page==8?80:90];
   m->sprite_x[i]=(float)((m->sprite_x[i]-(double)x)*decay+x);
   m->sprite_y[i]=(float)((m->sprite_y[i]-(double)y)*decay+y);
   if(m->page==8)g_clip[2]=glide_selector?glide_hud_y(29*g_s):29*SY;
   hud_sprite_px((int)(m->sprite_x[i]*g_s),(int)(m->sprite_y[i]*g_s),m->page==10?53+i:i>=m->n?78:(i==m->sel && (m->circuit_ticks&32)?64:71)+i);
  }
  g_clip[2]=0;
  if(m->page==10){
  hud_sprite_draw(4,2,23);
  for(int i=0;i<4;i++)hud_sprite_draw(22,36+i*40,i>sr_menu_open_league(k)?36:(i==m->sel?28:32)+i);
  }else{
   m->picture_x=(float)((m->picture_x-120.)*ease[80]+120.);
   hud_sprite_px((int)(m->picture_x*g_s),48*g_s,79+m->sel);
   hud_sprite_draw(4,2,10);hud_sprite_draw(261,4,86);
  }
  m->sprite_selection=m->sel;
  if(linked)sr_menu_link_shade(m);
  g_rally_glide_hud=saved_glide_hud;
 }else if(m->page==20){
  m->option_ticks=m->sprite_page!=m->page || m->previous_selection!=m->sel?0:m->option_ticks+m->elapsed_ticks;
  s2_sprite_centred(2,40);
  sr_options_draw(option_values,m->sel,m->option_ticks,g_font[3].height,sr_menu_option_text,NULL);
 }else if(m->page==17){
  /* STARTL 0x35899..0x35959, after drawing the keyboard. */
  if(m->name_entry.quit){
   s2_text_centred(92,sr_strings[163],2,1,2);
   unsigned ticks=(unsigned)m->menu_ticks;
   for(int i=0;i<2;i++){
    const char *label=sr_strings[52+i];
    int selected=i==m->name_entry.answer && (ticks&63)<=32;
    int font=selected?3:2;
    int x=120+40*i+((40-s2_text_wide(label,font,2))>>1);
    s2_text(x,110,label,font,selected?3:1,2);
   }
  }
  s2_sprite_centred((int)sr_name_heading_y,5);
  if(m->battle_player && (m->menu_ticks&32)){
   char player_label[64];
   snprintf(player_label,sizeof player_label,"%s %d",sr_strings[0],m->battle_player);
   s2_text_centred(32,player_label,2,1,2);
  }
  if(m->name_commit)sr_name_heading_y=(float)((sr_name_heading_y+100.)*sr_name_heading_decay-100.);
 }
 else if(m->page==14 || m->page==15){}
 else if(m->page==2)sr_setup_editor_draw(&m->setup_editor,g_s,(unsigned)m->menu_ticks,m->menu_step,sr_menu_setup_draw);
 else if(room && m->page!=6) {
  char selected[128];snprintf(selected,sizeof selected,"< %s >",lines[m->sel]);
  s1_champ_darken(12,158,296,26);hud_text_centred(163,selected,3,1);
  char position[24];snprintf(position,sizeof position,"%d / %d",m->sel+1,m->n);hud_text(280,146,position,3,1,1);
 } else for(int i=0;i<m->n;i++)sr_menu_row(m->page==6?150+i*12:40+i*14,lines[i],m->sel==i);
 char name[64];snprintf(name,sizeof name,"%s: %s%s",sr_label(0,"PLAYER"),k->profile.name,m->edit?"_":"");char notice[33];snprintf(notice,sizeof notice,"%.32s",k->message[0]?k->message:hint);
 if(m->page!=0 && m->page!=4 && m->page!=12 && m->page!=13 && m->page!=10 && m->page!=8 && m->page!=20 && m->page!=SR_MENU_MULTIPLAYER){if(m->page!=6 && !room)hud_text(24,174,name,3,1,1);if(!room || k->message[0])hud_text(18,187,notice,3,1,1);}
 else if(m->edit){s1_champ_darken(12,42,296,24);hud_text(18,48,name,3,1,1);}
 if(((m->battle_player && m->page==8) || m->page==4) && k->message[0])s2_text_centred(180,k->message,3,3,2);
 if(getenv("OS_RALLY_NAME_TRACE") && (m->sprite_page!=m->page || m->trace_player!=m->battle_player || m->trace_quit!=m->name_entry.quit)){
  printf("Rally name route: page=%d player=%d name=%.3s first=%.3s second=%.3s quit=%d\n",
         m->page,m->battle_player,m->name_entry.name,k->profile.name,k->profile.second_name,m->name_entry.quit);
  if(m->battle_player && (m->page==8 || m->page==12 || m->page==13))
   printf("Rally Battle selection: page=%d player=%d cars=%d,%d transmissions=%d,%d\n",
          m->page,m->battle_player,m->battle_choices[0].car,m->battle_choices[1].car,
          !m->battle_choices[0].automatic,!m->battle_choices[1].automatic);
  if(m->page==8 || m->page==9)printf("Rally circuit: page=%d slot=%d track=%d opponents=%d\n",m->page,m->sel,sr_track_order[m->sel]+1,k->profile.battle_opponents);
  m->trace_player=m->battle_player;m->trace_quit=m->name_entry.quit;
 }
 m->sprite_page=m->page;
 g_rally_glide_hud=menu_glide_hud;
 if(!m->departing){m->previous_selection=m->sel;m->previous_choice=*m->c;m->last_player=m->battle_player;}
 if(m->menu_audio)snd_render(m->elapsed_ticks*.01f);
 if(m->departing){
  int scene=sr_menu_scene_id(m->page);
  int rate=(scene==1 || scene==2 || scene==9 || scene==11)?4:2;
  float shade=sr_menu_fade_step(&m->exit_opacity,m->menu_step,rate,scene==0 || scene==1 || scene==2);
  /* These branches set the callback's done word immediately. The last
   * regular frame is followed by 0x2d414, even at low opacity. */
  int immediate=(scene==0 && m->next_scene==17) || (scene==SR_MENU_MULTIPLAYER && m->next_scene==0) ||
                (scene==9 && m->next_scene==0) || (scene==11 && m->next_scene==10) ||
                (scene==12 && (m->next_scene==8 || m->next_scene==SR_MENU_MULTIPLAYER || m->new_car_callback)) ||
                (scene==8 && (m->next_scene==0 || m->next_scene==SR_MENU_MULTIPLAYER)) ||
                (scene==20 && m->next_scene==0) || (scene==4 && m->next_scene==20) || (scene==10 && m->next_scene==0);
  if(immediate)m->exit_opacity=1.f;
  m->stage=SR_MENU_LEFT;
  if(m->shown){show_pixels(shade>0?sr_faded_menu(SR_FADE_BLACK,shade):fb,FB_H);return SR_MENU_PICTURE;}
  return SR_MENU_GO;
 }
 if(m->shot){write_ppm(getenv("OS_RALLY_MENU_SHOT"));return 0;}
 if(m->script && !m->name_commit && getenv("OS_RALLY_MENU_SCREENSHOTS")){char name[1200];snprintf(name,sizeof name,"%s/%03zu-page%d.ppm",getenv("OS_RALLY_MENU_SCREENSHOTS"),k->script_at,m->page);write_ppm(name);}
 if(m->name_commit){
  float shade=sr_menu_fade_step(&m->name_opacity,m->menu_step,2,0);
  m->stage=SR_MENU_WHITE;
  if(m->shown){
   show_pixels(sr_faded_menu(SR_FADE_WHITE,shade),FB_H);
   if(os_renderer() && m->name_opacity>=1.f)memcpy(name_front,shaded,(size_t)FB_W*FB_H*sizeof *fb);
   return SR_MENU_PICTURE;
  }
  return SR_MENU_GO;
 }
 m->stage=SR_MENU_KEYS;
 if(m->shown){show_pixels(fb,FB_H);return SR_MENU_PICTURE;}
 return SR_MENU_GO;
 }while(0);
 return SR_MENU_ROUND;
}

/* the fading page was shown */
static int sr_menu_left(sr_menu_state *m)
{
 if(m->shown && host_closing())return 0;
 m->page=m->requested_page;m->sel=m->requested_selection;
 return SR_MENU_ROUND;
}

/* the name's page was shown a little whiter */
static int sr_menu_white(sr_menu_state *m)
{
 if(m->name_opacity>=1.f){
  if(m->shown && os_renderer())
   memcpy(fb,sr_faded_menu(SR_CLEAR_WHITE,1.f),(size_t)FB_W*FB_H*sizeof *fb);
  else os_pixels_fill(fb,os_pixel565(0xffff),(size_t)FB_W*FB_H);
  m->name_commit=2;m->name_opacity=0;
 }
 return SR_MENU_ROUND;
}

/* THE KEYS, when the page has been shown: what each does on the page it finds */
static int sr_menu_keys(sr_menu_state *m)
{
 sr_ui_state *k=m->k;
 if(m->shown)res_started();
 do{                                     /* (the loop's text: its `continue` ends the turn) */
 int key=0;os_event event;
 if(m->script && k->link.busy){if(m->script[k->script_at]=='!'){k->script_at++;key=OS_KEY_ESCAPE;}}      /* (a !: Esc while the others are waited for) */
 else if(m->script){char ch=m->script[k->script_at];if(!ch)return 0;
  /* (a digit stays until that many are in the list; a bar until a linked race is over, whose results it leaves) */
  if(ch=='|' || (ch>='2' && ch<='6' && k->link.open && !k->link.started && k->link.players<ch-'0'))ch='.';else k->script_at++;
  key=ch=='D'?OS_KEY_DOWN:ch=='U'?OS_KEY_UP:ch=='E'?OS_KEY_RETURN:ch=='R'?OS_KEY_RIGHT:ch=='L'?OS_KEY_LEFT:ch=='X'?OS_KEY_ESCAPE:ch=='Q'?OS_KEY_F10:ch=='.'?0:ch;}
 else while(host_poll_all(&event)){if(event.type==OS_EVENT_QUIT)return 0;if(event.type==OS_EVENT_KEY_DOWN && !event.repeat){key=event.key;break;}}
 if(!m->script){
  int accept_accelerator=m->page==11 || m->page==18 || m->page==19 || m->page==6;
  key=controls_rally_menu_key(&g_player[0],key,accept_accelerator);
 }
 if(key==OS_KEY_F10)return 0;
 if(key==OS_KEY_F11){host_full_screen();key=0;}
 if(k->link.open){
  const int answer=sr_menu_link_turn(m,&key);
  if(answer<0)return SR_MENU_PICTURE;       /* (this piece again, at the next picture) */
  if(!answer)continue;
 }
 if(m->page==17){
  int nav=key==OS_KEY_LEFT?SR_NAV_LEFT:key==OS_KEY_RIGHT?SR_NAV_RIGHT:
          key==OS_KEY_UP?SR_NAV_UP:key==OS_KEY_DOWN?SR_NAV_DOWN:
          key==OS_KEY_RETURN || key==OS_KEY_KP_ENTER?SR_NAV_ENTER:key==OS_KEY_ESCAPE?SR_NAV_ESCAPE:-1;
  if(m->battle_player && nav==SR_NAV_ESCAPE){
   m->name_action=NAME_MULTIPLAYER;m->name_opacity=1;m->name_commit=1;continue;
  }
  int character=key==OS_KEY_BACKSPACE?8:key>='a' && key<='z'?key:0;
  sr_menu_cue cue;
  int result=sr_name_input(&m->name_entry,nav,character,&cue);
  sr_menu_audio_play(&m->cues,cue);
  if(result==2){m->name_action=NAME_QUIT;m->name_opacity=1;m->name_commit=1;}
  if(result==1){if(!sr_room_name_release())return 1;m->name_action=NAME_ACCEPT;m->name_opacity=0;m->name_commit=1;}
  /* 0x3521d dispatches navigation before the idle check at 0x3583d.
   * Letters are read separately by 0x2e1f0 and do not restart this timer. */
  if(nav>=0 || character==8)m->name_idle=30.f;
  if(!m->name_entry.quit && !m->name_commit){
   m->name_idle-=m->menu_step;
   if(m->name_idle<0){m->name_action=NAME_ATTRACT;m->name_opacity=1;m->name_commit=1;}
  }
  if(!key && !m->script)host_wait(10);
  continue;
 }
 m->name_idle=30.f;
 if(m->page==2){
  int event=key==OS_KEY_LEFT?SR_NAV_LEFT:key==OS_KEY_RIGHT?SR_NAV_RIGHT:
            key==OS_KEY_UP?SR_NAV_UP:key==OS_KEY_DOWN?SR_NAV_DOWN:
            key==OS_KEY_RETURN || key==OS_KEY_KP_ENTER || key==OS_KEY_SPACE?SR_NAV_ENTER:
            key==OS_KEY_ESCAPE?SR_NAV_ESCAPE:-1;
  if(m->setup_editor.editing && (m->setup_editor.phase==0 || m->setup_editor.phase==1) &&
     (event==SR_NAV_LEFT || event==SR_NAV_RIGHT))m->setup_editor.blink_origin=(unsigned)m->menu_ticks;
  int result=sr_setup_editor_event(&m->setup_editor,event);
  sr_menu_audio_play(&m->cues,m->setup_editor.cue);
  m->sel=m->setup_editor.selected;
  if(result){
   if(result==1){m->c->setup=m->setup_editor.draft;sr_profile_setup_store(&k->profile,m->garage.slot);sr_ui_save();}
   m->garage.stage=SR_GARAGE_SLOT;m->garage.action=0;m->page=14;m->sel=m->garage.slot;
  }
  continue;
 }
 if(!key){if(!m->script)host_wait(10);continue;}
 if(m->page==11){
  unsigned event=key==OS_KEY_ESCAPE?32:key==OS_KEY_RETURN || key==OS_KEY_KP_ENTER || key==OS_KEY_SPACE?16:
                 key==OS_KEY_LEFT?4:key==OS_KEY_RIGHT?8:0;
  int action=sr_league_preview_event(&m->league_preview,sr_menu_round(k),event);
  if(action==SR_PREVIEW_LEAGUES && k->link.championship){sr_menu_link_over(m);continue;}
  if(action==SR_PREVIEW_LEAGUES){m->page=10;m->sel=m->league;k->continuing=0;}
  if(action==SR_PREVIEW_GARAGE){
   sr_menu_audio_play(&m->cues,(sr_menu_cue){.sample=13});
   m->page=1;m->sel=m->c->car;m->garage=(sr_garage){0,m->c->car,0,0};
  }
  continue;
 }
 if(m->page==1 || m->page==14 || m->page==15){
  int event=key==OS_KEY_LEFT?SR_NAV_LEFT:key==OS_KEY_RIGHT?SR_NAV_RIGHT:key==OS_KEY_UP?SR_NAV_UP:key==OS_KEY_DOWN?SR_NAV_DOWN:key==OS_KEY_RETURN || key==OS_KEY_KP_ENTER || key==OS_KEY_SPACE?SR_NAV_ENTER:key==OS_KEY_ESCAPE?SR_NAV_ESCAPE:-1;
  if(event>=0){
   sr_menu_cue cue;
   m->garage.car=m->c->car;
   int action=sr_garage_input(&m->garage,m->c->mode,k->profile.fifth[m->c->team],event,&cue);
   m->c->car=m->garage.car;
   sr_menu_audio_play(&m->cues,cue);
   if(action==SR_GARAGE_BACK && k->link.championship){}          /* (0x32477: nothing) */
   else if(action==SR_GARAGE_BACK){m->page=m->c->mode==SR_TIME_ATTACK?9:11;m->sel=0;}
   else if(action==SR_GARAGE_CONFIGURE){sr_profile_setup_select(&k->profile,m->garage.slot);sr_setup_editor_init(&m->setup_editor,&m->c->setup);m->page=2;m->sel=0;}
   else if(action==SR_GARAGE_RACE){sr_profile_setup_select(&k->profile,m->garage.slot);
    if(k->link.championship){sr_ui_save();m->page=SR_MENU_DISPATCH;continue;}      /* (when all are ready: sr_menu_meeting) */
    if(m->c->mode==SR_CHAMPIONSHIP){k->league=m->league;
     /* A league chosen begins, whatever was left of another: the page of the leagues itself takes
      * the round and the points back to nothing (0x383f3, 0x38400), and asks nothing.  Leaving a
      * league that goes on was asked where it is left (LEAVING LEAGUE). */
     if(!k->continuing && !sr_championship_start(&k->profile,m->league,host_chance()|1))continue;k->profile.championship.choice=*m->c;k->profile.championship.car=m->c->car;sr_choice next;if(!sr_championship_next(&k->profile,&next))continue;k->continuing=0;sr_ui_save();if(!sr_ui_launch(next,0))return 1;m->page=SR_MENU_DISPATCH;continue;}
    else {sr_choice next=*m->c;if(m->c->mode==SR_TIME_ATTACK && m->garage.stage==SR_GARAGE_ACTION && m->garage.action==1)next.mode=SR_FREE_DRIVING;sr_ui_save();if(!sr_ui_launch(next,0))return 1;m->page=SR_MENU_DISPATCH;continue;}}
   else {m->page=m->garage.stage==SR_GARAGE_CAR?1:m->garage.stage==SR_GARAGE_SLOT?14:15;m->sel=m->garage.stage==SR_GARAGE_CAR?m->garage.car:m->garage.stage==SR_GARAGE_SLOT?m->garage.slot:m->garage.action;}
  }continue;
 }
 if(m->page==SR_MENU_MULTIPLAYER){
  if(key==OS_KEY_ESCAPE){m->page=0;m->sel=3;k->message[0]=0;}
  else if(key==OS_KEY_UP && m->sel>0)m->sel--;
  else if(key==OS_KEY_DOWN && m->sel<1)m->sel++;
  else if(key==OS_KEY_RETURN || key==OS_KEY_KP_ENTER || key==OS_KEY_SPACE){
   if(m->sel==0){
    k->message[0]=0;
    for(int i=0;i<2;i++){
     m->battle_choices[i]=k->profile.choice;
     m->battle_choices[i].automatic=!k->profile.manual[i];
    }
    m->battle_player=1;m->name_idle=30.f;m->page=17;
    sr_name_init(&m->name_entry,k->profile.name);
   }else if(sr_link_open(&k->link)){k->message[0]=0;m->link_mode=m->link_ready=0;}
   else sr_menu_no_network(m);
  }
  continue;
 }
 if(m->battle_player && key==OS_KEY_ESCAPE && (m->page==12 || m->page==8)){
  if(m->page==12)k->profile.battle_car[m->battle_player-1]=m->c->car;
  sr_ui_save();
  m->battle_player=0;m->page=SR_MENU_MULTIPLAYER;m->sel=0;k->message[0]=0;continue;
 }
 if(m->page==4){
  k->message[0]=0;
  if(key==OS_KEY_ESCAPE){sr_ui_save();m->page=20;m->sel=8;continue;}
  int event=key==OS_KEY_UP?1:key==OS_KEY_DOWN?2:key==OS_KEY_LEFT?4:key==OS_KEY_RIGHT?8:
            key==OS_KEY_RETURN || key==OS_KEY_KP_ENTER || key==OS_KEY_SPACE?16:0;
  int previous=m->records.field;
  unsigned replay=sr_records_event(&m->records,event,k->profile.open_tracks==7,&k->profile.scores);
  if(previous!=m->records.field)m->record_blink_origin=(unsigned)m->menu_ticks-32;
  if(event==16 && m->records.field<4)
   for(int i=0;i<4;i++)sr_ui_put32(k->profile.scores.data+0x58+i*4,m->records.filter[i]);
  if(replay){
   int category=m->records.filter[1]==0?1:m->records.filter[1]==1?0:2;
   int circuit=sr_track_order[m->records.filter[3]];
   int group=sr_score_group(category,circuit,m->records.filter[2],m->records.filter[0]);
   sr_score_row selected;
   if(sr_score_read(&k->profile.scores,group,m->records.row,&selected) &&
      sr_ui_launch_ranked(m->records.filter[2],category,circuit,&selected)){m->page=SR_MENU_DISPATCH;continue;}
   snprintf(k->message,sizeof k->message,"%s",os_own_text_of(OS_TEXT_REPLAY_MISSING));
  }
  continue;
 }
 if(m->page==6 && k->order.choice.mode==SR_CHAMPIONSHIP){
  if(key==OS_KEY_RETURN || key==OS_KEY_KP_ENTER || key==OS_KEY_SPACE){
   k->result=0;m->sel=0;m->league=sr_ui_championship(k)->league;
   if(k->link.championship){                      /* (no prize: 0x390ed) */
    m->page=k->link.league.now.round<sr_league[m->league][0]?11:sr_link_league_rank(&k->link,k->link.me)?19:18;
    if(m->page==11)m->c->track=sr_track_order[k->link.league.now.round]+1;       /* (the map shown) */
    m->link_ready=0;
    continue;
   }
   if(k->profile.championship.active){
    sr_choice next;sr_championship_next(&k->profile,&next);*m->c=next;
    k->continuing=1;m->page=11;
   }else if(k->champ_status==2){
    if(!sr_championship_collect_prize(&k->profile))return 1;
    if(!sr_ui_save()){
     k->result=1;k->profile.championship.prize_pending=1;
     snprintf(k->message,sizeof k->message,"%s",os_own_text_of(OS_TEXT_NOT_SAVED));
     continue;
    }
    m->page=18;
   }else m->page=19;
  }
  continue;
 }
 if(m->page==18 || m->page==19){
  if(key==OS_KEY_RETURN || key==OS_KEY_KP_ENTER || key==OS_KEY_SPACE){
   if(k->link.championship){sr_menu_link_over(m);continue;}
   k->result=0;k->continuing=0;m->page=10;m->sel=m->league=k->profile.championship.league;
  }
  continue;
 }
 if(key==OS_KEY_ESCAPE){if(m->page==8 || m->page==9 || m->page==12)sr_ui_save();if(m->page==0){m->page=17;m->name_return=0;sr_name_init(&m->name_entry,k->profile.name);continue;}if(m->page==20){m->page=0;m->sel=4;}else if(m->page==9){m->page=0;m->sel=SR_TIME_ATTACK;}else if(m->page==12){m->page=m->c->mode==SR_TIME_ATTACK?9:8;m->sel=0;}else if(m->page==13){m->page=12;m->sel=m->c->car;}else if(m->page==2){sr_profile_setup_select(&k->profile,m->garage.slot);m->page=15;m->sel=m->garage.action;}else{m->page=0;m->sel=0;}k->result=0;continue;}
 if((m->page==8 || m->page==9) && (key==OS_KEY_UP || key==OS_KEY_DOWN || key==OS_KEY_LEFT || key==OS_KEY_RIGHT)){
  int direction=0;
  if(m->page==8)direction=(key==OS_KEY_DOWN)-(key==OS_KEY_UP);
  else if(sr_map_phase==1)direction=(key==OS_KEY_RIGHT)-(key==OS_KEY_LEFT);
  if(direction && m->sel+direction>=0 && m->sel+direction<m->n){
   sr_menu_audio_play(&m->cues,(sr_menu_cue){.sample=m->page==8?0:12});
   m->sel+=direction;if(!k->link.started)k->profile.circuit_slot=m->sel;
  }
  continue;
 }
 if(m->page==0 && m->menu_audio){
  /* STARTL 0x30a23, 0x30a53 and 0x30aa6. Vertical host navigation
   * selects the same previous or next icon as the horizontal controls. */
  if(key==OS_KEY_LEFT || key==OS_KEY_RIGHT || key==OS_KEY_UP || key==OS_KEY_DOWN)
   sr_menu_audio_play(&m->cues,(sr_menu_cue){5,0,1});
  else if(key==OS_KEY_RETURN || key==OS_KEY_KP_ENTER || key==OS_KEY_SPACE)
   sr_menu_audio_play(&m->cues,(sr_menu_cue){7,22050,1});
 }
 if(m->page==0 && key>='a' && key<='z'){sr_menu_letter(m,key);continue;}
 if(m->page==0 && (key==OS_KEY_LEFT || key==OS_KEY_RIGHT)){
  m->sel=(m->sel+(key==OS_KEY_RIGHT?1:-1)+m->n)%m->n;continue;
 }
 if((m->page==10 || m->page==12 || m->page==20) && (key==OS_KEY_UP || key==OS_KEY_DOWN)){
  int next=m->sel+(key==OS_KEY_DOWN?1:-1);
  if(m->page==20 && next==1 && !detail_in_menu())next+=next-m->sel;      /* (a frontend that cannot be told of a choice: no DETAIL line, common/detail.h) */
  int last=m->page==10?sr_menu_open_league(k):m->n-1;
  if(next>=0 && next<=last){
   m->sel=next;
   sr_menu_audio_play(&m->cues,(sr_menu_cue){.sample=m->page==10?0:m->page==12?4:10});
  }
  continue;
 }
 if(m->page==13 && (key==OS_KEY_UP || key==OS_KEY_DOWN)){
  int transmission=key==OS_KEY_UP?0:1;
  if(transmission!=m->sel)sr_menu_audio_play(&m->cues,(sr_menu_cue){.sample=0});
  m->sel=transmission;k->profile.manual[m->battle_player==2]=m->sel;
  if(m->battle_player)m->c->automatic=m->sel==0;
  continue;
 }
 if(key==OS_KEY_UP){m->sel=m->sel>0?m->sel-1:m->page==0?m->n-1:0;continue;}if(key==OS_KEY_DOWN){m->sel=m->sel<m->n-1?m->sel+1:m->page==0?0:m->n-1;continue;}
 int step=key==OS_KEY_LEFT?-1:key==OS_KEY_RIGHT?1:0,enter=key==OS_KEY_RETURN||key==OS_KEY_KP_ENTER||key==OS_KEY_SPACE;
 if(m->page==0 && enter){if(m->sel<3){m->c->mode=m->sel;m->page=m->sel==SR_ARCADE?8:m->sel==SR_CHAMPIONSHIP?10:9;m->sel=0;}else if(m->sel==3){m->page=SR_MENU_MULTIPLAYER;m->sel=0;k->message[0]=0;}else{m->page=20;m->sel=0;}}
 else if(m->page==8 && m->battle_player && enter){
  sr_menu_audio_play(&m->cues,(sr_menu_cue){.sample=2});
  if(!sr_battle_prepare(&k->profile,&k->battle))return 1;
  sr_ui_save();
  if(getenv("OS_RALLY_NAME_TRACE"))
   printf("Rally Battle grid: entrants=%d track=%d cars=%d,%d automatic=%d,%d mode=%x\n",
          k->battle.count,k->battle.track,k->battle.models[0],k->battle.models[1],
          k->battle.automatic[0],k->battle.automatic[1],k->battle.mode);
  if(!sr_ui_battle_launch(k))return 1;
  m->page=SR_MENU_DISPATCH;continue;
 }
 else if((m->page==8 || m->page==9) && enter){
  sr_menu_audio_play(&m->cues,(sr_menu_cue){.sample=m->page==8?2:13});
  m->c->track=sr_track_order[m->sel]+1;m->page=m->page==9?1:12;m->sel=m->c->car;m->garage=(sr_garage){0,m->c->car,0,0};sr_ui_save();}
 else if(m->page==10 && enter){if(m->sel>sr_menu_open_league(k)){snprintf(k->message,sizeof k->message,"%s",os_own_text_of(OS_TEXT_LEAGUE_LOCKED));continue;}sr_menu_audio_play(&m->cues,(sr_menu_cue){.sample=6});m->league=m->sel;m->c->track=sr_track_order[0]+1;m->page=11;m->sel=0;if(k->link.championship)sr_link_league_start(&k->link,m->league);}
 else if(m->page==12 && enter){sr_menu_audio_play(&m->cues,(sr_menu_cue){.sample=3});m->c->car=m->sel;m->page=13;m->sel=k->profile.manual[m->battle_player==2];if(!m->battle_player)sr_ui_save();}
 else if(m->page==13 && enter && m->battle_player){
  m->c->automatic=m->sel==0;
  k->profile.battle_car[m->battle_player-1]=m->c->car;sr_ui_save();
  if(m->battle_player==1){m->battle_player=2;m->page=12;m->sel=m->battle_choices[1].car;}
  else {m->battle_player=1;m->page=8;m->sel=0;}
 }
 else if(m->page==13 && enter){
  sr_menu_audio_play(&m->cues,(sr_menu_cue){.sample=3});
  sr_ui_save();
  if(k->link.started){m->page=SR_MENU_DISPATCH;continue;}      /* (when all have chosen: sr_menu_meeting) */
  sr_choice race=*m->c;race.automatic=m->sel==0;if(!sr_ui_launch(race,0))return 1;m->page=SR_MENU_DISPATCH;continue;
 }
 else if(m->page==16){if(step || (enter && m->sel<6)){int d=step?step:1;if(m->sel==0){m->c->team=(m->c->team+d+4)%4;if(m->c->car==4 && !k->profile.fifth[m->c->team])m->c->car=0;}if(m->sel==1)m->c->car=(m->c->car+d+5)%5;if(m->sel==2){if(m->c->mode==SR_CHAMPIONSHIP)m->league=(m->league+d+4)%4;else{int at=0;while(at<7 && sr_track_order[at]+1!=m->c->track)at++;at=(at+d+k->profile.open_tracks)%k->profile.open_tracks;m->c->track=sr_track_order[at]+1;}}if(m->sel==3 && m->c->mode!=SR_CHAMPIONSHIP)m->c->condition=(m->c->condition+d+3)%3;if(m->sel==4 && m->c->mode!=SR_CHAMPIONSHIP){int at=0;while(at<4 && m->lap_values[at]!=m->c->laps)at++;m->c->laps=m->lap_values[(at+d+4)%4];}if(m->sel==5)m->c->automatic=!m->c->automatic;sr_ui_save();}
  else if(enter && m->sel==6){m->garage=(sr_garage){SR_GARAGE_ACTION,m->c->car,1,1};sr_profile_setup_store(&k->profile,1);sr_setup_editor_init(&m->setup_editor,&m->c->setup);m->page=2;m->sel=0;}else if(enter && m->sel==8){m->page=0;m->sel=0;}else if(enter && m->sel==7){if((m->c->car==4 && !k->profile.fifth[m->c->team]) || (m->c->mode==SR_CHAMPIONSHIP && m->league>k->profile.open_league)){snprintf(k->message,sizeof k->message,"%s",os_own_text_of(OS_TEXT_LEAGUE_LOCKED));continue;}if(m->c->mode==SR_CHAMPIONSHIP){k->league=m->league;if(sr_championship_start(&k->profile,m->league,host_chance()|1)){sr_choice next;sr_championship_next(&k->profile,&next);sr_ui_save();if(!sr_ui_launch(next,0))return 1;m->page=SR_MENU_DISPATCH;continue;}}else{sr_ui_save();if(!sr_ui_launch(*m->c,0))return 1;m->page=SR_MENU_DISPATCH;continue;}}}

 else if(m->page==3){if((step||enter) && m->sel==0){m->c->music=!m->c->music;if(m->menu_audio)sr_cd_song(m->c->music?3:0,1);}if((step||enter) && m->sel==1)m->c->difficulty=(m->c->difficulty+(step?step:1)+3)%3;if(enter && m->sel==2 && k->profile.championship.active){sr_choice next;if(sr_championship_next(&k->profile,&next)){k->result=0;k->continuing=1;*m->c=next;m->league=k->profile.championship.league;m->page=11;m->sel=0;}}if(enter && m->sel==3){m->page=5;m->sel=0;}if(enter && m->sel==4){m->page=17;m->sel=27;m->name_return=3;sr_name_init(&m->name_entry,k->profile.name);}if(enter && m->sel==5){m->page=16;m->sel=0;}if(enter && m->sel==6){sr_ui_save();m->page=0;m->sel=3;}if(enter && m->sel==7){sr_menu_launcher();return 0;}}
 else if(m->page==20 && enter){
  sr_menu_audio_play(&m->cues,(sr_menu_cue){.sample=m->sel==8?13:12});
  if(m->sel==8){if(enter){m->page=4;m->sel=0;}continue;}
  const int d=1;
  switch(m->sel){
   case 0:m->c->automatic=!m->c->automatic;break;
   case 1:m->c->detail=detail_own(detail_menu_turn(d,0));break;
   case 2:{int i=0;while(i<3 && m->lap_values[i]!=m->c->laps)i++;m->c->laps=m->lap_values[(i+d+4)%4];break;}
   case 3:m->c->difficulty=(m->c->difficulty-d+3)%3;break;
   case 4:k->profile.battle_opponents=!k->profile.battle_opponents;break;
   case 5:m->c->hide_ghost=!m->c->hide_ghost;break;
   case 6:m->c->disable_damage=!m->c->disable_damage;break;
   case 7:m->c->music=!m->c->music;if(m->menu_audio)sr_cd_song(m->c->music?3:0,1);break;
  }
  sr_ui_save();
 }

 else if(m->page==5 && enter){if(m->sel==7){m->page=3;m->sel=3;}else{sr_replay_info info;if(!sr_ui_replay_inspect(m->sel+1,&info)){snprintf(k->message,sizeof k->message,"%s",os_own_text_of(OS_TEXT_REPLAY_MISSING));continue;}k->result=0;if(!sr_ui_launch_private(&info))return 1;m->page=SR_MENU_DISPATCH;continue;}}
 else if(m->page==6 && enter){if(m->sel==1){sr_replay_info info;if(sr_ui_replay_inspect(k->order.choice.track,&info)){if(!sr_ui_launch_private(&info))return 1;m->page=SR_MENU_DISPATCH;continue;}snprintf(k->message,sizeof k->message,"%s",os_own_text_of(OS_TEXT_REPLAY_MISSING));}else{k->result=0;m->page=0;m->sel=0;}}
 }while(0);
 return SR_MENU_ROUND;
}

/* THE STEP (engine/flow.h): the pieces in their order, as far as the next picture.  A menu
   without a screen (a test's) is a turn with no picture. */
static os_step_next sr_menu_step(void *state,int *code)
{
 sr_menu_state *m=state;
 for(;;){
  int answer;
  switch(m->stage){
  case SR_MENU_TURN:       answer=sr_menu_turn(m);break;
  case SR_MENU_CLEARING:   answer=sr_menu_clearing(m);break;
  case SR_MENU_CLEARED:    answer=sr_menu_cleared(m);break;
  case SR_MENU_NAME_FADE:  answer=sr_menu_name_fade(m);break;
  case SR_MENU_NAME_FADED: answer=sr_menu_name_faded(m);break;
  case SR_MENU_NAME_GONE:  answer=sr_menu_name_gone(m);break;
  case SR_MENU_DRAW:       answer=sr_menu_draw(m);break;
  case SR_MENU_LEFT:       answer=sr_menu_left(m);break;
  case SR_MENU_WHITE:      answer=sr_menu_white(m);break;
  case SR_MENU_MEET:       answer=sr_menu_meeting(m);break;
  default:                 answer=sr_menu_keys(m);break;
  }
  if(answer==SR_MENU_GO)continue;
  if(answer==SR_MENU_PICTURE)return OS_STEP_PICTURE;
  if(answer==SR_MENU_ROUND){
   m->stage=SR_MENU_TURN;
   if(!m->shown)return OS_STEP_ON;
   continue;
  }
  if(m->k->link.open && !m->k->link.racing)sr_link_leave(&m->k->link);
  *code=answer;
  return OS_STEP_OVER;
 }
}

/*
 * THE MENU'S STATE (engine/state.h).
 *
 * Ahead of the lists that the reading of a room or of a library sets (the lens, the palette, the
 * materials' clocks): what the menu has read of the game's files -- the room, the banks of
 * models with their material libraries, the page's picture -- each by what it is, and read
 * again where the state has other things than are in hand (sr_menu_things_state_list).
 *
 * After them the menu's record whole.  It names four things outside itself: the kept record and
 * the tests' script, which the beginning gives, the page's picture, which the list above has
 * read, and the choices being made, which are in the kept record or in this one.
 */
static sr_menu_state *sr_menu_now;         /* (the record is the flow's; this is for the lists) */
void sr_menu_things_state_list(os_state *io)
{
 sr_menu_state *m=sr_menu_now;
 unsigned none=0;
 int32_t there=m!=NULL;
 os_state_number(io,&there);
 if(os_state_reading(io) && there!=(m!=NULL)){os_state_cannot(io,"The state is of another part of the game than the one begun for it.");return;}
 sr_menu_room_things_state(io);
 sr_menu_banks_state(io,m?&m->geometry_banks:&none);
 int32_t owner=m?m->background.owner:-1,picture=m && m->background.picture.pixels;
 os_state_number(io,&owner);os_state_number(io,&picture);
 if(os_state_reading(io) && m && (owner!=m->background.owner || picture!=(m->background.picture.pixels!=NULL))){
  free(m->background.picture.pixels);
  m->background.picture.pixels=NULL;
  m->background.owner=owner;
  if(picture && !sr_menu_background_load(&m->background))os_state_cannot(io,"The menu's picture could not be read again.");
 }
}
void sr_menu_state_list(os_state *io)
{
 static const size_t outside[]={offsetof(sr_menu_state,k),offsetof(sr_menu_state,script),
                                offsetof(sr_menu_state,background)+offsetof(sr_menu_bkk,picture)+offsetof(sr_bkk,pixels),
                                offsetof(sr_menu_state,c)};
 sr_menu_state *m=sr_menu_now;
 int32_t choice=!m || !m->c?0:m->c==&m->k->profile.choice?1:m->c==&m->battle_choices[0]?2:m->c==&m->battle_choices[1]?3:4;
 if(m)os_state_outside(io,m,sizeof *m,outside,sizeof outside/sizeof *outside);
 else os_state_pass(io,NULL,sizeof *m);
 os_state_number(io,&choice);
 if(m && os_state_reading(io))
  m->c=choice==1?&m->k->profile.choice:choice==2?&m->battle_choices[0]:choice==3?&m->battle_choices[1]:choice==4?&m->previous_choice:NULL;
 if(os_renderer()){                      /* (the room of the largest picture always, as picture_state_list) */
  const size_t pixels=fb?(size_t)FB_W*FB_H:0;
  os_state_planes(io,m && m->name_commit?name_front:NULL,pixels,sizeof *fb);
  os_state_pass(io,NULL,((size_t)FB_MAXW*FB_MAXH-pixels)*sizeof *fb);
 }
}

/* a part of Rally: its menu.  It goes by steps. */
int sr_menu(void)
{
 sr_ui_state*k=sr_ui_state_get();if(!k)return 1;int after_ranked=k->dos_replay.count!=0;
 k->dos_replay=(sr_dos_playback){0};k->order.from_menu=0;k->order.replay=0;
 if(k->unsaved){k->unsaved=0;sr_ui_save();}      /* (0x2fcd4: CHOICE.DAT is written after every race, the attract one too) */
 if(!k->variant_set){k->renderer=os_renderer();k->highcolor=os_highcolor();k->variant_set=1;}
 /* Existing page fixtures start at their named page. Interactive entry and
  * the full-route script both pass through the original demo callback. */
 int page_fixture=getenv("OS_RALLY_MENU_SHOT") ||
     (getenv("OS_RALLY_MENU_SCRIPT") && !getenv("OS_RALLY_ATTRACT_TRACE"));
 if(!k->startup_seen && !page_fixture)return sr_ui_attract_launch(k)?0:1;
 sr_menu_state *m=calloc(1,sizeof *m);if(!m)return 1;
 sr_menu_now=m;
 m->k=k;
 m->name_idle=30.f;
 /* The -1 request returns from 0x23670 to the High Scores callback at 0x2fff5. */
 m->page=after_ranked?4:k->name_needed?17:k->result?6:0;m->league=k->league;memcpy(m->lap_values,(int[4]){1,3,5,10},sizeof m->lap_values);m->garage=(sr_garage){0,k->profile.choice.car,0,0};sr_name_init(&m->name_entry,k->profile.name);
 if(k->profile.championship.prize_pending && !k->link.championship){
  k->order.choice.mode=SR_CHAMPIONSHIP;k->champ_status=2;k->result=1;
  if(m->page==17)m->name_return=6;
  else m->page=6;
 }
 /* STARTL 0x134968 is zero in single player, one or two in Battle Mode. */
 m->battle_player=k->name_player_after_demo;
 k->name_player_after_demo=0;
 m->battle_choices[0]=m->battle_choices[1]=k->profile.choice;
 for(int i=0;i<2;i++)m->battle_choices[i].automatic=!k->profile.manual[i];
 if(m->battle_player==2)sr_name_init(&m->name_entry,k->profile.second_name);
 if(page_fixture && !k->script_at && m->page==0 && getenv("OS_RALLY_UTILITY_FIXTURE"))m->page=3;
 if(k->return_to_circuit){
  if(k->battle_active)m->battle_player=1;
  m->page=8;
  while(m->sel+1<k->profile.open_tracks && sr_track_order[m->sel]+1!=k->order.choice.track)m->sel++;
  k->profile.circuit_slot=m->sel;
  k->return_to_circuit=0;
 }
 if(k->return_to_garage){
  m->page=1;m->sel=m->garage.car;k->return_to_garage=0;
 }
 if(k->return_to_multiplayer || k->link.championship){
  const char *keys=getenv("OS_RALLY_MENU_SCRIPT"),*bar=keys?strchr(keys+k->script_at,'|'):NULL;
  if(bar)k->script_at=(size_t)(bar-keys)+1;
 }
 if(k->return_to_multiplayer){
  m->page=SR_MENU_MULTIPLAYER;m->sel=0;m->battle_player=0;k->return_to_multiplayer=0;
 }
 k->battle_active=0;
 fb=malloc(sizeof *fb*FB_MAXW*(FB_MAXH+TALL_ROWS));if(!fb)return 1;
 memset(sr_strings,0,sizeof sr_strings);sr_load_local_text("build/dec/LOCAL/STRINGS.TXT",sr_strings,260);
 g_fnt_file="build/dec/GRAF2/MENUL.FNT";g_spr_file="build/dec/GRAF2/MENUL.SPR";hud_load_format(1);if(!g_nfont)return 1;
 m->shot=getenv("OS_RALLY_MENU_SHOT")!=NULL;m->headless=getenv("OS_RALLY_MENU_SCRIPT") && host_no_screen_asked();
 if(!m->shot && !m->headless){if(!host_window())os_fail(NULL);if(!host_window_there())return 1;m->shown=host_picture(FB_W,FB_H);if(!m->shown)return 1;host_title("OpenScreamer - Screamer Rally - Menu");}
 controls_init(NULL);controls_rally_menu_bindings(1);controls_menu_mode(1);controls_start_back(OS_KEY_RETURN,OS_KEY_ESCAPE);
 m->script=getenv("OS_RALLY_MENU_SCRIPT");
 m->menu_audio=!m->shot && (!m->script || getenv("OS_SNDWAV"));
 m->cues=(sr_menu_audio){m->menu_audio,-1,-1};
 if(m->menu_audio){
  snd_init_rally("build/dec/SOUND");
  for(int i=0;i<128;i++)sr_sound[i].sample=-1;
  sr_audio_table("build/dec/SOUND/MENU.DTR");
  snd_masters(k->volume[1]/32767.f,1);
  sr_cd_volume(k->volume[0]);
  sr_cd_song(k->profile.choice.music?k->menu_cd_track:0,1);
 }
 if(getenv("OS_RALLY_ATTRACT_TRACE"))printf("Rally frontend: page=%d next_demo=%u\n",m->page,sr_ui_attract_index(k));
 m->menu_height=FB_H;
 m->background=(sr_menu_bkk){.owner=-1};
 m->resource_page=-1;
 m->previous_page=m->selector_player=m->trace_player=m->trace_quit=-1;
 m->league_preview=(sr_league_preview){0,1};
 (void)sr_menu_detail(m);
 m->previous_choice=k->profile.choice;
 m->last_player=m->battle_player;
 m->sprite_page=m->sprite_selection=-1;
 m->picture_x=120;
 m->menu_ticks=m->script || m->shot?0:host_ms()/10;m->clock_first=1;

 os_flow_steps(sr_menu_step,m);
 return 0;
}
