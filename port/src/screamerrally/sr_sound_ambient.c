#include "screamerrally/sr_sound_ambient.h"
#include "screamerrally/sr_sim_car.h"
#include <stdint.h>
#include <string.h>
#include "common/maths.h"
#include <stdlib.h>
#include <ctype.h>
static uint32_t sr_word(const unsigned char*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static int sr_number(const char*p,size_t n,char kind,int*out){if(n<2 || p[0]!=kind)return 0;int base=kind=='x'?16:10,v=0;for(size_t i=1;i<n;i++){int k=p[i]>='0' && p[i]<='9'?p[i]-'0':tolower((unsigned char)p[i])-'a'+10;if(k<0 || k>=base || v>1000000)return 0;v=v*base+k;}*out=v;return 1;}
int sr_ambient_read(sr_ambient*out,const char*dtr,size_t nd,const unsigned char*pth,size_t np)
{
 if(!out || !dtr || !pth || !nd || nd>1048576 || np<4 || np>1048576)return 0;
 /* STARTL 0x28b1c selects a slot by one character. Later headers
  * overwrite that slot. Unassigned channels read through null in DOS;
  * their first key converts to coordinate zero (0x28ce4). */
 int position[40][3]={{0}};uint32_t paths=sr_word(pth);if(paths>40)return 0;size_t at=4;
 for(uint32_t i=0;i<paths;i++){
  if(np-at<100)return 0;int c=pth[at+11],id=c>='0' && c<='9'?c-'1':c>='a' && c<='z'?c-0x58:c-0x38;
  at+=100;
  if(id<0 || id>=40)return 0;
  for(int channel=0;channel<3;channel++){
   if(np-at<48)return 0;uint32_t keys=sr_word(pth+at+28);at+=48;
   if(!keys || keys>4096 || (size_t)keys>(np-at)/44)return 0;
   uint32_t bits=sr_word(pth+at+12);float v;memcpy(&v,&bits,4);if(!isfinite(v) || fabsf(v)>10000000)return 0;
   position[id][channel==1?2:channel==2?1:0]=(int)v;at+=(size_t)keys*44;
  }
 }
 if(at!=np)return 0;
 sr_ambient result={0};size_t p=0;int inside=0,column=0,id=0;char name[12]={0};int flags=0,lap=0,sample=0,ended=0;
 while(p<nd){while(p<nd && isspace((unsigned char)dtr[p]))p++;if(p==nd)break;if(dtr[p]=='*'){while(p<nd && dtr[p]!='\n')p++;continue;}size_t start=p;while(p<nd && !isspace((unsigned char)dtr[p]))p++;size_t n=p-start;const char*t=dtr+start;
  if(!inside){if(n==10 && !memcmp(t,"ANIMATIONS",10))inside=1;continue;}
  if(n==8 && !memcmp(t,"END_LIST",8)){ended=1;break;}
  if(result.count>=40)return 0;
  if(column==0){if(n<3 || n>12 || t[0]!='s' || t[1]!='@')return 0;memset(name,0,12);memcpy(name,t+1,n-1);}
  else if(column<4){float v;if(n<2 || t[0]!='f' || !sr_decimal_read(t+1,n-1,&v) || !isfinite(v))return 0;}
  else {int v;if(!sr_number(t,n,column==7?'x':'d',&v))return 0;if(column==4)flags=v;if(column==5)id=v;if(column==6)lap=v;if(column==7)sample=v;}
  column++;if(column==8){if(flags || id<0 || id>=40 || lap>1000 || sample>=128)return 0;sr_ambient_source*s=result.source+result.count++;memcpy(s->position,position[id],sizeof s->position);s->lap=lap;s->sample=sample;column=0;}
 }
 if(!ended || column || result.count!=(int)paths)return 0;*out=result;return 1;
}
int sr_ambient_step(sr_ambient*s,const int player[3],int lap,int detail)
{
 if(!s || !player || s->count<0 || s->count>40 || lap< -100000 || lap>100000)return 0;
 for(int i=0;i<s->count;i++){sr_ambient_source*p=s->source+i;int64_t x=(int64_t)player[0]-p->position[0],z=(int64_t)player[2]-p->position[2];p->active=detail==2 && llabs(x)<52000 && llabs(z)<52000 && (!p->lap || p->lap==lap+1);}
 return 1;
}
