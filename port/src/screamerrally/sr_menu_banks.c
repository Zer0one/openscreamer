#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/port.h"
#include "common/backdrop.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/scene.h"
#include "screamer2/s2_menu_host.h"
#include "screamerrally/sr_menu_banks.h"
#include "screamerrally/sr_menu_state.h"

/* The descriptor indices on a mesh stay valid when another bank is
 * released. Re-entry uses the same range and new texture storage. */
static int rally_menu_materials(const char *lib,int acquire)
{
 int i=0;
 while(i<g_s2m_nmlb && strcmp(g_s2m_mlb[i].lib,lib))i++;
 if(i==g_s2m_nmlb){
  if(!acquire || i==(int)(sizeof g_s2m_mlb/sizeof *g_s2m_mlb))return -1;
  snprintf(g_s2m_mlb[i].lib,sizeof g_s2m_mlb[i].lib,"%s",lib);
  g_s2m_mlb[i].base=g_nmat;
  ++g_s2m_nmlb;
 }
 int base=g_s2m_mlb[i].base;
 if(acquire && !g_s2m_mlb[i].storage){
  char file[96];
  snprintf(file,sizeof file,"build/dec/%s.MLB",lib);
  int high=g_nmat;
  if(!mlb_read(file,base,&g_s2m_mlb[i].storage))return -1;
  g_s2m_mlb[i].count=g_nmat-base;
  if(high>g_nmat)g_nmat=high;
 }else if(!acquire && g_s2m_mlb[i].storage){
  if(g_env_mat==base)g_env_mat=-1;
  if(g_mlb==g_s2m_mlb[i].storage)g_mlb=NULL;
  memset(g_mat+base,0,g_s2m_mlb[i].count*sizeof *g_mat);
  free(g_s2m_mlb[i].storage);
  g_s2m_mlb[i].storage=NULL;
  ++g_rally_menu_bank_revision;
 }
 return base;
}

static int rally_menu_mesh(const char *cont,const char *name,const char *lib,int acquire)
{
 if(acquire)return s2_menu_mesh(cont,name,lib)!=NULL;
 char key[64];
 snprintf(key,sizeof key,"%s/%s@%s",cont,name,lib);
 for(int i=0;i<g_s2m_nmesh;i++){
  if(strcmp(g_s2m_mesh[i].key,key))continue;
  mesh_drop(&g_s2m_mesh[i].m);
  memset(&g_s2m_mesh[i],0,sizeof g_s2m_mesh[i]);
  break;
 }
 return 1;
}

static int rally_menu_geometry_bank(int bank,int acquire)
{
 char name[24],lib[40];
 switch(bank){
 case 5:{
  int base=rally_menu_materials("MENU11/MAP1",acquire);
  if(acquire){
   if(base<0 || scene_load(&g_s2m_scene,"build/dec/MENU11",1)<=0)return 0;
   for(int i=0;i<g_s2m_scene.rally_model_count;i++)mesh_rebase(g_s2m_scene.rally_models+i,base);
   g_s2m_have_scene=1;
   g_s2m_have_sky=sky_load(&g_s2m_sky,"build/dec/MENU11/MAP1.BCK")==0;
   if(!g_s2m_have_sky)return 0;
  }else{
   scene_release_rally(&g_s2m_scene);
   free(g_s2m_sky.pix);
   g_s2m_sky.pix=NULL;g_s2m_have_scene=g_s2m_have_sky=0;
  }
  if(!rally_menu_mesh("MENU11","ASHADOW","MENU11/MAP1",acquire))return 0;
  if(rally_menu_materials("LOGO1/LOGO",acquire)<0)return 0;
  for(int i=1;i<=5;i++){
   snprintf(name,sizeof name,"A%dOBJ",i);
   if(!rally_menu_mesh("LOGO1",name,"LOGO1/LOGO",acquire))return 0;
  }
  for(int i=1;i<=4;i++){
   snprintf(name,sizeof name,"A%dCOPPA",i);
   if(!rally_menu_mesh("LOGO1",name,"LOGO1/LOGO",acquire))return 0;
  }
  break;
 }
 case 6:
  for(int i=1;i<=5;i++){
   snprintf(name,sizeof name,"AUTO%d",i);
   snprintf(lib,sizeof lib,"CARS101/%s",name);
   if(rally_menu_materials(lib,acquire)<0 || !rally_menu_mesh("CARS101",name,lib,acquire))return 0;
  }
  {
   int base=rally_menu_materials("ENVM11/ENV",acquire);
   if(base<0)return 0;
   g_env_mat=acquire?base:-1;
  }
  break;
 case 7:
  if(rally_menu_materials("LOGO1/LOGO",acquire)<0)return 0;
  for(int i=0;i<28;i++){
   if(i<26)snprintf(name,sizeof name,"A%c",'A'+i);
   else snprintf(name,sizeof name,"%s",i==26?"ADEL":"AENTER");
   if(!rally_menu_mesh("LOGO1",name,"LOGO1/LOGO",acquire))return 0;
  }
  break;
 case 9:
  if(rally_menu_materials("MAPS1/MAPS",acquire)<0)return 0;
  for(int i=0;i<7;i++){
   snprintf(name,sizeof name,"AMAP%d-VS",rally_track_order[i]+1);
   if(!rally_menu_mesh("MAPS1",name,"MAPS1/MAPS",acquire))return 0;
  }
  break;
 }
 return 1;
}

int rally_menu_geometry_list(unsigned *active,const unsigned char *list,int acquire)
{
 for(;*list;list++){
  int bank=*list;
  if(bank!=5 && bank!=6 && bank!=7 && bank!=9)continue;
  unsigned bit=1u<<bank;
  if(((*active & bit)!=0)==acquire)continue;
  if(!rally_menu_geometry_bank(bank,acquire))return 0;
  *active^=bit;
 }
 return 1;
}
