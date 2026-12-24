#include <SDL.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/player_input.h"
#include "engine/render_format.h"
#include "host/port.h"
#include "host/sdl/controls.h"
#include "host/sdl/window.h"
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

enum { RALLY_MENU_MULTIPLAYER = 21, RALLY_MENU_DISPATCH = 22 };

/* Rally standalone frontend: original localized text, fonts and BKK artwork,
 * native input/navigation and typed persistent state. No converted x86 UI. */
rally_text_line rally_strings[260];
static const char*rally_label(int i,const char*fallback){return i>=0 && i<260 && rally_strings[i][0]?rally_strings[i]:fallback;}
static const char*rally_tracks[7]={"WALES","SWEDEN","CHINA","CANADA","ITALY","ARIZONA","STADIUM"};
static const char*rally_teams[4]={"CONDOR","ANGELS","WASP","ZEUS"};
/* Bank 4 belongs to the original page callback. Pages within the same
 * callback (car and transmission, or report and prize) keep the bitmap. */
static int rally_menu_scene_id(int page);
typedef struct {
 rally_bkk picture;
 int owner;
} rally_menu_bkk;

static int rally_menu_background(rally_menu_bkk *bank,int page)
{
 int owner=rally_menu_scene_id(page);
 if(bank->owner!=owner){
  free(bank->picture.pixels);
  bank->picture=(rally_bkk){0};
  bank->owner=owner;
 }
 /* STARTL 0x30610, 0x31ff4 and 0x333dc use the room sky. */
 if(owner==0 || owner==1 || owner==2)return 1;
 if(!bank->picture.pixels){
  const char *name;
  switch(owner){
   case 20: name="BKG_5";break;
   case 4: name="HISCORE";break;
   case 8: case 12: name="BKG_2";break;
   case 10: name="BKG_3";break;
   case 6: case 9: case 11: case RALLY_MENU_MULTIPLAYER: name="BKG_4";break;
   default: name="BKG_1";break;
  }
  char file[96];
  snprintf(file,sizeof file,"build/dec/GRAF2/%s%c.BKK",name,g_s==2?'H':'L');
  if(!rally_bkk_load(&bank->picture,file))return 0;
 }
 rally_bkk_draw(&bank->picture);
 return 1;
}
static void rally_menu_row(int y,const char*text,int selected)
{
 if(selected){int top=y*SY,bottom=(y+12)*SY;for(int r=top;r<bottom && r<FB_H;r++)for(int x=18*g_s;x<FB_W-18*g_s;x++)fb[r*FB_W+x]=os_pixel565(0x1082);}
 hud_text(24,y,text,3,selected?1:3,1);
}
static void rally_menu_setup_draw(int kind,int id,int x,int y)
{
 if(kind==RALLY_SETUP_CENTRE)s2_sprite_centred(y,id);
 else if(kind==RALLY_SETUP_SPRITE)hud_sprite_px(x,y,id);
 else{
  int native=g_hud_native;g_hud_native=1;
  s2_text(x,y,rally_strings[id],2,1,2*g_s);
  g_hud_native=native;
 }
}
static void rally_menu_option_text(void *context,int x,int y,int string,int font,int colour)
{
 (void)context;
 s2_text(x,y,string<0?":":rally_strings[string],font,colour,2);
}
static void rally_menu_clock(char*out,size_t n,uint32_t ms){if(!ms)snprintf(out,n,"--:--.--");else snprintf(out,n,"%02u:%02u.%02u",ms/60000,ms/1000%60,ms/10%100);}
/* These three garage selections belong to the same original page. */
static int rally_menu_scene_id(int page)
{
 return page==13?12:page==14 || page==15?1:page==18 || page==19?6:page;
}

static void rally_menu_label_centred(int x,int y,int width,int label,int font,int colour,int spacing);
/* STARTL 0x32de6..0x33235, after the heading. */
static void rally_garage_panel_draw(const rally_garage *garage,const rally_profile *profile,const rally_choice *choice,int banner,unsigned ticks)
{
 int slots=garage->car<4;
 s2_sprite_centred(banner,94+garage->car);
 if(!garage->stage)return;
 if(slots){
  rally_hud_shade(100,84,120,68);
  for(int i=0,y=88;i<5;i++,y+=g_font[2].height){
   int lit=i==garage->slot && ((ticks&63)<32 || garage->stage==RALLY_GARAGE_ACTION);
   s2_text_centred(y,rally_strings[33+i],lit?3:2,lit?3:1,2);
  }
  if(garage->slot){
   const rally_car_setup *s=&profile->setups[choice->team][garage->car][garage->slot-1];
   const int icon[6][3]={{273,76,123+s->steering},{301,76,123+s->brake_balance},{273,108,128+s->tyre},
                         {301,108,123+s->gearing},{273,140,123+s->front_spring},{301,140,123+s->rear_spring}};
   hud_sprite_px(255*g_s,53*g_s,99);
   for(int i=0;i<6;i++)hud_sprite_px(icon[i][0]*g_s,icon[i][1]*g_s,icon[i][2]);
  }
 }
 if(garage->stage!=RALLY_GARAGE_ACTION)return;
 int attack=choice->mode==RALLY_TIME_ATTACK,three=attack && slots && garage->slot;
 int count=three?3:2,width=three?106:160;
 int label[3]={attack?89:38,attack?90:39,39};
 for(int i=0;i<count;i++){
  int lit=i==garage->action && !(ticks&32);
  rally_menu_label_centred(i*width,155,width,label[i],lit?3:2,lit?3:1,2*g_s);
 }
}

static void rally_present_menu(SDL_Renderer *renderer,SDL_Texture *texture,const os_pixel *pixels)
{
 show_pixels(texture,pixels,FB_H);
 SDL_RenderClear(renderer);
 SDL_RenderCopy(renderer,texture,NULL,NULL);
 SDL_RenderPresent(renderer);
}

/* STARTL 0x2d414 presents one cleared page. STRT3FX 0x3e534
 * clears and swaps twice to leave both Voodoo buffers black. */
static void rally_menu_clear_pages(SDL_Renderer *renderer,SDL_Texture *texture)
{
 os_pixels_fill(fb,os_pixel565(0),(size_t)FB_W*FB_H);
 if(texture){
  rally_present_menu(renderer,texture,fb);
  if(os_renderer())rally_present_menu(renderer,texture,fb);
 }
}

enum { RALLY_FADE_BLACK,RALLY_FADE_WHITE,RALLY_CLEAR_WHITE };
static const os_pixel *rally_faded_menu(int operation,float opacity)
{
 static os_pixel shaded[FB_MAXW*(FB_MAXH+TALL_ROWS)];
 size_t count=(size_t)FB_W*FB_H;
 int level=rally_menu_fade_level(opacity);
 if(os_renderer()){
  static uint32_t pixels[FB_MAXW*(FB_MAXH+TALL_ROWS)];
  size_t bytes=count*sizeof *pixels;
  glide_prepare_target();
  for(size_t i=0;i<count;i++)pixels[i]=os_pixel_rgb(fb[i],g_pal);
  if(os_3dfx_profile(g_glide,OS_3DFX_PROFILE_RALLY) ||
     os_3dfx_begin(g_glide,pixels,bytes) || (operation==RALLY_CLEAR_WHITE?os_3dfx_rally_menu_clear_white(g_glide):
      os_3dfx_rally_menu_fade(g_glide,operation==RALLY_FADE_WHITE,level)) ||
     os_3dfx_end(g_glide,pixels,bytes))glide_fail("cannot draw Rally menu fade");
  for(size_t i=0;i<count;i++)shaded[i]=os_pixel565(os_pack565(pixels[i]));
  /* STRT3FX 0x54bab..0x54bbd erases the last scanline before the swap. */
  os_pixels_fill(shaded+count-FB_W,os_pixel565(0),FB_W);
 }else{
  uint16_t rb[32],green[64];
  rally_menu_fade_channels(level,operation==RALLY_FADE_WHITE,rb,green);
  for(size_t i=0;i<count;i++){
   uint16_t pixel=os_pack565(os_pixel_rgb(fb[i],g_pal));
   shaded[i]=os_pixel565((uint16_t)((rb[pixel>>11]<<11)|green[(pixel>>5)&63]|rb[pixel&31]));
  }
 }
 return shaded;
}

static void rally_menu_launcher(void)
{
 rally_ui_save();
 rally_ui->name_player_after_demo=0;
 rally_ui->startup_seen=0;
 rally_ui->random_state=1;
 rally_ui->variant_set=0;
 os_return_to_launcher();
}
/* RGB565 shade tables used by the software menu. STRT3FX uses black
 * with constant alpha 0x60 and ONE_MINUS_SRC_ALPHA for the destination. */
static void rally_league_preview_shade(int glide)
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

static void rally_menu_label_centred(int x,int y,int width,int label,int font,int colour,int spacing)
{
 const char *text=rally_strings[label];
 int native=g_hud_native,race_text=g_rally_race_text;
 g_hud_native=1;
 g_rally_race_text=1;
 int logical_width=s2_text_wide(text,font,spacing)/g_s;
 int left=(x+((width-logical_width)>>1))*g_s;
 s2_text(left,y*g_s,text,font,colour,spacing);
 g_rally_race_text=race_text;
 g_hud_native=native;
}

int rally_menu(void)
{
 rally_ui_state*k=rally_ui_state_get();if(!k)return 1;int after_ranked=k->dos_replay.count!=0;
 k->dos_replay=(rally_dos_playback){0};k->from_menu=0;k->replaying=0;
 if(!k->variant_set){k->renderer=os_renderer();k->highcolor=os_highcolor();k->variant_set=1;}
 /* Existing page fixtures start at their named page. Interactive entry and
  * the full-route script both pass through the original demo callback. */
 int page_fixture=getenv("OS_RALLY_MENU_SHOT") ||
     (getenv("OS_RALLY_MENU_SCRIPT") && !getenv("OS_RALLY_ATTRACT_TRACE"));
 if(!k->startup_seen && !page_fixture)return rally_ui_attract_launch(k)?0:1;
 float name_idle=30.f;
 /* The -1 request returns from 0x23670 to the High Scores callback at 0x2fff5. */
 int page=after_ranked?4:k->name_needed?17:k->result?6:0,sel=0,league=k->league,edit=0;int lap_values[4]={1,3,5,10};rally_garage garage={0,k->profile.choice.car,0,0};rally_name_entry name_entry;rally_name_init(&name_entry,k->profile.name);int name_return=0,name_commit=0;rally_setup_editor setup_editor={0};
 if(k->profile.championship.prize_pending){
  k->race.mode=RALLY_CHAMPIONSHIP;k->champ_status=2;k->result=1;
  if(page==17)name_return=6;
  else page=6;
 }
 /* STARTL 0x134968 is zero in single player, one or two in Battle Mode. */
 int battle_player=k->name_player_after_demo;
 k->name_player_after_demo=0;
 rally_choice battle_choices[2]={k->profile.choice,k->profile.choice};
 for(int i=0;i<2;i++)battle_choices[i].automatic=!k->profile.manual[i];
 if(battle_player==2)rally_name_init(&name_entry,k->profile.second_name);
 if(page_fixture && !k->script_at && page==0 && getenv("OS_RALLY_UTILITY_FIXTURE"))page=3;
 if(k->return_to_circuit){
  if(k->battle_active)battle_player=1;
  page=8;
  while(sel+1<k->profile.open_tracks && rally_track_order[sel]+1!=k->race.track)sel++;
  k->profile.circuit_slot=sel;
  k->return_to_circuit=0;
 }
 if(k->return_to_garage){
  page=1;sel=garage.car;k->return_to_garage=0;
 }
 if(k->return_to_multiplayer){
  page=RALLY_MENU_MULTIPLAYER;sel=0;battle_player=0;k->return_to_multiplayer=0;
 }
 k->battle_active=0;
 fb=malloc(sizeof *fb*FB_MAXW*(FB_MAXH+TALL_ROWS));if(!fb)return 1;
 memset(rally_strings,0,sizeof rally_strings);rally_load_local_text("build/dec/LOCAL/STRINGS.TXT",rally_strings,260);
 g_fnt_file="build/dec/GRAF2/MENUL.FNT";g_spr_file="build/dec/GRAF2/MENUL.SPR";hud_load_format(1);if(!g_nfont)return 1;
 SDL_Renderer*ren=NULL;SDL_Window*win=NULL;SDL_Texture*tex=NULL;
 int shot=getenv("OS_RALLY_MENU_SHOT")!=NULL;int headless=getenv("OS_RALLY_MENU_SCRIPT") && getenv("SDL_VIDEODRIVER") && !strcmp(getenv("SDL_VIDEODRIVER"),"dummy");
 if(!shot && !headless){win=sys_window(&ren);if(!win||!ren)return 1;tex=sys_texture(FB_W,FB_H);if(!tex)return 1;SDL_SetWindowTitle(win,"OpenScreamer - Screamer Rally - Menu");}
 controls_init(NULL);controls_rally_menu_bindings(1);controls_menu_mode(1);controls_start_back(SDLK_RETURN,SDLK_ESCAPE);
 const char*script=getenv("OS_RALLY_MENU_SCRIPT");
 int menu_audio=!shot && (!script || getenv("OS_SNDWAV"));
 rally_menu_audio cues={menu_audio,-1,-1};
 if(menu_audio){
  snd_init_rally("build/dec/SOUND");
  for(int i=0;i<128;i++)rally_sound[i].sample=-1;
  rally_audio_table("build/dec/SOUND/MENU.DTR");
  if(!rally_audio_registered){atexit(snd_close);rally_audio_registered=1;}
  snd_masters(k->volume[1]/32767.f,1);
  rally_cd_volume(k->volume[0]);
  rally_cd_request(k->profile.choice.music && !k->cd_tray_open?k->menu_cd_track:0,1);
 }
 rally_record_page records;unsigned record_blink_origin=0;Uint64 connection_until=0;
 if(getenv("OS_RALLY_ATTRACT_TRACE"))printf("Rally frontend: page=%d next_demo=%u\n",page,rally_ui_attract_index(k));
 const int menu_height=FB_H;
 rally_menu_bkk background={.owner=-1};
 unsigned geometry_banks=0;
 int resource_page=-1,reenter_resources=0;
 int previous_page=-1,selector_player=-1,trace_player=-1,trace_quit=-1;
 rally_league_preview league_preview={0,1};
 int previous_selection=0;
 rally_choice previous_choice=k->profile.choice;
 float exit_opacity=0,name_opacity=0;
 static os_pixel name_front[FB_MAXW*(FB_MAXH+TALL_ROWS)];
 int last_player=battle_player;
 enum { NAME_ACCEPT,NAME_MULTIPLAYER,NAME_ATTRACT,NAME_QUIT } name_action=NAME_ACCEPT;
 int sprite_page=-1,sprite_selection=-1;rally_garage garage_seen={0};unsigned garage_ticks=0;
 float sprite_x[7]={0},sprite_y[7]={0},picture_x=120;
 unsigned circuit_ticks=0,option_ticks=0;
 Uint64 menu_ticks=script || shot?0:SDL_GetTicks64()/10;
 float menu_step=0;
 for(;;){
  Uint64 next_tick;
  if(script || shot)next_tick=menu_ticks+2;
  else{
   while((next_tick=SDL_GetTicks64()/10)==menu_ticks)SDL_Delay(1);
  }
  unsigned elapsed_ticks=(unsigned)(next_tick-menu_ticks);
  menu_step=rally_menu_clock_step(menu_step,elapsed_ticks);
  menu_ticks=next_tick;
  if(menu_audio)rally_cd_poll(script?k->cd_clock+elapsed_ticks:(uint32_t)menu_ticks);
  int requested_page=page,requested_selection=sel;
  int prior_scene=rally_menu_scene_id(previous_page),next_scene=rally_menu_scene_id(page);
  int new_car_callback=prior_scene==12 && next_scene==12 && last_player!=battle_player;
  int departing=previous_page>=0 && (prior_scene!=next_scene || new_car_callback);
  if(departing && exit_opacity<1.f){
   page=previous_page;
   sel=previous_selection;
  }else{
   if(departing){
    rally_menu_clear_pages(ren,tex);
    if(page==RALLY_MENU_DISPATCH){
     if(!rally_menu_geometry_list(&geometry_banks,rally_banks_for_page(previous_page)->exit_release,0))return 1;
     free(background.picture.pixels);
     return 0;
    }
    reenter_resources=new_car_callback;
    menu_step=.02f;
   }
   previous_page=page;
   exit_opacity=0;
   departing=0;
  }
  if(name_commit==2){
   float shade=rally_menu_fade_step(&name_opacity,menu_step,3,1);
   if(tex){
    const os_pixel *shaded=rally_faded_menu(RALLY_FADE_BLACK,shade);
    rally_present_menu(ren,tex,shaded);
    if(os_renderer()){
     size_t bytes=(size_t)FB_W*FB_H*sizeof *fb;
     memcpy(fb,name_front,bytes);
     memcpy(name_front,shaded,bytes);
    }
   }
   if(menu_audio)snd_render(elapsed_ticks*.01f);
   if(tex){SDL_PumpEvents();if(SDL_HasEvent(SDL_QUIT))return 0;}
   if(name_opacity<1.f)continue;
   rally_menu_clear_pages(ren,tex);
   if(name_action==NAME_QUIT || name_action==NAME_ATTRACT){
    if(!rally_menu_geometry_list(&geometry_banks,rally_banks_for_page(17)->exit_release,0))return 1;
    free(background.picture.pixels);
    if(name_action==NAME_QUIT){rally_menu_launcher();return 0;}
    k->name_player_after_demo=battle_player;
    return rally_ui_attract_launch(k)?0:1;
   }
   if(name_action==NAME_MULTIPLAYER){
    battle_player=0;name_commit=0;previous_page=page=RALLY_MENU_MULTIPLAYER;sel=0;
    menu_step=.02f;
    continue;
   }
   char *saved=battle_player==2?k->profile.second_name:k->profile.name;
   if(battle_player!=2)memset(saved,0,sizeof k->profile.name);
   memcpy(saved,name_entry.name,4);
   k->name_needed=0;rally_ui_save();name_commit=0;
   if(battle_player==1){
    reenter_resources=1;
    battle_player=2;name_idle=30.f;rally_room_page=-1;
    rally_name_init(&name_entry,k->profile.second_name);
   }else if(battle_player==2){
    battle_player=1;page=12;sel=battle_choices[0].car;
   }else{page=name_return;sel=page==3?4:0;}
   previous_page=page;last_player=battle_player;
   menu_step=.02f;
   continue;
  }
  /* Every STRT3FX page fills the 480 lines of the Voodoo back buffer: places
   * and sprites are stretched, letters keep their own height. */
  int glide_selector=os_renderer() && FB_W==640;
  int height=glide_selector?480:menu_height;
  if(height!=FB_H){
   if(tex){
    tex=sys_texture(FB_W,height);
    if(!tex)return 1;
   }
   FB_H=height;
   g_clip[3]=height;
  }
  char lines[28][96]={{0}},title[96]="SCREAMER RALLY",hint[96]="FRECCE   INVIO   ESC";int n=0;
  rally_choice*c=battle_player?&battle_choices[battle_player-1]:&k->profile.choice;
  if(departing)c=&previous_choice;
  if((page==8 || page==9) && sprite_page!=page){
   if(k->profile.circuit_slot>=k->profile.open_tracks)k->profile.circuit_slot=0;
   sel=k->profile.circuit_slot;
  }
  int option_values[8];
  if(page==0){const char*items[]={rally_label(7,"ARCADE"),rally_label(8,"CHAMPIONSHIP"),rally_label(9,"TIME ATTACK"),rally_label(10,"MULTIPLAYER"),rally_label(11,"OPTIONS")};n=5;for(int i=0;i<n;i++)snprintf(lines[i],96,"%s",items[i]);}
  else if(page==RALLY_MENU_MULTIPLAYER)n=3;
  else if(page==8 || page==9){snprintf(title,sizeof title,"%s",rally_label(14,"CIRCUIT SELECTION"));n=k->profile.open_tracks;for(int i=0;i<n;i++)snprintf(lines[i],96,"%s",rally_tracks[rally_track_order[i]]);}
  else if(page==10){strcpy(title,"LEAGUE SELECTION");n=4;for(int i=0;i<n;i++)snprintf(lines[i],96,"LEAGUE %d%s",i+1,i>k->profile.open_league?" - BLOCCATA":"");}
  else if(page==11){snprintf(title,sizeof title,"LEAGUE %d - %s",league+1,rally_tracks[c->track-1]);n=1;snprintf(lines[0],96,"%s",rally_label(15,"ACCELERATE TO CONTINUE"));}
  else if(page==12){snprintf(title,sizeof title,"%s",rally_label(12,"CAR SELECTION"));n=4+k->profile.fifth[c->team];for(int i=0;i<n;i++)snprintf(lines[i],96,"AUTO %d",i+1);c->car=sel<n?sel:0;}
  else if(page==13){snprintf(title,sizeof title,"%s",rally_label(16,"TRANSMISSION"));n=2;snprintf(lines[0],96,"%s",rally_label(17,"AUTOMATIC"));snprintf(lines[1],96,"%s",rally_label(18,"MANUAL"));}
  else if(page==20){
   int lap_index=rally_lap_slot(c->laps);
   const int value[]={c->automatic?121:122,123+c->detail,126+lap_index,132-c->difficulty,133+k->profile.battle_opponents,
                      c->hide_ghost?136:135,c->disable_damage?137:138,c->music?139:140};
   n=9;memcpy(option_values,value,sizeof option_values);
  }else if(page==16){snprintf(title,sizeof title,"%s",rally_label(12,"CAR SELECTION"));n=9;
   snprintf(lines[0],96,"TEAM: %s",rally_teams[c->team]);snprintf(lines[1],96,"AUTO: %d%s",c->car+1,c->car==4 && !k->profile.fifth[c->team]?" - BLOCCATA":"");
   if(c->mode==RALLY_CHAMPIONSHIP)snprintf(lines[2],96,"LEAGUE: %d / %d GARE%s",league+1,rally_league[league][0],league>k->profile.open_league?" - BLOCCATA":"");
   else snprintf(lines[2],96,"CIRCUITO: %s%s",rally_tracks[c->track-1]," ");
   snprintf(lines[3],96,"CONDIZIONI: %s",c->condition==0?"GIORNO":c->condition==1?"NOTTE":"NEBBIA");snprintf(lines[4],96,"GIRI: %d",c->laps);snprintf(lines[5],96,"%s: %s",rally_label(16,"TRANSMISSION"),rally_label(c->automatic?17:18,c->automatic?"AUTO":"MANUAL"));snprintf(lines[6],96,"%s",rally_label(40,"CAR SETUP"));snprintf(lines[7],96,"%s",rally_label(38,"PLAY"));strcpy(lines[8],"INDIETRO");
  }else if(page==1){snprintf(title,sizeof title,"%s",rally_label(12,"CAR SELECTION"));n=4+k->profile.fifth[c->team];for(int i=0;i<n;i++)snprintf(lines[i],96,"AUTO %d",i+1);sel=c->car;}
  else if(page==14){snprintf(title,sizeof title,"%s",rally_label(40,"CAR SETUP"));n=5;snprintf(lines[0],96,"%s",rally_label(33,"STANDARD"));for(int i=1;i<5;i++)snprintf(lines[i],96,"%s",rally_label(33+i,"SETUP"));sel=garage.slot;}
  else if(page==15){snprintf(title,sizeof title,"AUTO %d - %s %d",c->car+1,garage.slot?"SETUP":"STANDARD",garage.slot);n=c->mode==RALLY_TIME_ATTACK && garage.slot && c->car<4?3:2;strcpy(lines[0],c->mode==RALLY_TIME_ATTACK?"TIME ATTACK":"PLAY");strcpy(lines[1],c->mode==RALLY_TIME_ATTACK?"FREE DRIVING":"CONFIGURE");if(n==3)strcpy(lines[2],"CONFIGURE");sel=garage.action;}
  else if(page==17){snprintf(title,sizeof title,"%s",rally_label(91,"PLAYER NAME"));n=28;sel=name_entry.selected;for(int i=0;i<26;i++)snprintf(lines[i%12],96,"%c",'A'+i);snprintf(hint,sizeof hint,"%s",name_entry.quit?(name_entry.answer?"NO - CONTINUA":"SI - ANNULLA"):"FRECCE / A-Z   INVIO   CANC");}
  else if(page==2){n=8;sel=setup_editor.selected;
  }else if(page==3){snprintf(title,sizeof title,"%s",rally_label(11,"OPTIONS"));n=8;snprintf(lines[0],96,"%s: %s",rally_label(119,"MUSIC"),c->music?"ACCESA":"SPENTA");snprintf(lines[1],96,"%s: %s",rally_label(115,"ARCADE AI"),c->difficulty==2?"ROOKIE":c->difficulty==1?"NORMAL":"PRO");snprintf(lines[2],96,"RIPRENDI LEGA%s",k->profile.championship.active?"":" - NON DISPONIBILE");strcpy(lines[3],"REPLAY");snprintf(lines[4],96,"%s",rally_label(91,"PLAYER NAME"));strcpy(lines[5],"CONFIGURAZIONE GARA");strcpy(lines[6],"SALVA E INDIETRO");strcpy(lines[7],os_both_games()?"LAUNCHER":"ESCI");
  }else if(page==4){
   if(sprite_page!=page)rally_records_load(&records,&k->profile.scores);
   n=5;
  }else if(page==5){strcpy(title,"REPLAY");n=8;for(int i=0;i<7;i++){char name[1200];rally_ui_replay_path(name,sizeof name,i+1,0);FILE*f=fopen(name,"rb");snprintf(lines[i],96,"%s%s",rally_tracks[i],f?"":" - NON DISPONIBILE");if(f)fclose(f);}strcpy(lines[7],"INDIETRO");
  }else if(page==6 && k->race.mode==RALLY_CHAMPIONSHIP){n=1;
  }else if(page==6){snprintf(title,sizeof title,"RISULTATI");n=3;strcpy(lines[0],"CONTINUA");strcpy(lines[1],"VEDI REPLAY");strcpy(lines[2],"MENU PRINCIPALE");
  }else if(page==18 || page==19){n=1;}
  else if(page==7){strcpy(title,"NUOVO CAMPIONATO?");n=2;strcpy(lines[0],"NO - CONSERVA QUELLO IN CORSO");strcpy(lines[1],"SI - INIZIA NUOVA LEGA");}
  if(sel>=n)sel=n-1;if(sel<0)sel=0;
  int owner=rally_menu_scene_id(page);
  if(resource_page!=owner || reenter_resources){
   if(reenter_resources){
    free(background.picture.pixels);
    background=(rally_menu_bkk){.owner=-1};
    reenter_resources=0;
   }
   const rally_page_banks *next=rally_banks_for_page(owner);
   if(!rally_room_ready && !rally_room_init(c->team))return 1;
   if(resource_page>=0 && !rally_menu_geometry_list(&geometry_banks,rally_banks_for_page(resource_page)->exit_release,0))return 1;
   if(!rally_menu_geometry_list(&geometry_banks,next->enter_release,0) ||
      !rally_menu_geometry_list(&geometry_banks,next->acquire,1))return 1;
   rally_active_palette=NULL;
   resource_page=owner;
  }
  if(!rally_menu_background(&background,page))os_pixels_fill(fb,os_pixel565(0x1082),(size_t)FB_W*FB_H);
  if(page==12 || page==13){
   float ease[100];
   int rate=rally_easing_row(menu_step);
   rally_easing_coefficients(rate,ease);
   int restart=(sprite_page!=12 && sprite_page!=13) || selector_player!=(departing?last_player:battle_player);
   rally_car_selector_step(&rally_selector,c->car,page==13,restart,elapsed_ticks,menu_step,ease);
   if(page==13 && sprite_page==13 && sprite_selection!=sel)rally_selector.ticks=32;
   selector_player=departing?last_player:battle_player;
  }
  int room=page==17?rally_room_name_draw(&name_entry,menu_step,name_commit):rally_room_draw(page,sel,c,menu_step,departing,departing?exit_opacity:0);if(room<0){fprintf(stderr,"Rally menu: original room/layout could not be loaded\n");return 1;}
  /* Keep artwork visible; the original font is drawn over a darkened panel. */
  g_oy=0;g_clip[0]=0;g_clip[1]=FB_W;g_clip[2]=0;g_clip[3]=FB_H;g_hud_native=0;
  int menu_glide_hud=g_rally_glide_hud;g_rally_glide_hud=glide_selector;
  if(!room && page!=4 && page!=10 && page!=8 && page!=20 && page!=RALLY_MENU_MULTIPLAYER){champ_darken(12,6,296,188);champ_darken(12,6,296,188);}if(page==0)s2_sprite_centred(2,6);else if(page==1 || page==14 || page==15)s2_sprite_centred(2,7);else if(page==2){}else if(page==17 || page==18 || page==19 || page==10 || page==8 || page==9 || page==11 || page==20 || page==12 || page==13 || page==RALLY_MENU_MULTIPLAYER){}else if(page!=4 && (page!=6 || k->race.mode!=RALLY_CHAMPIONSHIP))hud_text_centred(10,title,0,1);
  if(page==6 && k->race.mode!=RALLY_CHAMPIONSHIP){
   int count=k->race.mode==RALLY_TIME_ATTACK?1+k->ghost_present:6,order[RALLY_ENTRANTS]={0,1,2,3,4,5};
   for(int i=0;i<count;i++)for(int j=i+1;j<count;j++){
    int before=k->places[order[j]]<k->places[order[i]];
    if(before){int t=order[i];order[i]=order[j];order[j]=t;}
   }
   for(int row=0;row<count;row++){
    int i=order[row];char line[96],time[24],who[24];if(i && k->race.mode==RALLY_TIME_ATTACK)snprintf(who,sizeof who,"GHOST");else if(i)snprintf(who,sizeof who,"CPU %d",i);else snprintf(who,sizeof who,"%s",k->profile.name);
    rally_menu_clock(time,sizeof time,(uint32_t)lroundf(k->times[i]*1000));
    snprintf(line,sizeof line,"%d. %s  %s",k->places[i],who,time);
    hud_text(28,42+row*15,line,3,1,1);
   }

  }
  if(page==4){
   rally_records_draw(&records,&k->profile.scores,menu_ticks-record_blink_origin);
  }else if(page==6 && k->race.mode==RALLY_CHAMPIONSHIP){
   const rally_championship *ch=&k->profile.championship;
   int previous_glide=g_rally_glide_hud,spacing=g_rally_race_text;
   g_rally_glide_hud=glide_selector;g_rally_race_text=1;
   rally_league_report(ch->points,k->profile.name,ch->round,rally_league[ch->league][0],menu_ticks);
   g_rally_glide_hud=previous_glide;g_rally_race_text=spacing;
  }else if(page==0){
   s2_sprite_centred(175,sel);
  }else if(page==RALLY_MENU_MULTIPLAYER){
   /* 0x31afb, sprite 13 and three centered localized rows. */
   s2_sprite_centred(2,13);
   for(int i=0;i<3;i++)if(i!=sel || (menu_ticks&32))
    s2_text_centred(70+20*i,rally_strings[93+i],1,1,2);
   if(menu_ticks>=connection_until)k->message[0]=0;
   if(k->message[0])s2_text_centred(180,k->message,3,3,2);
  }
  else if(page==1 || page==14 || page==15){
   int restart=rally_menu_scene_id(sprite_page)!=1 || garage_seen.car!=garage.car || garage_seen.slot!=garage.slot || garage_seen.action!=garage.action;
   garage_ticks=restart?0:garage_ticks+elapsed_ticks;garage_seen=garage;
   rally_garage_panel_draw(&garage,&k->profile,c,(int)rally_garage_banner,garage_ticks);
  }
  else if(page==12 || page==13){
   int saved_glide_hud=g_rally_glide_hud;
   g_rally_glide_hud=glide_selector;
   int lit=(rally_selector.ticks&32)!=0;
   if(page==12){
    for(int i=0;i<5;i++){
     int sprite=i==4 && !k->profile.fifth[c->team]?52:42+i+(i==sel && lit?0:5);
     hud_sprite_draw(22,34+i*32,sprite);
    }
    hud_sprite_px(112*g_s,(int)(rally_selector.caption_y*g_s),94+c->car);
   }else{
    hud_sprite_draw(32,46,sel==0 && lit?61:60);
    hud_sprite_draw(34,120,sel==1 && lit?63:62);
    int label=37+sel;
    if(label<g_nspr)hud_sprite_px(100*g_s+((220*g_s-g_spr[label].w)>>1),170*g_s,label);
   }
   hud_sprite_px((int)(rally_selector.car_title_x*g_s),2*g_s,7);
   hud_sprite_px((int)(rally_selector.gear_title_x*g_s),(int)(rally_selector.gear_title_y*g_s),8);
   if(!battle_player)hud_sprite_draw(261,4,86);
   else if(rally_selector.ticks&16)
    s2_text(260,1,battle_player==2?k->profile.second_name:k->profile.name,0,1,2);
   g_rally_glide_hud=saved_glide_hud;
   sprite_selection=sel;
  }
  else if(page==9){
   int saved_glide_hud=g_rally_glide_hud;
   g_rally_glide_hud=glide_selector;
   if(sprite_page!=page || sprite_selection!=sel)circuit_ticks=0;
   else circuit_ticks+=elapsed_ticks;
   hud_sprite_draw(4,2,10);
   hud_sprite_draw(216,0,87+sel);
   if(!(circuit_ticks&64)){
    if(sel>0)hud_sprite_draw(10,172,136);
    if(sel+1<n)hud_sprite_draw(298,172,137);
   }
   sprite_selection=sel;
   g_rally_glide_hud=saved_glide_hud;
  }
  else if(page==11){
   int saved_glide_hud=g_rally_glide_hud;
   g_rally_glide_hud=glide_selector;
   if(sprite_page!=page){
    league_preview=(rally_league_preview){0,1};
    circuit_ticks=0;
   }else circuit_ticks+=elapsed_ticks;
   int round=k->continuing?k->profile.championship.round:0;
   hud_sprite_draw(2,4,24+league);
   hud_sprite_draw(216,0,87+round);
   if(league_preview.question){
    rally_league_preview_shade(glide_selector);
    rally_menu_label_centred(0,80,160,50,2,1,2*g_s);
    rally_menu_label_centred(0,95,160,51,2,1,2*g_s);
    for(int answer=0;answer<2;answer++){
     int lit=answer==league_preview.answer && (circuit_ticks&63)<=32;
     rally_menu_label_centred(answer*80,115,80,52+answer,lit?3:2,lit?3:1,2*g_s);
    }
   }else if(!(circuit_ticks&64))rally_menu_label_centred(0,184,320,15,2,1,2*g_s);
   g_rally_glide_hud=saved_glide_hud;
  }
  else if(page==18){
   int previous_glide=g_rally_glide_hud;g_rally_glide_hud=glide_selector;
   s2_sprite_centred((int)rally_cup_heading_y,24+k->profile.championship.league);
   s2_sprite_centred((int)rally_cup_caption_y,14);
   g_rally_glide_hud=previous_glide;
  }else if(page==19){
   int previous_glide=g_rally_glide_hud;g_rally_glide_hud=glide_selector;
   rally_menu_label_centred(0,66,320,108,1,1,2);
   rally_menu_label_centred(0,90,320,109,1,1,2);
   if(!(menu_ticks&64))rally_menu_label_centred(0,188,320,15,2,1,2);
   g_rally_glide_hud=previous_glide;
  }else if(page==8 || page==10){
   int saved_glide_hud=g_rally_glide_hud;
   g_rally_glide_hud=glide_selector;
   float dt=menu_step;
   int rate=rally_easing_row(dt);
   float ease[100];rally_easing_coefficients(rate,ease);
   int scroll=sel<2?0:sel<5?sel-1:3;
   int entering=sprite_page!=page;
   if(page==8)circuit_ticks=entering?0:sprite_selection!=sel?32:circuit_ticks+elapsed_ticks;
   if(entering || (page==8 && sprite_selection!=sel))picture_x=entering?120:640;
   for(int i=0;i<7;i++){
    int x=18,y=42+(i-scroll)*40;
    if(page==10){
     int rounds=rally_league[sel][0];
     x=112+(i%2)*100;y=rounds==4?56+(i/2)*70:(rounds==7?46:64)+(i/2)*38;
     if(i>=rounds){x=162;y=300;}
     else if((rounds==5 || rounds==7) && i==rounds-1){x=162;y=rounds==5?140:160;}
    }
    if(entering){sprite_x[i]=page==8?-64:162;sprite_y[i]=page==8?y:300;}
    float decay=ease[page==8?80:90];
    sprite_x[i]=(float)((sprite_x[i]-(double)x)*decay+x);
    sprite_y[i]=(float)((sprite_y[i]-(double)y)*decay+y);
    if(page==8)g_clip[2]=glide_selector?rally_glide_hud_y(29*g_s):29*SY;
    hud_sprite_px((int)(sprite_x[i]*g_s),(int)(sprite_y[i]*g_s),page==10?53+i:i>=n?78:(i==sel && (circuit_ticks&32)?64:71)+i);
   }
   g_clip[2]=0;
   if(page==10){
   hud_sprite_draw(4,2,23);
   for(int i=0;i<4;i++)hud_sprite_draw(22,36+i*40,i>k->profile.open_league?36:(i==sel?28:32)+i);
   }else{
    picture_x=(float)((picture_x-120.)*ease[80]+120.);
    hud_sprite_px((int)(picture_x*g_s),48*g_s,79+sel);
    hud_sprite_draw(4,2,10);hud_sprite_draw(261,4,86);
   }
   sprite_selection=sel;
   g_rally_glide_hud=saved_glide_hud;
  }else if(page==20){
   option_ticks=sprite_page!=page || previous_selection!=sel?0:option_ticks+elapsed_ticks;
   s2_sprite_centred(2,40);
   rally_options_draw(option_values,sel,option_ticks,g_font[3].height,rally_menu_option_text,NULL);
  }else if(page==17){
   /* STARTL 0x35899..0x35959, after drawing the keyboard. */
   if(name_entry.quit){
    s2_text_centred(92,rally_strings[163],2,1,2);
    unsigned ticks=(unsigned)menu_ticks;
    for(int i=0;i<2;i++){
     const char *label=rally_strings[52+i];
     int selected=i==name_entry.answer && (ticks&63)<=32;
     int font=selected?3:2;
     int x=120+40*i+((40-s2_text_wide(label,font,2))>>1);
     s2_text(x,110,label,font,selected?3:1,2);
    }
   }
   s2_sprite_centred((int)rally_name_heading_y,5);
   if(battle_player && (menu_ticks&32)){
    char player_label[64];
    snprintf(player_label,sizeof player_label,"%s %d",rally_strings[0],battle_player);
    s2_text_centred(32,player_label,2,1,2);
   }
   if(name_commit)rally_name_heading_y=(float)((rally_name_heading_y+100.)*rally_name_heading_decay-100.);
  }
  else if(page==14 || page==15){}
  else if(page==2)rally_setup_editor_draw(&setup_editor,g_s,(unsigned)menu_ticks,menu_step,rally_menu_setup_draw);
  else if(room && page!=6) {
   char selected[128];snprintf(selected,sizeof selected,"< %s >",lines[sel]);
   champ_darken(12,158,296,26);hud_text_centred(163,selected,3,1);
   char position[24];snprintf(position,sizeof position,"%d / %d",sel+1,n);hud_text(280,146,position,3,1,1);
  } else for(int i=0;i<n;i++)rally_menu_row(page==6?150+i*12:40+i*14,lines[i],sel==i);
  char name[64];snprintf(name,sizeof name,"%s: %s%s",rally_label(0,"PLAYER"),k->profile.name,edit?"_":"");char notice[33];snprintf(notice,sizeof notice,"%.32s",k->message[0]?k->message:hint);
  if(page!=0 && page!=4 && page!=12 && page!=13 && page!=10 && page!=8 && page!=20 && page!=RALLY_MENU_MULTIPLAYER){if(page!=6 && !room)hud_text(24,174,name,3,1,1);if(!room || k->message[0])hud_text(18,187,notice,3,1,1);}
  else if(edit){champ_darken(12,42,296,24);hud_text(18,48,name,3,1,1);}
  if(((battle_player && page==8) || page==4) && k->message[0])s2_text_centred(180,k->message,3,3,2);
  if(getenv("OS_RALLY_NAME_TRACE") && (sprite_page!=page || trace_player!=battle_player || trace_quit!=name_entry.quit)){
   printf("Rally name route: page=%d player=%d name=%.3s first=%.3s second=%.3s quit=%d\n",
          page,battle_player,name_entry.name,k->profile.name,k->profile.second_name,name_entry.quit);
   if(battle_player && (page==8 || page==12 || page==13))
    printf("Rally Battle selection: page=%d player=%d cars=%d,%d transmissions=%d,%d\n",
           page,battle_player,battle_choices[0].car,battle_choices[1].car,
           !battle_choices[0].automatic,!battle_choices[1].automatic);
   if(page==8 || page==9)printf("Rally circuit: page=%d slot=%d track=%d opponents=%d\n",page,sel,rally_track_order[sel]+1,k->profile.battle_opponents);
   trace_player=battle_player;trace_quit=name_entry.quit;
  }
  sprite_page=page;
  g_rally_glide_hud=menu_glide_hud;
  if(!departing){previous_selection=sel;previous_choice=*c;last_player=battle_player;}
  if(menu_audio)snd_render(elapsed_ticks*.01f);
  if(departing){
   int scene=rally_menu_scene_id(page);
   int rate=(scene==1 || scene==2 || scene==9 || scene==11)?4:2;
   float shade=rally_menu_fade_step(&exit_opacity,menu_step,rate,scene==0 || scene==1 || scene==2);
   /* These branches set the callback's done word immediately. The last
    * regular frame is followed by 0x2d414, even at low opacity. */
   int immediate=(scene==0 && next_scene==17) || (scene==RALLY_MENU_MULTIPLAYER && next_scene==0) ||
                 (scene==9 && next_scene==0) || (scene==11 && next_scene==10) ||
                 (scene==12 && (next_scene==8 || next_scene==RALLY_MENU_MULTIPLAYER || new_car_callback)) ||
                 (scene==8 && (next_scene==0 || next_scene==RALLY_MENU_MULTIPLAYER)) ||
                 (scene==20 && next_scene==0) || (scene==4 && next_scene==20) || (scene==10 && next_scene==0);
   if(immediate)exit_opacity=1.f;
   if(tex){
    rally_present_menu(ren,tex,shade>0?rally_faded_menu(RALLY_FADE_BLACK,shade):fb);
    SDL_PumpEvents();
    if(SDL_HasEvent(SDL_QUIT))return 0;
   }
   page=requested_page;sel=requested_selection;
   continue;
  }
  if(shot){write_ppm(getenv("OS_RALLY_MENU_SHOT"));return 0;}
  if(script && !name_commit && getenv("OS_RALLY_MENU_SCREENSHOTS")){char name[1200];snprintf(name,sizeof name,"%s/%03zu-page%d.ppm",getenv("OS_RALLY_MENU_SCREENSHOTS"),k->script_at,page);write_ppm(name);}
  if(name_commit){
   float shade=rally_menu_fade_step(&name_opacity,menu_step,2,0);
   if(tex){
    const os_pixel *shaded=rally_faded_menu(RALLY_FADE_WHITE,shade);
    rally_present_menu(ren,tex,shaded);
    if(os_renderer() && name_opacity>=1.f)
     memcpy(name_front,shaded,(size_t)FB_W*FB_H*sizeof *fb);
   }
   if(name_opacity>=1.f){
    if(tex && os_renderer())
     memcpy(fb,rally_faded_menu(RALLY_CLEAR_WHITE,1.f),(size_t)FB_W*FB_H*sizeof *fb);
    else os_pixels_fill(fb,os_pixel565(0xffff),(size_t)FB_W*FB_H);
    name_commit=2;name_opacity=0;
   }
   continue;
  }
  if(tex){rally_present_menu(ren,tex,fb);res_started();}
  int key=0;SDL_Event event;
  if(script){char ch=script[k->script_at];if(!ch)return 0;k->script_at++;key=ch=='D'?SDLK_DOWN:ch=='U'?SDLK_UP:ch=='E'?SDLK_RETURN:ch=='R'?SDLK_RIGHT:ch=='L'?SDLK_LEFT:ch=='X'?SDLK_ESCAPE:ch=='Q'?SDLK_F10:ch=='.'?0:ch;}
  else while(controls_poll(&event)){if(event.type==SDL_QUIT)return 0;if(event.type==SDL_KEYDOWN && !event.key.repeat){key=event.key.keysym.sym;break;}}
  if(!script){
   int accept_accelerator=page==11 || page==18 || page==19 || page==6;
   key=controls_rally_menu_key(&g_player[0],key,accept_accelerator);
  }
  if(key==SDLK_F10)return 0;
  if(key==SDLK_F11){SDL_SetWindowFullscreen(win,SDL_GetWindowFlags(win)&SDL_WINDOW_FULLSCREEN_DESKTOP?0:SDL_WINDOW_FULLSCREEN_DESKTOP);key=0;}
  if(page==17){
   int nav=key==SDLK_LEFT?RALLY_NAV_LEFT:key==SDLK_RIGHT?RALLY_NAV_RIGHT:
           key==SDLK_UP?RALLY_NAV_UP:key==SDLK_DOWN?RALLY_NAV_DOWN:
           key==SDLK_RETURN || key==SDLK_KP_ENTER?RALLY_NAV_ENTER:key==SDLK_ESCAPE?RALLY_NAV_ESCAPE:-1;
   if(battle_player && nav==RALLY_NAV_ESCAPE){
    name_action=NAME_MULTIPLAYER;name_opacity=1;name_commit=1;continue;
   }
   int character=key==SDLK_BACKSPACE?8:key>='a' && key<='z'?key:0;
   rally_menu_cue cue;
   int result=rally_name_input(&name_entry,nav,character,&cue);
   rally_menu_audio_play(&cues,cue);
   if(result==2){name_action=NAME_QUIT;name_opacity=1;name_commit=1;}
   if(result==1){if(!rally_room_name_release())return 1;name_action=NAME_ACCEPT;name_opacity=0;name_commit=1;}
   /* 0x3521d dispatches navigation before the idle check at 0x3583d.
    * Letters are read separately by 0x2e1f0 and do not restart this timer. */
   if(nav>=0 || character==8)name_idle=30.f;
   if(!name_entry.quit && !name_commit){
    name_idle-=menu_step;
    if(name_idle<0){name_action=NAME_ATTRACT;name_opacity=1;name_commit=1;}
   }
   if(!key && !script)SDL_Delay(10);
   continue;
  }
  name_idle=30.f;
  if(page==2){
   int event=key==SDLK_LEFT?RALLY_NAV_LEFT:key==SDLK_RIGHT?RALLY_NAV_RIGHT:
             key==SDLK_UP?RALLY_NAV_UP:key==SDLK_DOWN?RALLY_NAV_DOWN:
             key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_SPACE?RALLY_NAV_ENTER:
             key==SDLK_ESCAPE?RALLY_NAV_ESCAPE:-1;
   if(setup_editor.editing && (setup_editor.phase==0 || setup_editor.phase==1) &&
      (event==RALLY_NAV_LEFT || event==RALLY_NAV_RIGHT))setup_editor.blink_origin=(unsigned)menu_ticks;
   int result=rally_setup_editor_event(&setup_editor,event);
   rally_menu_audio_play(&cues,setup_editor.cue);
   sel=setup_editor.selected;
   if(result){
    if(result==1){c->setup=setup_editor.draft;rally_profile_setup_store(&k->profile,garage.slot);rally_ui_save();}
    garage.stage=RALLY_GARAGE_SLOT;garage.action=0;page=14;sel=garage.slot;
   }
   continue;
  }
  if(!key){if(!script)SDL_Delay(10);continue;}
  if(page==11){
   unsigned event=key==SDLK_ESCAPE?32:key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_SPACE?16:
                  key==SDLK_LEFT?4:key==SDLK_RIGHT?8:0;
   int action=rally_league_preview_event(&league_preview,k->continuing?k->profile.championship.round:0,event);
   if(action==RALLY_PREVIEW_LEAGUES){page=10;sel=league;k->continuing=0;}
   if(action==RALLY_PREVIEW_GARAGE){
    rally_menu_audio_play(&cues,(rally_menu_cue){.sample=13});
    page=1;sel=c->car;garage=(rally_garage){0,c->car,0,0};
   }
   continue;
  }
  if(page==1 || page==14 || page==15){
   int event=key==SDLK_LEFT?RALLY_NAV_LEFT:key==SDLK_RIGHT?RALLY_NAV_RIGHT:key==SDLK_UP?RALLY_NAV_UP:key==SDLK_DOWN?RALLY_NAV_DOWN:key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_SPACE?RALLY_NAV_ENTER:key==SDLK_ESCAPE?RALLY_NAV_ESCAPE:-1;
   if(event>=0){
    rally_menu_cue cue;
    garage.car=c->car;
    int action=rally_garage_input(&garage,c->mode,k->profile.fifth[c->team],event,&cue);
    c->car=garage.car;
    rally_menu_audio_play(&cues,cue);
    if(action==RALLY_GARAGE_BACK){page=c->mode==RALLY_TIME_ATTACK?9:11;sel=0;}
    else if(action==RALLY_GARAGE_CONFIGURE){rally_profile_setup_select(&k->profile,garage.slot);rally_setup_editor_init(&setup_editor,&c->setup);page=2;sel=0;}
    else if(action==RALLY_GARAGE_RACE){rally_profile_setup_select(&k->profile,garage.slot);
     if(c->mode==RALLY_CHAMPIONSHIP){k->league=league;if(k->profile.championship.active && !k->continuing){page=7;sel=0;}
      else {if(!k->continuing && !rally_championship_start(&k->profile,league,(uint32_t)SDL_GetTicks()|1))continue;k->profile.championship.choice=*c;k->profile.championship.car=c->car;rally_choice next;if(!rally_championship_next(&k->profile,&next))continue;k->continuing=0;rally_ui_save();if(!rally_ui_launch(next,0))return 1;page=RALLY_MENU_DISPATCH;continue;}}
     else {rally_choice next=*c;if(c->mode==RALLY_TIME_ATTACK && garage.stage==RALLY_GARAGE_ACTION && garage.action==1)next.mode=RALLY_FREE_DRIVING;rally_ui_save();if(!rally_ui_launch(next,0))return 1;page=RALLY_MENU_DISPATCH;continue;}}
    else {page=garage.stage==RALLY_GARAGE_CAR?1:garage.stage==RALLY_GARAGE_SLOT?14:15;sel=garage.stage==RALLY_GARAGE_CAR?garage.car:garage.stage==RALLY_GARAGE_SLOT?garage.slot:garage.action;}
   }continue;
  }
  if(page==RALLY_MENU_MULTIPLAYER){
   if(key==SDLK_ESCAPE){page=0;sel=3;k->message[0]=0;}
   else if(key==SDLK_UP && sel>0)sel--;
   else if(key==SDLK_DOWN && sel<2)sel++;
   else if(key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_SPACE){
    if(sel==0){
     k->message[0]=0;
     for(int i=0;i<2;i++){
      battle_choices[i]=k->profile.choice;
      battle_choices[i].automatic=!k->profile.manual[i];
     }
     battle_player=1;name_idle=30.f;page=17;
     rally_name_init(&name_entry,k->profile.name);
    }else{
     /* 0x318b8 and 0x31951: no network, no serial port. 0x31b91 shows the
      * text for five seconds whatever is pressed. */
     snprintf(k->message,sizeof k->message,"%s",rally_strings[sel==1?96:101]);
     connection_until=menu_ticks+500;
    }
   }
   continue;
  }
  if(battle_player && key==SDLK_ESCAPE && (page==12 || page==8)){
   if(page==12)k->profile.battle_car[battle_player-1]=c->car;
   rally_ui_save();
   battle_player=0;page=RALLY_MENU_MULTIPLAYER;sel=0;k->message[0]=0;continue;
  }
  if(page==4){
   k->message[0]=0;
   if(key==SDLK_ESCAPE){rally_ui_save();page=20;sel=8;continue;}
   int event=key==SDLK_UP?1:key==SDLK_DOWN?2:key==SDLK_LEFT?4:key==SDLK_RIGHT?8:
             key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_SPACE?16:0;
   int previous=records.field;
   unsigned replay=rally_records_event(&records,event,k->profile.open_tracks==7,&k->profile.scores);
   if(previous!=records.field)record_blink_origin=(unsigned)menu_ticks-32;
   if(event==16 && records.field<4)
    for(int i=0;i<4;i++)rally_ui_put32(k->profile.scores.data+0x58+i*4,records.filter[i]);
   if(replay){
    int category=records.filter[1]==0?1:records.filter[1]==1?0:2;
    int circuit=rally_track_order[records.filter[3]];
    int group=rally_score_group(category,circuit,records.filter[2],records.filter[0]);
    rally_score_row selected;
    if(rally_score_read(&k->profile.scores,group,records.row,&selected) &&
       rally_ui_launch_ranked(records.filter[2],category,circuit,&selected)){page=RALLY_MENU_DISPATCH;continue;}
    snprintf(k->message,sizeof k->message,"REPLAY ASSENTE O NON COMPATIBILE");
   }
   continue;
  }
  if(page==6 && k->race.mode==RALLY_CHAMPIONSHIP){
   if(key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_SPACE){
    k->result=0;sel=0;league=k->profile.championship.league;
    if(k->profile.championship.active){
     rally_choice next;rally_championship_next(&k->profile,&next);*c=next;
     k->continuing=1;page=11;
    }else if(k->champ_status==2){
     if(!rally_championship_collect_prize(&k->profile))return 1;
     if(!rally_ui_save()){
      k->result=1;k->profile.championship.prize_pending=1;
      snprintf(k->message,sizeof k->message,"PROGRESSI NON SALVATI: CONTROLLARE IL PROFILO");
      continue;
     }
     page=18;
    }else page=19;
   }
   continue;
  }
  if(page==18 || page==19){
   if(key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_SPACE){
    k->result=0;k->continuing=0;page=10;sel=league=k->profile.championship.league;
   }
   continue;
  }
  if(key==SDLK_ESCAPE){if(page==8 || page==9 || page==12)rally_ui_save();if(page==0){page=17;name_return=0;rally_name_init(&name_entry,k->profile.name);continue;}if(page==20){page=0;sel=4;}else if(page==9){page=0;sel=RALLY_TIME_ATTACK;}else if(page==12){page=c->mode==RALLY_TIME_ATTACK?9:8;sel=0;}else if(page==13){page=12;sel=c->car;}else if(page==2){rally_profile_setup_select(&k->profile,garage.slot);page=15;sel=garage.action;}else{page=0;sel=0;}k->result=0;continue;}
  if((page==8 || page==9) && (key==SDLK_UP || key==SDLK_DOWN || key==SDLK_LEFT || key==SDLK_RIGHT)){
   int direction=0;
   if(page==8)direction=(key==SDLK_DOWN)-(key==SDLK_UP);
   else if(rally_map_phase==1)direction=(key==SDLK_RIGHT)-(key==SDLK_LEFT);
   if(direction && sel+direction>=0 && sel+direction<n){
    rally_menu_audio_play(&cues,(rally_menu_cue){.sample=page==8?0:12});
    sel+=direction;k->profile.circuit_slot=sel;
   }
   continue;
  }
  if(page==0 && menu_audio){
   /* STARTL 0x30a23, 0x30a53 and 0x30aa6. Vertical host navigation
    * selects the same previous or next icon as the horizontal controls. */
   if(key==SDLK_LEFT || key==SDLK_RIGHT || key==SDLK_UP || key==SDLK_DOWN)
    rally_menu_audio_play(&cues,(rally_menu_cue){5,0,1});
   else if(key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_SPACE)
    rally_menu_audio_play(&cues,(rally_menu_cue){7,22050,1});
  }
  if(page==0 && (key==SDLK_LEFT || key==SDLK_RIGHT)){
   sel=(sel+(key==SDLK_RIGHT?1:-1)+n)%n;continue;
  }
  if((page==10 || page==12 || page==20) && (key==SDLK_UP || key==SDLK_DOWN)){
   int next=sel+(key==SDLK_DOWN?1:-1);
   int last=page==10?k->profile.open_league:n-1;
   if(next>=0 && next<=last){
    sel=next;
    rally_menu_audio_play(&cues,(rally_menu_cue){.sample=page==10?0:page==12?4:10});
   }
   continue;
  }
  if(page==13 && (key==SDLK_UP || key==SDLK_DOWN)){
   int transmission=key==SDLK_UP?0:1;
   if(transmission!=sel)rally_menu_audio_play(&cues,(rally_menu_cue){.sample=0});
   sel=transmission;k->profile.manual[battle_player==2]=sel;
   if(battle_player)c->automatic=sel==0;
   continue;
  }
  if(key==SDLK_UP){sel=sel>0?sel-1:page==0?n-1:0;continue;}if(key==SDLK_DOWN){sel=sel<n-1?sel+1:page==0?0:n-1;continue;}
  int step=key==SDLK_LEFT?-1:key==SDLK_RIGHT?1:0,enter=key==SDLK_RETURN||key==SDLK_KP_ENTER||key==SDLK_SPACE;
  if(page==0 && enter){if(sel<3){c->mode=sel;page=sel==RALLY_ARCADE?8:sel==RALLY_CHAMPIONSHIP?10:9;sel=0;}else if(sel==3){page=RALLY_MENU_MULTIPLAYER;sel=0;k->message[0]=0;}else{page=20;sel=0;}}
  else if(page==8 && battle_player && enter){
   rally_menu_audio_play(&cues,(rally_menu_cue){.sample=2});
   if(!rally_battle_prepare(&k->profile,&k->battle))return 1;
   rally_ui_save();
   if(getenv("OS_RALLY_NAME_TRACE"))
    printf("Rally Battle grid: entrants=%d track=%d cars=%d,%d automatic=%d,%d mode=%x\n",
           k->battle.count,k->battle.track,k->battle.models[0],k->battle.models[1],
           k->battle.automatic[0],k->battle.automatic[1],k->battle.mode);
   if(!rally_ui_battle_launch(k))return 1;
   page=RALLY_MENU_DISPATCH;continue;
  }
  else if((page==8 || page==9) && enter){
   rally_menu_audio_play(&cues,(rally_menu_cue){.sample=page==8?2:13});
   c->track=rally_track_order[sel]+1;page=page==9?1:12;sel=c->car;garage=(rally_garage){0,c->car,0,0};rally_ui_save();}
  else if(page==10 && enter){if(sel>k->profile.open_league){snprintf(k->message,sizeof k->message,"NON DISPONIBILE: VINCI IL CAMPIONATO");continue;}rally_menu_audio_play(&cues,(rally_menu_cue){.sample=6});league=sel;c->track=rally_track_order[0]+1;page=11;sel=0;}
  else if(page==12 && enter){rally_menu_audio_play(&cues,(rally_menu_cue){.sample=3});c->car=sel;page=13;sel=k->profile.manual[battle_player==2];if(!battle_player)rally_ui_save();}
  else if(page==13 && enter && battle_player){
   c->automatic=sel==0;
   k->profile.battle_car[battle_player-1]=c->car;rally_ui_save();
   if(battle_player==1){battle_player=2;page=12;sel=battle_choices[1].car;}
   else {battle_player=1;page=8;sel=0;}
  }
  else if(page==13 && enter){
   rally_menu_audio_play(&cues,(rally_menu_cue){.sample=3});
   rally_ui_save();
   rally_choice race=*c;race.automatic=sel==0;if(!rally_ui_launch(race,0))return 1;page=RALLY_MENU_DISPATCH;continue;
  }
  else if(page==16){if(step || (enter && sel<6)){int d=step?step:1;if(sel==0){c->team=(c->team+d+4)%4;if(c->car==4 && !k->profile.fifth[c->team])c->car=0;}if(sel==1)c->car=(c->car+d+5)%5;if(sel==2){if(c->mode==RALLY_CHAMPIONSHIP)league=(league+d+4)%4;else{int at=0;while(at<7 && rally_track_order[at]+1!=c->track)at++;at=(at+d+k->profile.open_tracks)%k->profile.open_tracks;c->track=rally_track_order[at]+1;}}if(sel==3 && c->mode!=RALLY_CHAMPIONSHIP)c->condition=(c->condition+d+3)%3;if(sel==4 && c->mode!=RALLY_CHAMPIONSHIP){int at=0;while(at<4 && lap_values[at]!=c->laps)at++;c->laps=lap_values[(at+d+4)%4];}if(sel==5)c->automatic=!c->automatic;rally_ui_save();}
   else if(enter && sel==6){garage=(rally_garage){RALLY_GARAGE_ACTION,c->car,1,1};rally_profile_setup_store(&k->profile,1);rally_setup_editor_init(&setup_editor,&c->setup);page=2;sel=0;}else if(enter && sel==8){page=0;sel=0;}else if(enter && sel==7){if((c->car==4 && !k->profile.fifth[c->team]) || (c->mode==RALLY_CHAMPIONSHIP && league>k->profile.open_league)){snprintf(k->message,sizeof k->message,"NON DISPONIBILE: VINCI IL CAMPIONATO");continue;}if(c->mode==RALLY_CHAMPIONSHIP){k->league=league;if(k->profile.championship.active){page=7;sel=0;}else if(rally_championship_start(&k->profile,league,(uint32_t)SDL_GetTicks()|1)){rally_choice next;rally_championship_next(&k->profile,&next);rally_ui_save();if(!rally_ui_launch(next,0))return 1;page=RALLY_MENU_DISPATCH;continue;}}else{rally_ui_save();if(!rally_ui_launch(*c,0))return 1;page=RALLY_MENU_DISPATCH;continue;}}}

  else if(page==3){if((step||enter) && sel==0){c->music=!c->music;if(menu_audio)rally_cd_request(c->music && !k->cd_tray_open?3:0,1);}if((step||enter) && sel==1)c->difficulty=(c->difficulty+(step?step:1)+3)%3;if(enter && sel==2 && k->profile.championship.active){rally_choice next;if(rally_championship_next(&k->profile,&next)){k->result=0;k->continuing=1;*c=next;league=k->profile.championship.league;page=11;sel=0;}}if(enter && sel==3){page=5;sel=0;}if(enter && sel==4){page=17;sel=27;name_return=3;rally_name_init(&name_entry,k->profile.name);}if(enter && sel==5){page=16;sel=0;}if(enter && sel==6){rally_ui_save();page=0;sel=3;}if(enter && sel==7){rally_menu_launcher();return 0;}}
  else if(page==20 && enter){
   rally_menu_audio_play(&cues,(rally_menu_cue){.sample=sel==8?13:12});
   if(sel==8){if(enter){page=4;sel=0;}continue;}
   const int d=1;
   switch(sel){
    case 0:c->automatic=!c->automatic;break;
    case 1:c->detail=(c->detail+d+3)%3;break;
    case 2:{int i=0;while(i<3 && lap_values[i]!=c->laps)i++;c->laps=lap_values[(i+d+4)%4];break;}
    case 3:c->difficulty=(c->difficulty-d+3)%3;break;
    case 4:k->profile.battle_opponents=!k->profile.battle_opponents;break;
    case 5:c->hide_ghost=!c->hide_ghost;break;
    case 6:c->disable_damage=!c->disable_damage;break;
    case 7:c->music=!c->music;if(menu_audio)rally_cd_request(c->music && !k->cd_tray_open?3:0,1);break;
   }
   rally_ui_save();
  }

  else if(page==5 && enter){if(sel==7){page=3;sel=3;}else{rally_replay_info info;if(!rally_ui_replay_inspect(sel+1,&info)){snprintf(k->message,sizeof k->message,"REPLAY ASSENTE O DANNEGGIATO");continue;}k->result=0;if(!rally_ui_launch_private(&info))return 1;page=RALLY_MENU_DISPATCH;continue;}}
  else if(page==6 && enter){if(sel==1){rally_replay_info info;if(rally_ui_replay_inspect(k->race.track,&info)){if(!rally_ui_launch_private(&info))return 1;page=RALLY_MENU_DISPATCH;continue;}snprintf(k->message,sizeof k->message,"REPLAY NON DISPONIBILE");}else{k->result=0;page=0;sel=0;}}
  else if(page==7 && enter){if(sel==0){page=garage.stage==RALLY_GARAGE_SLOT?14:15;sel=garage.action;}else{rally_championship_start(&k->profile,k->league,(uint32_t)SDL_GetTicks()|1);rally_choice next;rally_championship_next(&k->profile,&next);rally_ui_save();if(!rally_ui_launch(next,0))return 1;page=RALLY_MENU_DISPATCH;continue;}}
 }
}
