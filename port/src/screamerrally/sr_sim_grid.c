#include "screamerrally/sr_sim_grid.h"
#include <math.h>
#include <string.h>
int rally_roster_models(int models[6],int selected,int mode,int league,int fifth,int difficulty)
{
 if(!models || selected<0 || selected>4 || mode<0 || mode>3 || league<0 || league>3 || fifth<0 || fifth>1 || difficulty<0 || difficulty>2)return 0;
 int result[6],next=(selected+1)%4,mod=mode==0 && league==3?5:4;
 result[0]=selected;
 for(int i=1;i<6;i++) {
  result[i]=next;next=(next+1)%mod;
  if(next==selected)next=(selected+1)%mod;
 }
 if(mode!=0 && fifth && difficulty==2)result[5]=4;
 memcpy(models,result,sizeof result);return 1;
}
int rally_grid_position(int out[2],float x,float z,float heading,int slot)
{
 if(!out || !isfinite(x) || !isfinite(z) || !isfinite(heading) || fabsf(x)>10000000 || fabsf(z)>10000000 || slot<0 || slot>5)return 0;
 double side=(slot%2*2-1)*1000.,along=slot*2000.;
 double a=(double)heading+1.5707963705062866f,b=(double)heading+3.1415927410125732f;
 float px=(float)((sin(a)*side+sin(b)*along)+x);
 float pz=(float)((double)z-(cos(b)*along+cos(a)*side));
 out[0]=(int)px;out[1]=(int)pz;return 1;
}

int rally_attack_position(int out[2],float x,float z,float heading,int side)
{
 if(!out || !isfinite(x) || !isfinite(z) || !isfinite(heading) || fabsf(x)>10000000 || fabsf(z)>10000000 || (unsigned)side>1)return 0;
 double a=(double)heading+1.5707963705062866f,d=(side*2-1)*1000.;
 out[0]=(int)(float)(sin(a)*d+x);out[1]=(int)(float)((double)z-cos(a)*d);return 1;
}
