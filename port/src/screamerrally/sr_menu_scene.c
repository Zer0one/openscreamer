#include "screamerrally/sr_menu_scene.h"
#include "screamerrally/sr_sim_angles.h"
#include "screamerrally/sr_sim_random.h"
#include <math.h>
#include <stdint.h>
#include <string.h>
static int32_t word(const unsigned char*p){uint32_t u=(uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;int32_t v;memcpy(&v,&u,4);return v;}
int rally_league_preview_event(rally_league_preview *preview,int round,unsigned key)
{
 switch(key){
  case 32:
   if(round==0)return RALLY_PREVIEW_LEAGUES;
   preview->question=!preview->question;
   break;
  case 16:
   if(!preview->question)return RALLY_PREVIEW_GARAGE;
   if(!preview->answer)return RALLY_PREVIEW_LEAGUES;
   preview->question=0;
   break;
  case 4: case 8:
   if(preview->question)preview->answer=key==8;
   break;
 }
 return RALLY_PREVIEW_STAY;
}

/* STARTL 0x43836, STARTH 0x43c42. DOS stores two identical pixels per
 * dword for paired writes. A single word suffices for indexed presentation. */
void rally_menu_palette565(uint16_t colours[256],const uint8_t dac[768])
{
 for(int i=0;i<256;i++){
  const uint8_t *rgb=dac+3*i;
  colours[i]=(uint16_t)((rgb[0]&62)<<10 | (rgb[1]&63)<<5 | (rgb[2]&62)>>1);
 }
}
int rally_menu_layout_read(const unsigned char*b,size_t size,rally_menu_layout*out)
{
 if(!b || !out)return 0;rally_menu_layout result={0};size_t at=0;
 for(int g=0;g<RALLY_MENU_GROUPS;g++) {
  if(at>size || size-at<4)return 0;int count=word(b+at);at+=4;
  if(count<0 || count>RALLY_MENU_POINTS || size-at<(size_t)count*24)return 0;result.group[g].count=count;
  for(int array=0;array<2;array++)for(int n=0;n<count;n++)for(int k=0;k<3;k++) {
   int v=word(b+at);at+=4;if(v< -10000000 || v>10000000)return 0;
   if(array)result.group[g].target[n][k]=v;else result.group[g].eye[n][k]=v;
  }
 }
 if(at!=size)return 0;*out=result;return 1;
}
int rally_menu_eye_ease(int eye[3],const int target[3],float coefficient)
{
 if(!eye || !target || !isfinite(coefficient) || coefficient<0 || coefficient>1)return 0;
 int result[3];for(int k=0;k<3;k++) {
  if(eye[k]< -10000000 || eye[k]>10000000 || target[k]< -10000000 || target[k]>10000000)return 0;
  result[k]=(int)((double)(eye[k]-target[k])*coefficient+target[k]);
 }
 memcpy(eye,result,sizeof result);return 1;
}
int rally_menu_rotate(int out[3],const int p[3],float radians)
{
 if(!out || !p || !isfinite(radians))return 0;
 for(int k=0;k<3;k++)if(p[k]< -10000000 || p[k]>10000000)return 0;
 double c=cos(radians),s=sin(radians);
 int r[3]={(int)((double)p[0]*c+(double)p[2]*s),p[1],(int)((double)p[2]*c-(double)p[0]*s)};
 memcpy(out,r,sizeof r);return 1;
}
int rally_menu_lerp(int out[3],const int end[3],const int start[3],float phase)
{
 if(!out || !end || !start || !isfinite(phase) || phase<0 || phase>1)return 0;
 int r[3];for(int k=0;k<3;k++){
  if(end[k]< -10000000 || end[k]>10000000 || start[k]< -10000000 || start[k]>10000000)return 0;
  r[k]=(int)((double)(end[k]-start[k])*phase+start[k]);
 }
 memcpy(out,r,sizeof r);return 1;
}
int rally_menu_look(float out[3],const int target[3],const int eye[3])
{
 if(!out || !target || !eye)return 0;
 rally_look_angles(out,target,eye);
 return 1;
}

/* 0x2dc44: original letter/trophy animation; no renderer-owned pointers. */
/* STARTL 0x37742..0x378b4, after the heading sprite. */
void rally_options_draw(const int values[8],int selected,unsigned ticks,int font_height,
                        rally_option_text_fn draw,void *context)
{
 int y=48;
 for(int row=0;row<9;row++){
  int highlight=row==selected && !(ticks&32);
  int label_highlight=row==8 && highlight;
  draw(context,10,y,112+row,label_highlight?3:2,label_highlight?3:1);
  if(row<8){
   draw(context,200,y,values[row],highlight?3:2,highlight?3:1);
   if(highlight)draw(context,200,y,-1,2,1);
  }
  y=(int)(y+1.2*font_height);
 }
}
float rally_menu_clock_step(float previous, unsigned ticks)
{
 float elapsed=(float)(ticks*.01);
 float step=(float)((9.*previous+elapsed)/10.);
 return fminf(.2f,fmaxf(.02f,step));
}
int rally_menu_token_step(rally_menu_token *t,float step,float ease)
{
 if(!t || !isfinite(step) || step<0 || step>.2f || !isfinite(ease) || ease<0 || ease>1)return 0;
 rally_menu_token n=*t;float *vectors[]={n.position,n.target,n.angle,n.turn,n.velocity};
 for(int v=0;v<5;v++)for(int k=0;k<3;k++)if(!isfinite(vectors[v][k]) || fabsf(vectors[v][k])>10000000)return 0;
 if(!isfinite(n.phase) || n.phase<0 || n.phase>2 || !isfinite(n.delay))return 0;
 n.phase=(float)((double)step*.5+n.phase);if(n.phase>=1)n.phase=0;
 if(n.delay>0)n.delay=(float)((double)n.delay-step);
 else {
  if(!n.flying){
   if(n.selected)n.target[2]=-200;
   else if(n.kind>0)n.target[2]=(float)(sin((double)n.phase*6.28318548f)*150.);
   for(int k=0;k<3;k++)n.position[k]=(float)(((double)n.position[k]-n.target[k])*ease+n.target[k]);
   if(n.kind==-2)n.angle[0]=n.turn[0]=(float)((int)((double)step*1280+n.turn[0])&2047);else n.turn[0]=0;
   if(n.selected)n.angle[1]=n.turn[1]=(float)((int)((double)step*1280+n.turn[1])&2047);else n.turn[1]=0;
   if(n.kind==-1)n.angle[2]=n.turn[2]=(float)((int)((double)n.turn[2]-step*1280.)&2047);else n.turn[2]=0;
  } else {
   for(int k=0;k<3;k++)n.position[k]=(float)((double)n.velocity[k]*step+n.position[k]);
   n.velocity[1]=(float)((double)n.velocity[1]-(double)step*40000.f);
   n.turn[2]=(float)((int)((double)n.turn[2]+(double)step*4096.f)&2047);n.angle[2]=n.turn[2];
   n.angle[0]=n.turn[0]=(float)((int)((double)n.turn[2]+(double)step*4096.f)&2047);
  }
  for(int k=0;k<3;k++)n.angle[k]=(float)(((double)n.angle[k]-n.turn[k])*ease+n.turn[k]);
 }
 *t=n;return 1;
}
int rally_menu_keyboard_init(rally_menu_token tokens[31])
{
 if(!tokens)return 0;memset(tokens,0,31*sizeof *tokens);
 for(int i=0;i<28;i++) {
  rally_menu_token*t=tokens+i;
  t->target[0]=(float)((i%7)*900-2650);t->target[1]=(float)((i/7)*-750+2350);
  float angle=(float)((double)i*-.22439947724342346f);
  t->position[0]=(float)(-8000.*sin((double)angle));t->position[1]=8000;
  t->delay=i<14?(float)(i*.05):(float)(.7000000000000001-i*.05*.5);t->angle[0]=(float)(2048+i*64);t->angle[1]=(float)(1024-i*32);t->kind=1;t->phase=(float)((double)(i/7)*(float).1+(double)(i%7)*(float).1428571428571428);
 }
 for(int i=0;i<3;i++){rally_menu_token*t=tokens+28+i;t->target[0]=(float)(-900+i*900);t->target[1]=-850;t->target[2]=-50;t->position[0]=3500;}
 return 1;
}

int rally_menu_keyboard_release(rally_menu_token tokens[31],unsigned*seed)
{
 if(!tokens || !seed)return 0;
 for(int i=0;i<28;i++){
  rally_menu_token*t=tokens+i;t->flying=1;t->velocity[0]=(float)(int)(rally_random_next(seed)%10000)*(t->target[0]<0?-1:1);t->velocity[1]=(float)(rally_random_next(seed)%15000);t->velocity[2]=-(float)(rally_random_next(seed)%2000);
 }
 for(int i=28;i<31;i++){tokens[i].target[0]=2000;tokens[i].target[1]=-4000;tokens[i].kind=0;}
 return 1;
}
int rally_menu_letter_replace(rally_menu_token*name,rally_menu_token*discarded,const rally_menu_token*key)
{
 if(!name || !discarded || !key)return 0;
 memcpy(discarded->position,name->position,sizeof name->position);memcpy(discarded->angle,name->angle,sizeof name->angle);
 memcpy(name->position,key->position,sizeof name->position);memcpy(name->angle,key->angle,sizeof name->angle);name->position[1]=5000;name->angle[0]=2048;return 1;
}

/* STARTL 0x35b14. A car and its transmission share one callback. */
void rally_car_selector_step(rally_car_selector *s, int car, int transmission,
                             int restart, int elapsed, float dt, const float ease[100])
{
 if(restart){
  *s=(rally_car_selector){.car=car,.car_title_x=-320,.gear_title_y=-100,
                          .gear_title_x=2,.caption_y=170};
  for(int i=0;i<5;i++)s->yaw[i]=128*i;
 }else if(s->car!=car){
  s->car=car;
  s->caption_y=500;
  s->ticks=32;
 }
 s->ticks+=(unsigned)elapsed;
 for(int i=0;i<5;i++)
  s->yaw[i]=(int)(s->yaw[i]+(double)dt*(i==car?512:128))&2047;
 const int shift[3]={-100,100,-150};
 for(int axis=0;axis<3;axis++){
  int target=transmission?shift[axis]:0;
  s->position[axis]=(float)(((double)s->position[axis]-target)*ease[70]+target);
 }
 if(!transmission)s->caption_y=(float)(((double)s->caption_y-170)*ease[70]+170);
 int car_x=transmission?-320:4;
 int gear_y=transmission?2:-100;
 s->car_title_x=(float)(((double)s->car_title_x-car_x)*ease[88]+car_x);
 s->gear_title_x=(float)(((double)s->gear_title_x-4)*ease[88]+4);
 s->gear_title_y=(float)(((double)s->gear_title_y-gear_y)*ease[88]+gear_y);
}
