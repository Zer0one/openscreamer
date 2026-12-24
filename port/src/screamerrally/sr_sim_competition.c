#include "screamerrally/sr_sim_competition.h"
#include "screamerrally/sr_sim_car.h"
#include <math.h>
#include <string.h>
#include <ctype.h>
static int section(const char*text,size_t size,const char*name,float*out,int count)
{
 size_t p=0;int active=0,n=0;
 while(p<size){while(p<size && isspace((unsigned char)text[p]))p++;if(p==size)break;if(text[p]=='*'){while(p<size && text[p]!='\n')p++;continue;}
  size_t start=p;while(p<size && !isspace((unsigned char)text[p]))p++;size_t length=p-start;
  if(!active){if(strlen(name)==length && !memcmp(text+start,name,length))active=1;continue;}
  if(length==8 && !memcmp(text+start,"END_LIST",8))return n==count;
  if(n>=count || length<2 || text[start]!='f' || !rally_decimal_read(text+start+1,length-1,out+n))return 0;n++;
 }return 0;
}
static int config_valid(const rally_competition_config*c)
{
 if(!c || !isfinite(c->spacing_km) || c->spacing_km<=0 || c->spacing_km>100 || !isfinite(c->spacing_strength) || c->spacing_strength<0 || c->spacing_strength>10 || !isfinite(c->overtake_seconds) || c->overtake_seconds<=0 || c->overtake_seconds>10000)return 0;
 for(int i=0;i<3;i++)for(int j=0;j<7;j++)if(!isfinite(c->skills[i][j]) || c->skills[i][j]<0 || c->skills[i][j]>100)return 0;return 1;
}
int rally_competition_read(const char*t,size_t n,rally_competition_config*out)
{
 if(!t || !out || !n || n>1048576)return 0;rally_competition_config c={0};float spacing[3];
 if(!section(t,n,"SKILLS",c.skills[0],21) || !section(t,n,"DISTANCER",spacing,3))return 0;c.spacing_km=spacing[0];c.spacing_strength=spacing[1];c.overtake_seconds=spacing[2];if(!config_valid(&c))return 0;*out=c;return 1;
}
void rally_competition_rank(rally_competitor *car,int count)
{
 /* 0x25764: rank pass, then ordered tie pass (including retained finish ranks). */
 for(int i=0;i<count;i++)if(!(car[i].flags&2)){car[i].place=0;for(int j=0;j<count;j++)if(car[i].progress<=car[j].progress || (car[j].flags&2))car[i].place++;}
 for(int i=0;i<count;i++)for(int j=0;j<i;j++)if(car[i].place==car[j].place)car[i].place++;
}
int rally_competition_step(rally_competitor*out,int count,const rally_competition_config*c,int difficulty,unsigned mode,float clock)
{
 if(!out || count<1 || count>RALLY_COMPETITION_MAX || !config_valid(c) || difficulty<0 || difficulty>2 || !isfinite(clock) || clock<0 || clock>1000000)return 0;
 rally_competitor car[RALLY_COMPETITION_MAX];memcpy(car,out,(size_t)count*sizeof *out);
 for(int i=0;i<count;i++)if(!isfinite(car[i].progress) || !isfinite(car[i].distance) || !isfinite(car[i].handicap) || car[i].handicap<0 || car[i].handicap>100 || (unsigned)car[i].controlled>1)return 0;
 rally_competition_rank(car,count);
 if(!(mode&0x70) && (int)clock%8==0){
  float sum=0;int players=0;for(int i=0;i<count;i++)if(car[i].controlled){players++;sum=(float)((double)sum+car[i].distance);}
  const float*row=c->skills[difficulty];
  if(!players){for(int i=0;i<count;i++)car[i].handicap=row[3];}
  else {
   float mean=(float)((double)sum/players);int turn=(int)((double)clock/c->overtake_seconds)%count;
   for(int i=0;i<count;i++)if(!car[i].controlled){
    if(clock<6){car[i].handicap=0;continue;}
    float distance=(float)((double)car[i].distance-mean);
    double x=(double)distance*3.f*.000005+3.;if(x<=.01)x=.01;else if(x>=5.99)x=5.99;
    float share=(float)x;int node=(int)share;share=(float)((double)share-node);float rest=(float)(1.-share),right=(float)((double)row[node+1]*share);
    float handicap=(float)((double)row[node]*rest+right);if(handicap<0)handicap=0;
    int behind=-1,ahead=-1;
    for(int j=0;j<count;j++)if(j!=i && !car[j].controlled){if(car[j].distance<car[i].distance){if(behind<0 || car[j].distance>car[behind].distance)behind=j;}else if(ahead<0 || car[j].distance<car[ahead].distance)ahead=j;}
    float factor=1,spacing=(float)((double)c->spacing_km*400000.f),inverse=(float)(1./spacing);
    if(behind>=0){if(turn==behind)factor=1.5f;else{float gap=(float)((double)car[i].distance-car[behind].distance);gap=(float)((double)gap*inverse);factor=gap<=.5f?.5f:gap>2?2:gap;}}
    if(ahead>=0){if(turn==i)factor=(float)((double)factor*(2./3.));else{float gap=(float)((double)car[ahead].distance-car[i].distance);gap=(float)((double)gap*inverse);float scale=gap<=.5f?.5f:gap>2?2:gap;factor=(float)((double)factor/scale);}}
    float scale=(float)(((double)factor-1.)*c->spacing_strength+1.);float result=(float)((double)scale*handicap);car[i].handicap=result<=0?0:result>5?5:result;
   }
  }
 }
 memcpy(out,car,(size_t)count*sizeof *out);return 1;
}
