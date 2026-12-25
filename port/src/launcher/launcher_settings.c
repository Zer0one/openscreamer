/*
 * launcher_settings.c - the launcher's choices.  Game, edition, renderer and picture size, the
 * picture's two turns (mirrored, upside down: off unless chosen), and their file.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "host/port.h"
#include "host/settings.h"
#include "common/glide/gpu_backend.h"
#include "screamer/s1_menu.h"
#include "launcher/launcher_profile.h"
#include "launcher/launcher_settings.h"

/* the size of the picture that is kept: the launcher's SCREEN (launcher.cfg), so that a race begun
   from the command line has it too; without that file the older resolution= of openscreamer.cfg */
s1_menu_item g_page_game[5];
s1_menu_item g_page_launch_options[] = {
 {74,1,NULL,0},{75,1,NULL,0},{76,1,NULL,0},{81,1,NULL,0},{82,1,NULL,0},{77,1,NULL,0},{78,1,NULL,0}
};
struct launch g_launch;
void launcher_settings_load(void)
{
 if(g_launch.loaded)return;
 g_launch.res=g_cfg.res; g_launch.colors=os_highcolor();
 g_launch.renderer=os_renderer();g_launch.backend=os_backend();
 /* Migrate the old saved variant only when no global preference file exists. */
 for(size_t i=0;i<OS_LAUNCH_PROFILES;i++)if(os_launch_profiles[i].saved_id==g_cfg.game) {
  g_launch.colors=os_launch_profiles[i].highcolor;g_launch.renderer=os_launch_profiles[i].renderer;
 }
 char path[1024],word[40];int value;
 snprintf(path,sizeof path,"%s/launcher.cfg",os_home_dir());
 FILE*f=fopen(path,"r");
 if(f) {
  while(fscanf(f,"%39[^=]=%d\n",word,&value)==2) {
   if(!strcmp(word,"resolution"))g_launch.res=value!=0;
   if(!strcmp(word,"colors"))g_launch.colors=value!=0;
   if(!strcmp(word,"renderer"))g_launch.renderer=value!=0;
   if(!strcmp(word,"backend") && os_gpu_backend_available(value))g_launch.backend=value;
   if(!strcmp(word,"mirrored"))g_launch.mirror=value!=0;
   if(!strcmp(word,"upside_down"))g_launch.updown=value!=0;
  }
  fclose(f);
 }
 g_launch.loaded=1;
}
void launcher_settings_save(void)
{
 char path[1024],temporary[1060];
 snprintf(path,sizeof path,"%s/launcher.cfg",os_home_dir());
 snprintf(temporary,sizeof temporary,"%s.tmp.%ld",path,(long)getpid());
 FILE*f=fopen(temporary,"w");
 if(!f){perror("launcher preferences");return;}
 fprintf(f,"resolution=%d\ncolors=%d\nrenderer=%d\nbackend=%d\nmirrored=%d\nupside_down=%d\n",
         g_launch.res,g_launch.colors,g_launch.renderer,g_launch.backend,g_launch.mirror,g_launch.updown);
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
 snprintf(g_menu_text[74],40,"SCREEN %8s",g_launch.renderer?"640X480":g_launch.res?"640X400":"320X200");
 snprintf(g_menu_text[75],40,"COLORS %8s",g_launch.colors?"65K":"256");
 snprintf(g_menu_text[76],40,"RENDER %8s",g_launch.renderer?"3DFX":"SOFTWARE");
 snprintf(g_menu_text[77],40,"BACKEND%8s",g_launch.backend==OS_BACKEND_OPENGL?"OPENGL":"METAL");
 strcpy(g_menu_text[78],"BACK");
 snprintf(g_menu_text[81],40,"MIRROR %8s",g_launch.mirror?"ON":"OFF");
 snprintf(g_menu_text[82],40,"UPDOWN %8s",g_launch.updown?"ON":"OFF");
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
