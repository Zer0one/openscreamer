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
#include "screamerrally/sr_menu_scene_host.h"
#include "screamerrally/sr_menu_state.h"

/* The descriptor indices on a mesh stay valid when another bank is
 * released. Re-entry uses the same range and new texture storage. */
static int sr_menu_materials(const char *lib,int acquire)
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

static int sr_menu_mesh(const char *cont,const char *name,const char *lib,int acquire)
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

static int sr_menu_geometry_bank(int bank,int acquire)
{
 char name[24],lib[40];
 switch(bank){
 case 5:{
  int base=sr_menu_materials("MENU11/MAP1",acquire);
  if(acquire){
   if(base<0 || scene_load(&g_s2m_scene,"build/dec/MENU11",1)<=0)return 0;
   for(int i=0;i<g_s2m_scene.model_count;i++)mesh_rebase(g_s2m_scene.models+i,base);
   g_s2m_have_scene=1;
   g_s2m_have_sky=sky_load(&g_s2m_sky,"build/dec/MENU11/MAP1.BCK")==0;
   if(!g_s2m_have_sky)return 0;
  }else{
   scene_release(&g_s2m_scene);
   free(g_s2m_sky.pix);
   memset(&g_s2m_scene,0,sizeof g_s2m_scene);          /* (nothing of a room that is gone stays: a state has no room for it) */
   memset(&g_s2m_sky,0,sizeof g_s2m_sky);
   g_s2m_have_scene=g_s2m_have_sky=0;
  }
  if(!sr_menu_mesh("MENU11","ASHADOW","MENU11/MAP1",acquire))return 0;
  if(sr_menu_materials("LOGO1/LOGO",acquire)<0)return 0;
  for(int i=1;i<=5;i++){
   snprintf(name,sizeof name,"A%dOBJ",i);
   if(!sr_menu_mesh("LOGO1",name,"LOGO1/LOGO",acquire))return 0;
  }
  for(int i=1;i<=4;i++){
   snprintf(name,sizeof name,"A%dCOPPA",i);
   if(!sr_menu_mesh("LOGO1",name,"LOGO1/LOGO",acquire))return 0;
  }
  break;
 }
 case 6:
  for(int i=1;i<=5;i++){
   snprintf(name,sizeof name,"AUTO%d",i);
   snprintf(lib,sizeof lib,"CARS101/%s",name);
   if(sr_menu_materials(lib,acquire)<0 || !sr_menu_mesh("CARS101",name,lib,acquire))return 0;
  }
  {
   int base=sr_menu_materials("ENVM11/ENV",acquire);
   if(base<0)return 0;
   g_env_mat=acquire?base:-1;
   if(acquire)sr_menu_slide_start();
  }
  break;
 case 7:
  if(sr_menu_materials("LOGO1/LOGO",acquire)<0)return 0;
  for(int i=0;i<28;i++){
   if(i<26)snprintf(name,sizeof name,"A%c",'A'+i);
   else snprintf(name,sizeof name,"%s",i==26?"ADEL":"AENTER");
   if(!sr_menu_mesh("LOGO1",name,"LOGO1/LOGO",acquire))return 0;
  }
  break;
 case 9:
  if(sr_menu_materials("MAPS1/MAPS",acquire)<0)return 0;
  for(int i=0;i<7;i++){
   snprintf(name,sizeof name,"AMAP%d-VS",sr_track_order[i]+1);
   if(!sr_menu_mesh("MAPS1",name,"MAPS1/MAPS",acquire))return 0;
  }
  break;
 }
 return 1;
}

int sr_menu_geometry_list(unsigned *active,const unsigned char *list,int acquire)
{
 for(;*list;list++){
  int bank=*list;
  if(bank!=5 && bank!=6 && bank!=7 && bank!=9)continue;
  unsigned bit=1u<<bank;
  if(((*active & bit)!=0)==acquire)continue;
  if(!sr_menu_geometry_bank(bank,acquire))return 0;
  *active^=bit;
 }
 return 1;
}

/*
 * THE STATE (engine/state.h) of what the menu has read of the game's files: its banks in hand,
 * and the material libraries in the order they first came, each with the number of its first
 * material and whether it is read now -- by name, never the files' bytes.  Read where other
 * things are in hand, everything is let go and the state's banks and libraries are read again,
 * so that every material has its number again.
 */
typedef struct {
 int32_t active,count,materials,spare;
 struct { char lib[32]; int32_t base,count,read,spare; } mlb[48];
} sr_menu_things;
static void sr_menu_things_now(sr_menu_things *t,unsigned active)
{
 memset(t,0,sizeof *t);
 t->active=(int32_t)active;t->count=g_s2m_nmlb;t->materials=g_nmat;
 for(int i=0;i<g_s2m_nmlb && i<48;i++){
  strncpy(t->mlb[i].lib,g_s2m_mlb[i].lib,sizeof t->mlb[i].lib-1);
  t->mlb[i].base=g_s2m_mlb[i].base;t->mlb[i].count=g_s2m_mlb[i].count;t->mlb[i].read=g_s2m_mlb[i].storage!=NULL;
 }
}
void sr_menu_banks_state(os_state *io,unsigned *active)
{
 static const unsigned char banks[]={5,6,7,9,0};
 sr_menu_things now,is;
 sr_menu_things_now(&now,*active);
 is=now;
 os_state_var(io,is);
 if(!os_state_reading(io) || !memcmp(&is,&now,sizeof is))return;
 int fits=is.count>=0 && is.count<=48 && is.materials>=0 && is.materials<=MAT_MAX;
 for(int i=0;fits && i<is.count;i++){
  is.mlb[i].lib[sizeof is.mlb[i].lib-1]=0;
  fits=is.mlb[i].base>=0 && is.mlb[i].count>=0 && is.mlb[i].base+is.mlb[i].count<=is.materials;
 }
 if(!fits){os_state_cannot(io,"The state names materials of the menu that cannot be.");return;}
 /* everything in hand is let go */
 sr_menu_geometry_list(active,banks,0);
 for(int i=0;i<g_s2m_nmesh;i++)if(g_s2m_mesh[i].ok)mesh_drop(&g_s2m_mesh[i].m);
 memset(g_s2m_mesh,0,sizeof g_s2m_mesh);g_s2m_nmesh=0;
 for(int i=0;i<g_s2m_nmlb;i++)if(g_s2m_mlb[i].storage)sr_menu_materials(g_s2m_mlb[i].lib,0);
 memset(g_s2m_mlb,0,sizeof g_s2m_mlb);
 /* the libraries' numbers as the state has them, then its banks, then each library read or not */
 for(int i=0;i<is.count;i++){
  memcpy(g_s2m_mlb[i].lib,is.mlb[i].lib,sizeof g_s2m_mlb[i].lib);
  g_s2m_mlb[i].base=is.mlb[i].base;g_s2m_mlb[i].count=is.mlb[i].count;
 }
 g_s2m_nmlb=is.count;
 g_nmat=is.materials;
 int ok=1;
 for(const unsigned char *bank=banks;*bank;bank++){
  if(!(is.active & 1<<*bank))continue;
  ok=sr_menu_geometry_bank(*bank,1) && ok;
  *active|=1u<<*bank;
 }
 for(int i=0;i<is.count;i++)
  if((g_s2m_mlb[i].storage!=NULL)!=(is.mlb[i].read!=0))ok=sr_menu_materials(g_s2m_mlb[i].lib,is.mlb[i].read!=0)>=0 && ok;
 g_nmat=is.materials;
 if(!ok)os_state_cannot(io,"The menu's files could not be read again.");
}
