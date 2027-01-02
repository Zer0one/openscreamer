/*
 * launcher_settings.c - the launcher's choices.  Game, edition, renderer and picture size, the
 * picture's two turns (mirrored, upside down: off unless chosen), and their file.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "host/clock.h"
#include "host/host.h"
#include "host/port.h"
#include "host/settings.h"
#include "common/glide/gpu_backend.h"
#include "common/glide/render_3dfx.h"
#include "screamer/s1_menu.h"
#include "launcher/launcher_profile.h"
#include "launcher/launcher_settings.h"
#include "common/detail.h"

/* the size of the picture that is kept: the launcher's RESOLUTION (launcher.cfg), so that a race begun
   from the command line has it too; without that file the older resolution= of openscreamer.cfg */
s1_menu_item g_page_game[6];
s1_menu_item g_page_launch_options[LAUNCH_SECTIONS+1]={{LAUNCH_LINE_SECTION,1,NULL,0},{LAUNCH_LINE_SECTION+1,1,NULL,0},{LAUNCH_LINE_SECTION+2,1,NULL,0},{LAUNCH_LINE_SECTION+3,1,NULL,0},{78,1,NULL,0}};
s1_menu_item g_page_launch_section[LAUNCH_OPTIONS_MOST];
const char *launcher_backend_word(int backend)
{ return backend==OS_BACKEND_CPU?"CPU":backend==OS_BACKEND_OPENGL?"OPENGL":"METAL"; }
/* each section's lines, in the core's order (0: no more), and the first that is shown */
static const int g_section[LAUNCH_SECTIONS][LAUNCH_OPTIONS_MOST+1]={
 {LAUNCH_LINE_NETWORK,LAUNCH_LINE_VERSION+1,LAUNCH_LINE_VERSION+2,LAUNCH_LINE_VERSION+3,LAUNCH_LINE_PHYSICS,LAUNCH_LINE_PHYSICS_2,LAUNCH_LINE_PHYSICS+1,LAUNCH_LINE_CARFIX,78},
 {74,LAUNCH_LINE_FRAMES,LAUNCH_LINE_DETAIL,LAUNCH_LINE_VIEW,81,82,75,76,LAUNCH_LINE_BACKEND,LAUNCH_LINE_LOGO,78},
 {LAUNCH_LINE_MUSIC,LAUNCH_LINE_MIXER,LAUNCH_LINE_MIXER+1,LAUNCH_LINE_MIXER+2,78},
 {LAUNCH_LINE_RUMBLE,78}
};
static int g_section_top[LAUNCH_SECTIONS];
static int section_lines(int section){int n=0;while(g_section[section][n])n++;return n;}
static int section_last_top(int section){const int n=section_lines(section)-LAUNCH_OPTIONS_SHOWN;return n>0?n:0;}
int *launcher_mixer(int line)
{ return line==LAUNCH_LINE_MIXER?&g_cfg.mix_cd:line==LAUNCH_LINE_MIXER+1?&g_cfg.mix_fx:line==LAUNCH_LINE_MIXER+2?&g_cfg.mix_fm:NULL; }
int launcher_options(int section)
{
 int n=0;
 for(const int*line=g_section[section]+g_section_top[section];*line && n<LAUNCH_OPTIONS_SHOWN;line++)g_page_launch_section[n++]=(s1_menu_item){*line,1,NULL,0};
 return n;
}
int launcher_options_move(int section,int by)
{
 const int top=g_section_top[section]+by;
 if(top<0 || top>section_last_top(section))return 0;
 g_section_top[section]=top;
 return 1;
}
int launcher_options_row(int section,int line)
{
 int *const top=&g_section_top[section];
 for(int i=0;g_section[section][i];i++)if(g_section[section][i]==line) {
  if(i<*top)*top=i;
  if(i>=*top+LAUNCH_OPTIONS_SHOWN)*top=i-LAUNCH_OPTIONS_SHOWN+1;
  return i-*top;
 }
 return 0;
}
void launcher_options_more(int section,int *above,int *below)
{
 *above=g_section_top[section]>0;
 *below=g_section_top[section]<section_last_top(section);
}
/* A version's name as short as the value's eight columns: what tells it from the game's other versions
   that were found.  The country ("USA" of "USA (1997-01)"); where another found has the same one, the date
   ("1996-10"), and where that is the same too the last thing said in the brackets, if it is more than the
   date ("SOLD OUT" of "Europe (1997-01, Sold Out Software)"); cut to the columns.  The foot of the page has
   the name whole. */
static void version_parts(const char*name,char*country,char*date,char*last,size_t size)
{
 const char*in=strstr(name," (");
 const int n=in?(int)(in-name):(int)strcspn(name,",");
 snprintf(country,size,"%.*s",n,name);
 in=in?in+2:"";
 snprintf(date,size,"%.*s",(int)strcspn(in,",)"),in);
 snprintf(last,size,"%.*s",(int)strcspn(in,")"),in);
 char*tail=NULL;
 for(char*p=last;(p=strstr(p,", "))!=NULL;)tail=p+=2;
 if(tail)memmove(last,tail,strlen(tail)+1);
}
static void version_brief(int game,char*out,size_t size)
{
 char mine[3][160],other[3][160];
 const int now=os_game_version(game);
 version_parts(os_game_version_name(game,now),mine[0],mine[1],mine[2],sizeof mine[0]);
 int part=0;
 for(int i=0;i<os_game_versions(game);i++) {
  if(i==now)continue;
  version_parts(os_game_version_name(game,i),other[0],other[1],other[2],sizeof other[0]);
  if(strcmp(other[0],mine[0]) || !mine[1][0])continue;
  const int same=!strcmp(other[1],mine[1]);
  if(part<1+same)part=1+same;
 }
 snprintf(out,size,"%s",mine[part]);
 if(strlen(out)>LAUNCH_OPTIONS_WIDE-LAUNCH_VALUE_AT)out[LAUNCH_OPTIONS_WIDE-LAUNCH_VALUE_AT]=0;
 for(size_t n=strlen(out);n && out[n-1]==' ';)out[--n]=0;
 for(char*p=out;*p;p++)if(*p>='a' && *p<='z')*p=(char)(*p-'a'+'A');
}
int launcher_line_version(int line)
{
 return line>LAUNCH_LINE_VERSION && line<=LAUNCH_LINE_VERSION+3?line-LAUNCH_LINE_VERSION:0;
}
void launcher_version_text(int game,char*out,size_t size)
{
 snprintf(out,size,"%s",os_game_version_name(game,os_game_version(game)));
 for(char*p=out;*p;p++)if(*p>='a' && *p<='z')*p=(char)(*p-'a'+'A');
 for(char*comma;(comma=strstr(out,", "))!=NULL && strlen(out)+2<size;){memmove(comma+3,comma+2,strlen(comma+2)+1);memcpy(comma," - ",3);}
}
struct launch g_launch;
void launcher_settings_load(void)
{
 if(g_launch.loaded)return;
 /* 3Dfx, where this build has it, and 65K colours until the player chooses otherwise, as in the core;
    a version without their files gets what it has (os_select_game_fit) */
 g_launch.res=g_cfg.res; g_launch.colors=1;
 g_launch.renderer=os_3dfx_available();g_launch.backend=os_backend();g_launch.frames=host_frame_rate_now();g_launch.car_fix=1;g_launch.detail=DETAIL_ULTRA;g_launch.rumble=1;
 /* Migrate the old saved variant only when no global preference file exists. */
 for(size_t i=0;i<OS_LAUNCH_PROFILES;i++)if(os_launch_profiles[i].saved_id==g_cfg.game && os_launch_profiles[i].highcolor) {
  g_launch.colors=os_launch_profiles[i].highcolor;g_launch.renderer=os_launch_profiles[i].renderer;
 }
 char path[1024],line[1000];
 snprintf(path,sizeof path,"%s/launcher.cfg",os_home_dir());
 FILE*f=fopen(path,"r");
 if(f) {
  while(fgets(line,sizeof line,f)) {
   char*word=line,*text=strchr(line,'=');
   if(!text)continue;
   *text++=0;text[strcspn(text,"\r\n")]=0;
   const int value=atoi(text);
   /* (texts: the version of each game chosen last, and where a disc image was last picked) */
   if(!strncmp(word,"version_",8) && word[8]>='1' && word[8]<='3' && !word[9])snprintf(g_launch.version[word[8]-'0'],sizeof g_launch.version[0],"%s",text);
   if(!strcmp(word,"image_folder"))snprintf(g_launch.image_folder,sizeof g_launch.image_folder,"%s",text);
   if(!strcmp(word,"resolution"))g_launch.res=value!=0;
   if(!strcmp(word,"colors"))g_launch.colors=value!=0;
   if(!strcmp(word,"renderer"))g_launch.renderer=value!=0;
   if(!strcmp(word,"backend") && os_gpu_backend_available(value))g_launch.backend=value;
   if(!strcmp(word,"frame_rate"))g_launch.frames=value==HOST_RATE_FAST || value==HOST_RATE_SLOW?value:HOST_RATE;
   if(!strcmp(word,"screamer_physics"))g_launch.physics=screamer_physics_of(value);
   if(!strcmp(word,"screamer2_physics"))g_launch.physics_2=screamer2_physics_of(value);
   if(!strcmp(word,"rally_physics"))g_launch.rally_physics=rally_physics_of(value);
   if(!strcmp(word,"damaged_car_fix"))g_launch.car_fix=value!=0;
   if(!strcmp(word,"detail"))g_launch.detail=value>=0 && value<DETAIL_LEVELS?value:DETAIL_ULTRA;
   if(!strcmp(word,"default_view"))g_launch.view=value>=1 && value<=4?value:0;
   if(!strcmp(word,"rumble"))g_launch.rumble=value!=0;
   if(!strcmp(word,"mirrored"))g_launch.mirror=value!=0;
   if(!strcmp(word,"upside_down"))g_launch.updown=value!=0;
  }
  fclose(f);
 }
 /* the version of each game that was chosen last, if it is still found */
 for(int game=1;game<=3;game++)for(int i=0;i<os_game_versions(game);i++)
  if(g_launch.version[game][0] && !strcmp(os_game_version_key(game,i),g_launch.version[game]))os_game_version_choose(game,i);
 host_frame_rate(g_launch.frames);
 g_launch.loaded=1;
}
void launcher_settings_save(void)
{
 char path[1024],temporary[1060];
 snprintf(path,sizeof path,"%s/launcher.cfg",os_home_dir());
 snprintf(temporary,sizeof temporary,"%s.tmp.%ld",path,(long)getpid());
 FILE*f=fopen(temporary,"w");
 if(!f){perror("launcher preferences");return;}
 fprintf(f,"resolution=%d\ncolors=%d\nrenderer=%d\nbackend=%d\nframe_rate=%d\nmirrored=%d\nupside_down=%d\nscreamer_physics=%d\nscreamer2_physics=%d\nrally_physics=%d\ndamaged_car_fix=%d\ndetail=%d\ndefault_view=%d\nrumble=%d\n",
         g_launch.res,g_launch.colors,g_launch.renderer,g_launch.backend,g_launch.frames,g_launch.mirror,g_launch.updown,screamer_physics_of(g_launch.physics),screamer2_physics_of(g_launch.physics_2),rally_physics_of(g_launch.rally_physics),g_launch.car_fix!=0,g_launch.detail,g_launch.view,g_launch.rumble!=0);
 for(int game=1;game<=3;game++) {
  /* (a game found in one version has nothing chosen: what was kept for it stays; so does it for a disc
     image the player opened, which is not kept) */
  const char*key=os_game_versions(game)>1?os_game_version_key(game,os_game_version(game)):"";
  if(key[0])snprintf(g_launch.version[game],sizeof g_launch.version[0],"%s",key);
  if(g_launch.version[game][0])fprintf(f,"version_%d=%s\n",game,g_launch.version[game]);
 }
 if(g_launch.image_folder[0])fprintf(f,"image_folder=%s\n",g_launch.image_folder);
 int failed=fflush(f);
 if(!failed)failed=fsync(fileno(f));
 if(fclose(f))failed=1;
 if(!failed && rename(temporary,path))perror("launcher preferences");
}
static int launcher_file(void)
{
 char path[1024];struct stat st;
 snprintf(path,sizeof path,"%s/launcher.cfg",os_home_dir());
 return !stat(path,&st);
}
/* THE RACES' STEPS A SECOND (host/settings.h): the PHYS lines, the three switches for one run */
int screamer_physics_of(int steps){return steps==50?50:30;}
int screamer2_physics_of(int steps){return steps==20 || steps==40?steps:30;}
int rally_physics_of(int steps){return steps==40 || steps==50?steps:30;}
int screamer_physics(void)
{
 const char*run=getenv("OS_S1PHYSICS");
 if(run)return screamer_physics_of(atoi(run));
 launcher_settings_load();
 return screamer_physics_of(g_launch.physics);
}
int screamer2_physics(void)
{
 const char*run=getenv("OS_S2PHYSICS");
 if(run)return screamer2_physics_of(atoi(run));
 launcher_settings_load();
 return screamer2_physics_of(g_launch.physics_2);
}
int rally_physics(void)
{
 const char*run=getenv("OS_RALLYPHYSICS");
 if(run)return rally_physics_of(atoi(run));
 launcher_settings_load();
 return rally_physics_of(g_launch.rally_physics);
}
/* THE DAMAGED CAR'S FIX (host/settings.h): the CAR FIX line, the switch for one run */
int damaged_car_fix(void)
{
 const char*run=getenv("OS_CARFIX");
 if(run)return atoi(run)!=0;
 launcher_settings_load();
 return g_launch.car_fix;
}
/* THE VIEW A RACE STARTS IN (host/settings.h): the VIEW line, the switch for one run */
int default_view(void)
{
 const char*run=getenv("OS_DEFAULTVIEW");
 if(run){const int view=atoi(run);return view>=1 && view<=4?view:0;}
 launcher_settings_load();
 return g_launch.view;
}
/* THE CONTROLLERS' RUMBLE (host/settings.h): the RUMBLE line */
int gamepad_rumble(void)
{
 launcher_settings_load();
 return g_launch.rumble;
}
int launcher_res(void)
{
 if(launcher_file()){launcher_settings_load();return g_launch.res;}
 return g_cfg.res;
}
void launcher_res_low(void)
{
 if(!launcher_file())return;
 launcher_settings_load();g_launch.res=0;launcher_settings_save();
}
void launcher_options_text(void)
{
 /* 3Dfx has one size, 640 x 480, and no setting for it (S2_3DFX, STRT3FX): the row says so and
    is not a choice while RENDER is 3DFX.  The software size stays kept under it -- it is the
    launcher's own and Screamer's, which has no 3Dfx program. */
 static const char*const game_word[4]={"","SCREAMER","SCREAMER 2","RALLY"};      /* (the words have ten columns) */
#define OPTION(line,word,value) snprintf(g_menu_text[line],40,"%-*s%*s",LAUNCH_VALUE_AT,word,LAUNCH_OPTIONS_WIDE-LAUNCH_VALUE_AT,value)
 OPTION(74,"RESOLUTION",g_launch.renderer?"640X480":g_launch.res?"640X400":"320X200");
 OPTION(75,"COLORS",g_launch.colors?"65K":"256");
 OPTION(76,"RENDER",g_launch.renderer?"3DFX":"SOFTWARE");
 OPTION(LAUNCH_LINE_BACKEND,"BACKEND",launcher_backend_word(g_launch.backend));
 strcpy(g_menu_text[78],"BACK");
 OPTION(LAUNCH_LINE_FRAMES,"FRAME RATE",g_launch.frames==HOST_RATE_FAST?"60HZ":g_launch.frames==HOST_RATE_SLOW?"30HZ":"50HZ");
 static const char*const detail_word[DETAIL_LEVELS]={"LOW","MID","HIGH","ULTRA","ULTRA+"};
 OPTION(LAUNCH_LINE_DETAIL,"DETAIL",detail_word[g_launch.detail]);
 static const char*const view_word[5]={"LAST","ROAD","COCKPIT","NEAR","FAR"};
 OPTION(LAUNCH_LINE_VIEW,"VIEW",view_word[g_launch.view]);
 OPTION(LAUNCH_LINE_RUMBLE,"RUMBLE",g_launch.rumble?"ON":"OFF");
 OPTION(81,"MIRROR",g_launch.mirror?"ON":"OFF");
 OPTION(82,"UPDOWN",g_launch.updown?"ON":"OFF");
 OPTION(LAUNCH_LINE_LOGO,"3DFX LOGO",g_cfg.logo?"AUTO":"OFF");
 char steps[3][8];
 snprintf(steps[0],sizeof steps[0],"%dHZ",screamer_physics_of(g_launch.physics));
 snprintf(steps[1],sizeof steps[1],"%dHZ",rally_physics_of(g_launch.rally_physics));
 OPTION(LAUNCH_LINE_PHYSICS,"PHYSICS 1",steps[0]);
 snprintf(steps[2],sizeof steps[2],"%dHZ",screamer2_physics_of(g_launch.physics_2));
 OPTION(LAUNCH_LINE_PHYSICS_2,"PHYSICS 2",steps[2]);
 OPTION(LAUNCH_LINE_PHYSICS+1,"PHYSICS R",steps[1]);      /* (which game's: the foot of the page) */
 OPTION(LAUNCH_LINE_NETWORK,"NET FIXES",g_cfg.network_fixes?"ON":"OFF");
 OPTION(LAUNCH_LINE_CARFIX,"CAR FIX",g_launch.car_fix?"ON":"OFF");
 /* a game's version: its name made short for the value's columns (the foot of the page has it whole) */
 for(int game=1;game<=3;game++) {
  char name[160];
  version_brief(game,name,sizeof name);
  OPTION(LAUNCH_LINE_VERSION+game,game_word[game],os_game_available(game)?name:"-");     /* (a game that was not found: nothing to choose) */
 }
 OPTION(LAUNCH_LINE_MUSIC,"MUSIC",g_cfg.music_from==MUSIC_FROM_FM?"FM":g_cfg.music_from==MUSIC_FROM_CD?"CD":"AUTO");     /* (Screamer's alone: the foot says so, as with FM VOLUME) */
 static const char*const mixer_word[3]={"CD VOLUME","FX VOLUME","FM VOLUME"};
 for(int i=0;i<3;i++) {
  char percent[8];
  snprintf(percent,sizeof percent,"%d",*launcher_mixer(LAUNCH_LINE_MIXER+i));
  OPTION(LAUNCH_LINE_MIXER+i,mixer_word[i],percent);
 }
#undef OPTION
}
void launcher_picture_options(void)
{
 if(g_launch.mirror)setenv("OS_MIRROR","1",1);else unsetenv("OS_MIRROR");
 if(g_launch.updown)setenv("OS_UPDOWN","1",1);else unsetenv("OS_UPDOWN");
}
int launcher_entries(void)
{
 int n=0;
 for(int game=1;game<=3;game++) {
  if(os_game_available(game))g_page_game[n++]=(s1_menu_item){game==1?66:game==2?67:71,1,NULL,0};
 }
 if(host_file_window())g_page_game[n++]=(s1_menu_item){LAUNCH_LINE_IMAGE,1,NULL,0};
 g_page_game[n++]=(s1_menu_item){79,1,NULL,0};
 g_page_game[n++]=(s1_menu_item){83,1,NULL,0};
 return n;
}
int launcher_selection(int saved)
{
 int game=1,n=launcher_entries();
 for(size_t i=0;i<OS_LAUNCH_PROFILES;i++)if(os_launch_profiles[i].saved_id==saved)game=os_launch_profiles[i].game;
 int label=game==1?66:game==2?67:71;
 for(int row=0;row<n;row++)if(g_page_game[row].line==label)return row;
 return 0;
}
