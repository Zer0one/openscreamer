#include "screamerrally/sr_world_path.h"
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
static int32_t word(const unsigned char*p){uint32_t u=(uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;int32_t v;memcpy(&v,&u,4);return v;}
int rally_path_read(const unsigned char *bytes,size_t size,rally_path *out)
{
 if(!bytes || !out || size<8)return 0;
 int n=word(bytes);if(n<2 || n>4096 || size!=8+(size_t)n*56)return 0;
 unsigned char seen[4096]={0};int at=0;
 for(int k=0;k<n;k++) {
  if(at<0 || at>=n || seen[at])return 0;seen[at]=1;
  const unsigned char *p=bytes+8+56*(size_t)at;
  for(int j=1;j<=10;j++)if(j!=4 && (word(p+4*j)< -10000000 || word(p+4*j)>10000000))return 0;
  at=word(p+16);
 }
 if(at!=0)return 0;
 rally_path p={bytes,size,n};*out=p;return 1;
}
/* STARTL 0x3a1e0. Direction markers are visited in file order. */
int rally_direction_step(const rally_path *signs,rally_direction *state,int x,int z,
                         float elapsed,unsigned mode,int player,int *sprite,int *y)
{
 if((mode&0x180) || !signs || !signs->bytes || !state || !sprite || !y ||
    state->next<0 || state->next>=signs->count || !isfinite(elapsed) || elapsed<0)return 0;
 const unsigned char *marker=signs->bytes+8+56*(size_t)state->next;
 double dx=((double)x-word(marker+4))*.01;
 double dz=((double)z-word(marker+8))*.01;
 if(sqrt(dx*dx+dz*dz)<80.){
  state->kind=word(marker+12);
  state->next=(state->next+1)%signs->count;
  state->remaining=1.f;
 }
 state->remaining-=elapsed;
 if(state->remaining<=0){state->remaining=0;return 0;}
 *sprite=23+state->kind;
 *y=(mode&0x40)?10+100*player:50;
 return 1;
}
int rally_path_sample(const rally_path *path,int node,int half,float share,float point[3])
{
 if(!path || !point || !path->bytes || path->count<2 || path->count>4096 || path->size!=8+(size_t)path->count*56 || node<0 || node>=path->count || (half!=0 && half!=1) || !isfinite(share) || share< -1 || share>2)return 0;
 const unsigned char *a=path->bytes+8+56*(size_t)node;
 int next=word(a+16);if(next<0 || next>=path->count)return 0;
 const unsigned char *b=path->bytes+8+56*(size_t)next;
 const unsigned char *h[3]={a+(half?32:20),half?b+20:a+32,b+(half?32:20)};
 double t=share,w0=(1.-t)*(1.-t)*.5,w2=t*t*.5,w1=1.-(w0+w2);float result[3];
 for(int k=0;k<2;k++)result[k]=(float)((double)(float)word(h[0]+4*k)*w0+(double)(float)word(h[1]+4*k)*w1+(double)(float)word(h[2]+4*k)*w2);
 result[2]=(float)(((double)word(b+12)-word(a+12))*((double)half+share)*.5+word(a+12));
 memcpy(point,result,sizeof result);return 1;
}

static int at(const rally_path *path,float u,float p[3])
{
 double wrapped=fmod((double)u,path->count);if(wrapped<0)wrapped+=path->count;
 int node=(int)wrapped;float fraction=(float)(wrapped-node),share=(float)((double)fraction*2.);
 int half=share>=1;if(half)share=(float)((double)share-1.);
 float q[3];if(!rally_path_sample(path,node,half,share,q))return 0;
 p[0]=q[0];p[1]=q[2];p[2]=q[1];return 1;
}
static float projection(const float p[3],const float a[3],const float b[3])
{
 /* STARTL 0x163c4 projects in the X/Z plane. It stores the squared
  * length as a float before the division, even with x87 intermediates. */
 double dz=(double)a[2]-b[2],dx=(double)a[0]-b[0];
 float z=(float)dz,x=(float)dx;
 float squared=(float)(dz*z+dx*x);
 if(!squared)return 0;
 double dot=((double)z-p[2])*a[2]+((double)x-p[0])*a[0];
 dot+=(double)b[0]*p[0];
 dot+=(double)b[2]*p[2];
 return (float)(dot/squared);
}
/* 0x148e0 measures the first three halves and rounds only the X difference
 * to a float; Y and Z stay on the x87 stack. The two later branches (0x14c47,
 * 0x14ed8) store all three. At the point shared by two halves this decides
 * which of two equal distances is the shorter one. */
static float distance(const float p[3],const float a[3],const float b[3],float sh,int first,float *side)
{
 double offset[3];
 for(int k=0;k<3;k++){
  float right=(float)((double)b[k]*sh),left=(float)((double)a[k]*(1.-(double)sh));
  double difference=(double)p[k]-left;
  if(!first || k==0)difference=(float)difference;
  offset[k]=difference-right;
 }
 /* The initial ordering at 0x149bd keeps X and Y on the x87 stack
  * before multiplying by their stored floats. Z is reloaded. */
 float z=(float)offset[2];if(side)*side=(float)offset[0];
 return (float)sqrt(offset[1]*(float)offset[1]+offset[0]*(float)offset[0]+(double)z*z);
}
int rally_path_track(const rally_path *path,rally_path_cursor *cursor,const float p[3],float road_heading)
{
 return rally_path_track_versioned(path,cursor,p,road_heading,0);
}
int rally_path_track_versioned(const rally_path *path,rally_path_cursor *cursor,const float p[3],float road_heading,int legacy)
{
 if(!path || !cursor || !p || path->count<2 || path->count>4096 || !isfinite(cursor->progress) || fabs((double)cursor->progress)>10000000 || cursor->laps< -10000 || cursor->laps>10000 || !isfinite(road_heading))return 0;
 for(int k=0;k<3;k++)if(!isfinite(p[k]))return 0;
 rally_path_cursor c=*cursor;float u=(float)((int)(((double)c.progress-c.laps*path->count)/.5)*.5);
 float q[4][3],share[5]={0},dist[3];int lap=0;
 for(int i=0;i<4;i++)if(!at(path,(float)((double)u+(i-1)*.5),q[i]))return 0;
 for(int i=0;i<3;i++){float t=projection(p,q[i],q[i+1]);share[3]=fminf(1,fmaxf(0,t));share[i]=share[3];dist[i]=distance(p,q[i],q[i+1],share[i],!legacy,NULL);}
 /* The first forward step reads an uninitialised stack word as the third
  * share. A DOS race showed zero, or a leftover far above one that only
  * makes the third half look distant. */
 if(!legacy)share[3]=0;
 /* 0x14b52 compares every newly reached end with the middle distance found
  * at the start: neither step moves the other two distances along. */
 int done=0;
 for(int count=0;count<path->count*8;count++) {
  int direction=dist[0]<dist[1]?-1:dist[2]<dist[1]?1:0;
  if(!direction){done=1;break;}
  u=(float)((double)u+direction*.5);
  if(direction>0){float side;for(int i=0;i<3;i++){memcpy(q[i],q[i+1],sizeof q[i]);share[i]=share[i+1];}if(!at(path,(float)((double)u+1.),q[3]))return 0;if(legacy){dist[0]=dist[1];dist[1]=dist[2];}dist[2]=distance(p,q[2],q[3],share[2],0,&side);
   /* 0x14e38 leaves this X offset right after the three shares, where a
    * second forward step in the same call reads its third share. */
   if(!legacy)share[3]=side;}
  else {for(int i=3;i>0;i--){memcpy(q[i],q[i-1],sizeof q[i]);share[i]=share[i-1];}if(!at(path,(float)((double)u-.5),q[0]))return 0;if(legacy){dist[2]=dist[1];dist[1]=dist[0];}dist[0]=distance(p,q[0],q[1],share[0],0,NULL);}
  if(u<0){lap=direction;u=(float)((double)path->count+u);}else if(u>=path->count){lap=direction;u=(float)((double)u-path->count);}
 }
 if(!done)return 0;
 if(share[1]>.99)share[1]=.99f;
 double parameter=(double)share[1]*.5+u;int node=(int)parameter;float fraction=(float)((double)(float)parameter-node);
 c.node=(node+path->count)%path->count;c.share=(float)((double)fraction*2.);c.half=c.share>=1;if(c.half)c.share=(float)((double)c.share-1.);
 float out[3];if(!rally_path_sample(path,c.node,c.half,c.share,out))return 0;
 /* 0x1528b samples all three values, but publishes only world X/Z.
  * The third spline value is a route hint, not the vehicle height. */
 c.point[0]=(int)out[0];c.point[2]=(int)out[1];
 c.lap_delta=lap;c.progress=(float)((double)(path->count*(c.laps+lap))+c.node+fraction);
 float x=(float)((double)p[0]-c.point[0]),z=(float)((double)p[2]-c.point[2]);
 float angle=z==0?1.57079637f:(float)atan(fabs((double)x/z));if(z>0)angle=(float)((double)3.14159274f-angle);if(x<0)angle=(float)((double)6.28318548f-angle);
 float delta=(float)((double)angle-road_heading);while(delta>3.14159274f)delta=(float)((double)delta-6.28318548f);while(delta< -3.14159274f)delta=(float)((double)delta+6.28318548f);
 c.lateral=(float)(sqrt((double)z*z+(double)x*x)*(delta<0?-1.:1.));
 *cursor=c;return 1;
}

static double curve_length(const rally_path *path,const rally_path_cursor *c)
{
 const unsigned char *a=path->bytes+8+56*(size_t)c->node;int next=word(a+16);if(next<0 || next>=path->count)return 0;
 const unsigned char *b=path->bytes+8+56*(size_t)next;
 const unsigned char *h[3]={a+(c->half?32:20),c->half?b+20:a+32,b+(c->half?32:20)};
 double d[2];for(int k=0;k<2;k++){float x=(float)word(h[0]+4*k),y=(float)word(h[1]+4*k),z=(float)word(h[2]+4*k);d[k]=((double)x-2.*y+z)*c->share+y-x;}
 float len=(float)sqrt(d[0]*d[0]+d[1]*d[1]);return len?len:1.;
}
int rally_path_forward(const rally_path *path,rally_path_cursor *cursor,float distance)
{
 if(!path || !cursor || !path->bytes || path->count<2 || path->count>4096 || path->size!=8+(size_t)path->count*56 || !isfinite(distance) || distance<0 || distance>1000000 || cursor->node<0 || cursor->node>=path->count || cursor->half<0 || cursor->half>1 || !isfinite(cursor->share) || cursor->share< -1 || cursor->share>=1)return 0;
 rally_path_cursor c=*cursor;
 for(int n=0;n<path->count*4;n++) {
  double length=curve_length(path,&c);if(!length)return 0;
  c.share=(float)((double)distance/length+c.share);
  if(c.share<1) {
   float p[3];if(!rally_path_sample(path,c.node,c.half,c.share,p))return 0;
   c.point[0]=(int)p[0];c.point[1]=(int)p[2];c.point[2]=(int)p[1];*cursor=c;return 1;
  }
  c.share=0;if(!c.half)c.half=1;else{c.half=0;c.node=word(path->bytes+8+56*(size_t)c.node+16);}
  float p[3];if(!rally_path_sample(path,c.node,c.half,c.share,p))return 0;
  double x=(double)p[0]-c.point[0],z=(double)p[1]-c.point[2];distance=(float)((double)distance-sqrt(x*x+z*z));
  c.point[0]=(int)p[0];c.point[2]=(int)p[1];
 }
 return 0;
}
int rally_path_measure(const rally_path *path,rally_path_metrics *out)
{
 if(!path || !out || !path->bytes || path->count<2 || path->count>4096 || path->size!=8+(size_t)path->count*56)return 0;
 rally_path_metrics m={0};m.count=path->count;rally_path_cursor c={0};
 unsigned char seen[4096]={0};int visited=0;float distance=0;
 /* Rally 0x26c1c: snapshot the old node, advance, then stamp that old
  * node when it changes. This is not a chord-length estimate of the SPL. */
 for(int step=0;step<1000000;step++) {
  int previous=c.node;if(!rally_path_forward(path,&c,100))return 0;
  distance=(float)((double)distance+100.);
  if(previous!=c.node){if(seen[previous])return 0;seen[previous]=1;visited++;m.cumulative[previous]=(int)distance;}
  if(previous!=0 && c.node==0){if(visited!=m.count)return 0;*out=m;return 1;}
 }
 return 0;
}
int rally_path_distance(const rally_path_metrics *m,const rally_path_cursor *c,float *out)
{
 if(!m || !c || !out || m->count<2 || m->count>4096 || c->node<0 || c->node>=m->count || (c->half!=0 && c->half!=1) || !isfinite(c->share) || c->share<0 || c->share>=1)return 0;
 int64_t lap=(int64_t)c->laps+c->lap_delta,base=(int64_t)m->cumulative[m->count-1]*lap;
 if(base<INT_MIN || base>INT_MAX)return 0;
 float fraction=(float)(((double)c->half+c->share)*.5);
 /* 0x146f8 stores the interpolated fraction before adding integer lap
  * distance. Keep that float boundary, including backwards wraps. */
 float along=c->node?(float)((double)m->cumulative[c->node]*fraction+(1.-fraction)*m->cumulative[c->node-1]):(float)((double)m->cumulative[0]*fraction);
 *out=(float)((double)(float)base+along);return 1;
}

int rally_path_heading(const rally_path*path,const rally_path_cursor*c,float*out)
{
 if(!c || !out)return 0;float p[3];if(!rally_path_sample(path,c->node,c->half,c->share,p))return 0;
 const unsigned char*a=path->bytes+8+56*(size_t)c->node,*b=path->bytes+8+56*(size_t)word(a+16);
 const unsigned char*h[3]={a+(c->half?32:20),c->half?b+20:a+32,b+(c->half?32:20)};
 /* 0x3dedc retains t+0.002 in x87 while also storing a float copy: its
  * right coefficient uses both; the left uses the stored copy twice. */
 double advanced=(double)c->share+.00200000009f;float t=(float)advanced;
 double w2=advanced*t*.5,w0=(1.-t)*(1.-t)*.5,w1=1.-(w0+w2);
 float qx=(float)((double)(float)word(h[0])*w0+(double)(float)word(h[1])*w1+(double)(float)word(h[2])*w2);
 float qz=(float)((double)(float)word(h[2]+4)*w2+(double)(float)word(h[1]+4)*w1+(double)(float)word(h[0]+4)*w0);
 float dx=(float)((double)qx-p[0]),dz=(float)((double)qz-p[1]);double len=sqrt((double)dz*dz+(double)dx*dx);if(!len)return 0;
 float nx=(float)((double)dx/len),nz=(float)((double)dz/len);
 float angle=(float)fabs(acos(fmin(1.,fmax(-1.,nx))));angle=nz<=0?(float)((double)7.85398197f-angle):(float)((double)angle+1.57079637f);
 while(angle<0)angle=(float)((double)angle+6.28318548f);while(angle>=6.28318548f)angle=(float)((double)angle-6.28318548f);
 *out=angle;return 1;
}

int rally_path_control_hint(const rally_path*path,const rally_path_cursor*c,int*out)
{
 if(!path || !c || !out || !path->bytes || path->count<2 || path->count>4096 || path->size!=8+(size_t)path->count*56 || c->node<0 || c->node>=path->count)return 0;
 *out=word(path->bytes+8+(size_t)c->node*56+12);return 1;
}
