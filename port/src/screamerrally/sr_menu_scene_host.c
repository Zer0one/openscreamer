#include "common/maths.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/render_format.h"
#include "host/port.h"
#include "common/backdrop.h"
#include "common/draw.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/view.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_menu_host.h"
#include "screamer2/s2_sim.h"
#include "screamerrally/sr_menu_scene.h"
#include "screamerrally/sr_menu_scene_host.h"
#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_race_host.h"
#include "screamerrally/sr_save_host.h"
#include "screamerrally/sr_sim_angles.h"
#include "screamerrally/sr_sim_drive.h"

/* Standalone scene/material adapter. All motion/layout arithmetic is typed C;
 * the shared mesh renderer is used without S2's converted menu runtime. */
static sr_menu_layout sr_room_layout;
int sr_room_ready,sr_room_team=-1,sr_room_page=-1,sr_room_selected=-1,sr_room_eye[3];
float sr_icon_angle[5],sr_map_phase;
sr_car_selector sr_selector;
static int sr_map_previous,sr_map_yaw;
float sr_cup_camera_z,sr_cup_heading_y,sr_cup_caption_y;
static int sr_cup_yaw;

/* A car's record keeps where it was last drawn and how far its reflections have slid (+0x24..+0x38),
 * from its loading on and through every page. The rate is the one the last race left. */
static rally_reflection_motion sr_menu_slide[5];
void sr_menu_slide_start(void){memset(sr_menu_slide,0,sizeof sr_menu_slide);}
/* STARTL 0x6d5e0, the objects alone, and 0x6d628, a room with them: the race's own routine. */
static void sr_draw_menu_objects(s2_menu_item *items,int count,const s2_menu_cam *camera,int room)
{
 for(int i=0;i<count;i++)if(!strncmp(items[i].name,"AUTO",4)){
  items[i].slide=sr_menu_slide[items[i].name[4]-'1'];items[i].slide.rate=sr_ui && sr_ui->reflection_rate>0?sr_ui->reflection_rate:.008f;
 }
 s2_menu_draw(items,count,camera,room);
 for(int i=0;i<count;i++)if(!strncmp(items[i].name,"AUTO",4))sr_menu_slide[items[i].name[4]-'1']=items[i].slide;
}

static void sr_award_cup(int league,float dt)
{
 if(sr_room_page!=18){
  sr_cup_camera_z=-5000; sr_cup_heading_y=-200; sr_cup_caption_y=400;
  sr_cup_yaw=128*league;
 }
 int rate=sr_easing_row(dt);
 float ease[100];sr_easing_coefficients(rate,ease);
 s2_menu_cam cam={0,0,(int)sr_cup_camera_z,{0,1024,0}};
 s2_menu_item cup={0};
 strcpy(cup.cont,"LOGO1");strcpy(cup.lib,"LOGO1/LOGO");
 snprintf(cup.name,sizeof cup.name,"A%dCOPPA",league+1);
 sr_cup_yaw=(int)(sr_cup_yaw+dt*512.)&2047;
 cup.a[1]=sr_cup_yaw;
 g_tri_n=0;g_tri_listing=0;g_clip[0]=0;g_clip[1]=FB_W;g_clip[2]=0;g_clip[3]=FB_H;g_oy=0;
 sr_draw_menu_objects(&cup,1,&cam,0);
 sr_cup_camera_z=(float)((sr_cup_camera_z+1250.)*ease[95]-1250.);
 sr_cup_heading_y=(float)((sr_cup_heading_y-2.)*ease[90]+2.);
 sr_cup_caption_y=(float)((sr_cup_caption_y-166.)*ease[90]+166.);
}
static int sr_room_layout_load(int team)
{
 char file[128];snprintf(file,sizeof file,"build/dec/GEN/P_%d.MCM",team+1);size_t size;
 unsigned char*data=sr_read_content(file,&size);if(!data)return 0;
 int ok=sr_menu_layout_read(data,size,&sr_room_layout);free(data);if(ok)sr_room_team=team;return ok;
}
/* STARTL 0x437dd and 0x43836. The 3D texels in set 1 index this
 * page palette. The BKK, FNT and SPR each carry independent RGB565 colours. */
char sr_active_palette[40];
static int sr_apply_room_palette(const char *file)
{
 if(os_highcolor())return 1;
 if(!strcmp(sr_active_palette,file))return 1;
 uint8_t dac[768];
 FILE *f=fopen(file,"rb");
 if(!f)return 0;
 int ok=fread(dac,1,sizeof dac,f)==sizeof dac;
 fclose(f);
 if(!ok)return 0;
 uint16_t colours[256];
 sr_menu_palette565(colours,dac);
 for(int i=0;i<256;i++)g_pal[i]=os_rgb565(colours[i]);
 snprintf(sr_active_palette,sizeof sr_active_palette,"%s",file);
 if(getenv("OS_S2MLOG"))printf("Rally menu palette: %s\n",file);
 return 1;
}
int sr_room_init(int team)
{
 if(!sr_room_layout_load(team) || !rally_load_visibility())return 0;
 if(!zb)zb=malloc(sizeof *zb*FB_MAXW*(FB_MAXH+TALL_ROWS));
 if(!idb)idb=malloc(sizeof *idb*FB_MAXW*(FB_MAXH+TALL_ROWS));if(!zb || !idb)return 0;
 g_focal_x=112.f*g_s;g_focal_y=g_focal_x/g_yd*video_y_scale();g_far_z=0;g_drawdist=DRAWDIST_FAR;g_detail=3;g_s2_cond=0;g_fade_on=0;
 if(!sr_apply_room_palette("build/dec/MENU11/MAP1.COL"))return 0;
 int component=os_highcolor()?0:-1;
 int blend[3]={component,component,component};s2_blend_make(blend,blend);g_have_smg=1;s2_dark_make();
 /* The room's Glide backdrop clears below the horizon with the colour of the
  * last circuit loaded (STRT3FX 0x7b2d1 reads 0x81e1c); the joints of its
  * floor show that colour, as they do in the original. */
 if(os_renderer() && sr_ui && sr_ui->glide_clear_set)g_ground_colour=(int)os_pixel565(sr_ui->glide_clear);
 sr_room_ready=1;sr_room_page=sr_room_selected=-1;return 1;
}
static int sr_room_palette(int page)
{
 const char *file;
 switch(page){
  case 17: file="build/dec/LOGO1/LOGO.COL"; break;
  case 0: case 18: file="build/dec/LOGO1/LOGO2.COL"; break;
  case 9: case 11: file="build/dec/MAPS1/MAPS.COL"; break;
  case 1: case 2: case 7: case 12: case 13: case 14: case 15:
   file="build/dec/MENU11/MAP3.COL"; break;
  default: return 1;
 }
 return sr_apply_room_palette(file);
}
float sr_room_look[2],sr_room_orbit,sr_garage_height,sr_garage_banner;
static int sr_room_eye_row;
static int sr_room_group(int page)
{
 return page==0?0:page==2?2:page==1 || page==14 || page==15?1:-1;
}
static int sr_room_turn_int(float angle){return (int)((double)angle*1024.*.318309873f)&2047;}
static float sr_room_turn_float(int angle){return (float)((double)angle*(1./1024)*3.14159274f);}
/* exit_opacity: how far the main page's fade has come, 0 while it is not leaving. */
int sr_room_draw(int page,int selection,const sr_choice*choice,float dt,int departing,float exit_opacity)
{
 if(!sr_room_ready && !sr_room_init(choice->team))return -1;
 if(!sr_room_palette(page))return -1;
 if(choice->team!=sr_room_team && !sr_room_layout_load(choice->team))return -1;
 if(page!=0 && page!=1 && page!=2 && page!=6 && page!=18 && page!=19 && page!=7 && page!=9 && page!=11 && page!=12 && page!=13 && page!=14 && page!=15){
  /* A flat page still leaves the previous 3D scene. In particular, returning
   * through Options must not reuse the name keyboard's departed tokens. */
  sr_room_page=page;sr_room_selected=selection;return 0;
 }
 if(page==6 || page==18 || page==19){
  if(page==18)sr_award_cup(sr_ui_championship(sr_ui)->league,dt);
  sr_room_page=page;return 1;
 }
 int group=page==0?0:page==2?2:1,selected=page==2?(selection<6?selection+1:7):page==0?selection:choice->car;
 if(page==9 || page==11 || page==12 || page==13) {
  s2_menu_item objects[2]={0};int count=1,eye[3],target[3];
  if(page==9 || page==11) {
   /* Original 0x34658: rotating AMAP models over BKK, fixed eye/target.
    * Retain original incoming/outgoing positions and 0x2add8 arithmetic. */
   int current=page==9?sr_track_order[selection]:choice->track-1;
   if(sr_room_page!=page)sr_map_yaw=0;
   sr_map_yaw=(int)(sr_map_yaw+(double)dt*256)&2047;
   int previous=current;
   const int zero[3]={0},high[3]={-12800,-51200,-12800},low[3]={-15360,-2560,0};
   const int *incoming=zero,*outgoing=zero;
   if(page==9){
    if(sr_room_page!=page){
     sr_map_previous=selection;
     sr_map_phase=1;
    }else if(selection!=sr_room_selected){
     sr_map_previous=sr_room_selected;
     sr_map_phase=0;
    }
    previous=sr_track_order[sr_map_previous];
    count=1+(selection!=sr_map_previous);
    incoming=selection>sr_map_previous?high:low;
    outgoing=selection>sr_map_previous?low:high;
   }
   for(int i=0;i<count;i++){
    s2_menu_item*o=objects+i;
    strcpy(o->cont,"MAPS1");strcpy(o->lib,"MAPS1/MAPS");
    snprintf(o->name,sizeof o->name,"AMAP%d-VS",(i?previous:current)+1);
    int position[3]={0};
    if(count==2 && !sr_menu_lerp(position,i?outgoing:zero,i?zero:incoming,sr_map_phase))return -1;
    o->x=position[0];o->y=position[1];o->z=position[2];o->a[1]=sr_map_yaw;
   }
   if(page==9)sr_map_phase=fminf(1,(float)(sr_map_phase+(double)dt*4));
   int e[3]={1104,3300,-1428},t[3]={1116,75,588};memcpy(eye,e,sizeof eye);memcpy(target,t,sizeof target);
  } else {
   /* 0x35b14 Arcade car selection: selected car at the origin, no room. */
   s2_menu_item*o=objects;strcpy(o->cont,"CARS101");snprintf(o->name,sizeof o->name,"AUTO%d",choice->car+1);snprintf(o->lib,sizeof o->lib,"CARS101/AUTO%d",choice->car+1);
   o->a[1]=sr_selector.yaw[choice->car];
   o->x=(int)sr_selector.position[0];o->y=(int)sr_selector.position[1];o->z=(int)sr_selector.position[2];
   eye[0]=0;eye[1]=800;eye[2]=-1100;
   target[0]=o->x-400;target[1]=o->y-100;target[2]=o->z;
  }
  float look[3];if(!sr_menu_look(look,target,eye))return -1;s2_menu_cam cam={eye[0],eye[1],eye[2],{0}};
  for(int k=0;k<3;k++)cam.a[k]=(int)((double)look[k]*1024./3.14159274f)&2047;
  g_tri_n=0;g_tri_listing=0;g_clip[0]=0;g_clip[1]=FB_W;g_clip[2]=0;g_clip[3]=FB_H;g_oy=0;
  sr_draw_menu_objects(objects,count,&cam,0);
  sr_room_page=page;sr_room_selected=page==9?selection:selected;return 1;
 }
 if(selected>=sr_room_layout.group[group].count)return -1;
 const sr_menu_group*layout=sr_room_layout.group+group;int target[3],eye[3];memcpy(target,layout->target[selected],sizeof target);
 float ease[100];int rate=sr_easing_row(dt);sr_easing_coefficients(rate,ease);
 int entering=sr_room_group(sr_room_page)!=group;
 float look[3];
 if(group==2){
  /* 0x333dc enters from the last eye while looking at the first part. */
  memcpy(eye,layout->eye[selected],sizeof eye);
  if(entering){memcpy(sr_room_eye,layout->eye[7],sizeof sr_room_eye);if(!sr_menu_look(look,layout->target[0],sr_room_eye))return -1;}
 }
 else if(!group){
  /* 0x30610 turns the eye by the garage's orbit phase and never advances it
   * (0x13491c is written at 0x32c98 only). It enters from the layout's eye. */
  int offset[3];memcpy(offset,layout->eye[selected],sizeof offset);offset[0]-=target[0];offset[2]-=target[2];
  if(entering){memcpy(sr_room_eye,layout->eye[selected],sizeof sr_room_eye);sr_room_eye_row=95;if(!sr_menu_look(look,target,sr_room_eye))return -1;}
  else if(selected!=sr_room_selected)sr_room_eye_row=85;
  if(!sr_menu_rotate(eye,offset,(float)((double)sr_room_orbit*6.28318548f)))return -1;eye[0]+=target[0];eye[2]+=target[2];
  if(departing)memcpy(eye,target,sizeof eye);
 }
 else {
  /* 0x31ff4: a 900-unit orbit about the selected car. Its height swings on
   * a phase of its own, which each change of car restarts at one eighth. */
  if(entering){
   int start[3]={target[0]+900,target[1]+360,target[2]};memcpy(sr_room_eye,start,sizeof start);
   sr_garage_height=0;sr_garage_banner=174;if(!sr_menu_look(look,target,sr_room_eye))return -1;
  }else if(selected!=sr_room_selected){sr_garage_height=.125f;sr_garage_banner=400;}
  int offset[3]={900,450,0};
  if(page!=14 && page!=15)offset[1]=(int)(sin((double)sr_garage_height*12.566370964050293f)*180.+360.);
  if(!sr_menu_rotate(eye,offset,(float)((double)sr_room_orbit*6.28318548f)))return -1;
  for(int k=0;k<3;k++)eye[k]+=target[k];
  sr_room_orbit=(float)(sr_room_orbit+dt*.05);if(sr_room_orbit>1)sr_room_orbit-=1;
  sr_garage_height=(float)(sr_garage_height+dt*.05);if(sr_garage_height>1)sr_garage_height-=1;
  sr_garage_banner=(float)((sr_garage_banner-174.)*ease[85]+174.);
 }
 int seen[3];memcpy(seen,sr_room_eye,sizeof seen);
 int coefficient=group?90:departing?98:sr_room_eye_row;if(!sr_menu_eye_ease(sr_room_eye,eye,ease[coefficient]))return -1;
 /* The view turns towards its target by the stored-angle helper 0x10110. The
  * garage and the setup page keep whole 2048ths between frames. */
 int turn_row=group==2?93:group?90:85+(int)(exit_opacity*12);
 if(entering)for(int k=0;k<2;k++){sr_room_look[k]=look[k];if(group)sr_room_look[k]=sr_room_turn_float(sr_room_turn_int(look[k]));}
 if(!sr_menu_look(look,target,sr_room_eye))return -1;
 s2_menu_cam cam={sr_room_eye[0],sr_room_eye[1],sr_room_eye[2],{0}};
 for(int k=0;k<2;k++){
  sr_room_look[k]=sr_angle_ease(sr_room_look[k],look[k],ease[turn_row]);
  cam.a[k]=sr_room_turn_int(sr_room_look[k]);
  if(group)sr_room_look[k]=sr_room_turn_float(cam.a[k]);
 }
 s2_menu_item objects[10]={0};
 for(int i=0;i<(group==2?1:5);i++) {
  s2_menu_item*o=objects+i;const int*position=sr_room_layout.group[group==2?1:group].target[i];o->x=position[0];o->y=position[1];o->z=position[2];
  if(group==0){strcpy(o->cont,"LOGO1");snprintf(o->name,sizeof o->name,"A%dOBJ",i+1);strcpy(o->lib,"LOGO1/LOGO");sr_icon_angle[i]=(float)((double)sr_icon_angle[i]+dt*(i==selected?512.:256.));if(sr_icon_angle[i]>2048)sr_icon_angle[i]-=2048;o->a[1]=(int)sr_icon_angle[i]&2047;}
  else {int model=group==2?choice->car:i;strcpy(o->cont,"CARS101");snprintf(o->name,sizeof o->name,"AUTO%d",model+1);snprintf(o->lib,sizeof o->lib,"CARS101/AUTO%d",model+1);if(group==2){const int*p=layout->target[0];o->x=p[0];o->y=p[1];o->z=p[2];o->a[1]=512;}}
 }
 g_tri_n=0;g_tri_listing=0;g_clip[0]=0;g_clip[1]=FB_W;g_clip[2]=0;g_clip[3]=FB_H;g_oy=0;
 int count=group==2?1:group?4+sr_ui->profile.fifth[choice->team]:5;
 if(group==1 && (os_highcolor() || os_renderer())){
  /* 0x324a7: behind each car in the list its shadow, 30 units lower and away from the eye.
   * It lies below the floor; the engine's order puts it over. STARTL and STARTH list it too and
   * show none: their menu is a 16-bit picture (0xb263c), where the see-through filler returns
   * without a pixel (0xbd803). */
  for(int i=count-1;i>=0;i--){
   s2_menu_item*o=objects+2*i+1;const int*car=layout->target[i];objects[2*i]=*o=objects[i];
   strcpy(o->cont,"MENU11");strcpy(o->name,"ASHADOW");strcpy(o->lib,"MENU11/MAP1");
   double x=seen[0]-car[0],z=seen[2]-car[2],length=sqrt(x*x+z*z),scale=length>0?30/length:0;
   o->x=(int)(car[0]-x*scale);o->y=car[1]-30;o->z=(int)(car[2]-z*scale);
  }
  count*=2;
 }
 sr_draw_menu_objects(objects,count,&cam,1);
 sr_room_page=page;sr_room_selected=selected;return 1;
}
static sr_menu_token sr_keyboard_tokens[34];
static char sr_keyboard_char[6];static int sr_keyboard_length;float sr_name_heading_y,sr_name_heading_decay;
int sr_room_name_release(void){return sr_menu_keyboard_release(sr_keyboard_tokens,&sr_ui->random_state);}
int sr_room_name_draw(const sr_name_entry*name,float dt,int leaving)
{
 sr_menu_token*tokens=sr_keyboard_tokens;
 if(!sr_room_ready && !sr_room_init(0))return -1;
 if(!sr_room_palette(17))return -1;
 if(sr_room_page!=17){
  if(!sr_menu_keyboard_init(tokens))return -1;
  sr_name_heading_y=2;
  for(int i=0;i<3;i++){memset(tokens+31+i,0,sizeof *tokens);tokens[31+i].position[1]=tokens[31+i].target[1]=-2000;sr_keyboard_char[i]=name->name[i];sr_keyboard_char[3+i]=0;}sr_keyboard_length=name->length;
 }
 if(!leaving && name->length>sr_keyboard_length){
  for(int i=sr_keyboard_length;i<name->length;i++){
   char ch=name->name[i];if(ch<'A' || ch>'Z')continue;sr_keyboard_char[3+i]=sr_keyboard_char[i];sr_keyboard_char[i]=ch;
   if(!sr_menu_letter_replace(tokens+28+i,tokens+31+i,tokens+ch-'A'))return -1;
  }
 }
 sr_keyboard_length=name->length;
 int rate=sr_easing_row(dt);float easing[100];sr_easing_coefficients(rate,easing);
 sr_name_heading_decay=easing[90];
 s2_menu_item objects[34]={0};int object_count=0;
 for(int i=0;i<34;i++){
  if(i>=31 && !sr_keyboard_char[i-28])continue;
  sr_menu_token*t=tokens+i;t->selected=!leaving && i==name->selected;if(i>=28 && i<31 && !leaving)t->kind=name->length==3?-2:i==28+name->length?-1:0;
  if(!sr_menu_token_step(t,dt,easing[88]))return -1;
  s2_menu_item*o=objects+object_count++;o->frame=t->selected || i>=28?0xffff:0;strcpy(o->cont,"LOGO1");strcpy(o->lib,"LOGO1/LOGO");
  if(i<26)snprintf(o->name,sizeof o->name,"A%c",'A'+i);
  else if(i<28)snprintf(o->name,sizeof o->name,"%s",i==26?"ADEL":"AENTER");
  else {char ch=sr_keyboard_char[i-28];snprintf(o->name,sizeof o->name,"A%c",ch>='A' && ch<='Z'?ch:'A');}
  o->x=(int)t->position[0];o->y=(int)t->position[1];o->z=(int)t->position[2];for(int k=0;k<3;k++)o->a[k]=(int)t->angle[k]&2047;
 }
 /* Original camera record at STARTL 0x351b0..0x351f8. */
 s2_menu_cam cam={0,1000,-3200,{10,1024,0}};g_tri_n=0;g_tri_listing=0;g_clip[0]=0;g_clip[1]=FB_W;g_clip[2]=0;g_clip[3]=FB_H;g_oy=0;sr_draw_menu_objects(objects,object_count,&cam,0);
 sr_room_page=17;return 1;
}

/*
 * THE STATE (engine/state.h) of the menu's room.
 *
 * What is read of the game's files -- the room's tables, the layout of the team's page -- is in
 * a state by what it is: read or not, and whose.  Reading the room sets the lens, the palette
 * and the tables made from it, so this stands ahead of the lists that have those.
 */
void sr_menu_room_things_state(os_state *io)
{
 int32_t ready=sr_room_ready,team=sr_room_team;
 os_state_number(io,&ready);os_state_number(io,&team);
 if(!os_state_reading(io))return;
 if(!ready){sr_room_ready=0;return;}
 if(team<0 || team>3){os_state_cannot(io,"The state names a team's room that is none.");return;}
 if(!(sr_room_ready?team==sr_room_team || sr_room_layout_load(team):sr_room_init(team)))
  os_state_cannot(io,"The menu's room could not be read again.");
}
/* what moves in it, from one picture to the next */
void sr_menu_scene_state_list(os_state *io)
{
 os_state_var(io,sr_room_page);os_state_var(io,sr_room_selected);os_state_var(io,sr_room_eye);
 os_state_var(io,sr_room_eye_row);os_state_var(io,sr_room_look);os_state_var(io,sr_room_orbit);
 os_state_var(io,sr_garage_height);os_state_var(io,sr_garage_banner);
 os_state_var(io,sr_icon_angle);os_state_var(io,sr_selector);os_state_var(io,sr_menu_slide);
 os_state_var(io,sr_map_phase);os_state_var(io,sr_map_previous);os_state_var(io,sr_map_yaw);
 os_state_var(io,sr_cup_camera_z);os_state_var(io,sr_cup_heading_y);os_state_var(io,sr_cup_caption_y);os_state_var(io,sr_cup_yaw);
 os_state_var(io,sr_keyboard_tokens);os_state_var(io,sr_keyboard_char);os_state_var(io,sr_keyboard_length);
 os_state_var(io,sr_name_heading_y);os_state_var(io,sr_name_heading_decay);
 os_state_text(io,sr_active_palette,sizeof sr_active_palette);
}
