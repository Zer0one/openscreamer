#include "screamerrally/sr_sim_angles.h"
/* Rally 0x1e9f4 swept gate; typed geometry, no emulated records. */
#include "screamerrally/sr_sim_collision.h"
#include <math.h>
#include <stdint.h>
static int sr_zero(float x){return x==0;}
static float sr_collision_gate_of(int legacy,const float p1[3],const float p2[3],const float p3[3],const float p4[3],const float p5[3],const float p6[3])
{
    float A[3], M[3], E[3], F[3], G[3], N[3], P[3], Q[3], S[3], R[3];
    for (uint32_t k = 0; k < 3; k++) A[k] = (float)((long double)p2[k] - p1[k]);
    for(int k=0;k<3;k++){
        /* 0x1eafe keeps the second displacement in a register. */
        float first=(float)((double)p6[k]-p4[k]);
        double second=(double)p5[k]-p3[k];
        if(legacy)second=(float)second;
        M[k]=(float)((second+first)*.5);
    }
    for (uint32_t k = 0; k < 3; k++) E[k] = (float)((long double)p4[k] - p3[k]);
    for (uint32_t k = 0; k < 3; k++) F[k] = (float)((long double)p6[k] - p5[k]);
    for (int k = 0; k < 3; k++) G[k] = (float)((long double)E[k] + F[k]);
    double e2=(double)E[1]*E[1]+(double)E[0]*E[0]+(double)E[2]*E[2];
    double f2=(double)F[1]*F[1]+(double)F[0]*F[0]+(double)F[2]*F[2];
    if(!legacy){
        /* 0x1ed51..0x1ee32 spill the first edge's squares and sums.
         * Only the second edge's X square and sum stay on the x87 stack. */
        float ex=E[0]*E[0],ey=E[1]*E[1],ez=E[2]*E[2];
        e2=(float)((float)(ex+ey)+ez);
        f2=(double)(float)(F[1]*F[1])+(double)F[0]*F[0]+(float)(F[2]*F[2]);
    }
    const float le=(float)sqrt(e2),lf=(float)sqrt(f2);
    const float len = lf >= le ? lf : le;
    const float lg = (float)sqrt((double)((long double)G[1] * G[1] + (long double)G[0] * G[0] + (long double)G[2] * G[2]));
    if (sr_zero(lg)) N[0] = N[1] = N[2] = 0.0f;
    else { const float inv = (float)(1.0L / lg); for (int k = 0; k < 3; k++) N[k] = (float)((long double)G[k] * inv); }
    for (int k = 0; k < 3; k++) P[k] = (float)((long double)N[k] * len);
    for (int k = 0; k < 3; k++) Q[k] = (float)((long double)M[k] + P[k]);
    for (int k = 0; k < 3; k++) Q[k] = (float)((long double)Q[k] * 0.5f);
    for (uint32_t k = 0; k < 3; k++) S[k] = (float)((long double)p3[k] + p5[k]);
    for (uint32_t k = 0; k < 3; k++) S[k] = (float)((long double)S[k] + p4[k]);
    /* At 0x1f1e0 the centre X is stored but the subtraction at
     * 0x1f20b consumes the value still on the stack. Y and Z are reloaded. */
    const double centre_x=((double)S[0]+p6[0])*.25;
    for (uint32_t k = 0; k < 3; k++) S[k] = (float)((long double)S[k] + p6[k]);
    for (int k = 0; k < 3; k++) S[k] = (float)((long double)S[k] * 0.25f);
    for (int k = 0; k < 3; k++) R[k] = (float)((long double)S[k] - Q[k]);
    if(!legacy)R[0]=(float)(centre_x-Q[0]);
    const long double x1 = p1[0], z1 = p1[2];
    float u;
    const float den = (float)(((long double)A[2] - P[2]) * M[0] + ((long double)P[0] - A[0]) * M[2]);
    if (!sr_zero(den)) u = (float)((((long double)R[2] - z1) * M[0] + (x1 - R[0]) * M[2]) / den);
    else {
        const float den2 = (float)(((long double)P[2] - A[2]) * M[0] + ((long double)A[0] - P[0]) * M[2]);
        if (sr_zero(den2)) return 2.0f;
        u = (float)(((z1 - R[2]) * M[0] + ((long double)R[0] - x1) * M[2]) / den2);
    }
    if (0.0f > u || u > 1.f) return 2.0f;
    float v;
    if (!sr_zero(M[0])) v = (float)(((((long double)A[0] - P[0]) * u + x1) - R[0]) / M[0]);
    else if (!sr_zero(M[2])) v = (float)(((((long double)A[2] - P[2]) * u + z1) - R[2]) / M[2]);
    else return 2.0f;
    if (0.0f > v || v > 1.f) return 2.0f;
    return u;
}

float sr_collision_gate(const float p1[3],const float p2[3],const float p3[3],const float p4[3],const float p5[3],const float p6[3])
{
    return sr_collision_gate_of(0,p1,p2,p3,p4,p5,p6);
}

static const int edges[4][2]={{3,2},{2,0},{0,1},{1,3}};
static float sr_angle(float x,float z){float a=z==0?1.57079637f:(float)atan(fabs((double)x/z));if(z>0)a=(float)((double)3.14159274f-a);if(x<0)a=(float)((double)6.28318548f-a);return a;}
static float sr_length(const float v[3]){return (float)sqrt((double)v[1]*v[1]+(double)v[0]*v[0]+(double)v[2]*v[2]);}
static void sr_mean(const float p[4][3],float v[3]){for(int k=0;k<3;k++){float x=(float)((double)p[0][k]+p[2][k]);x=(float)((double)x+p[1][k]);x=(float)((double)x+p[3][k]);v[k]=(float)((double)x*.25);}}
static void sr_expanded(const float p[4][3],float v[4][3],int reload_products,int legacy)
{
 float c[3];sr_mean(p,c);
 for(int i=0;i<4;i++)for(int k=0;k<3;k++){
  double offset=(double)p[i][k]-c[k];
  if(legacy)offset=(float)offset;
  double scaled=offset*1.39999998f;
  /* 0x1ff25 reloads all products for the moving point's current position.
   * The other expansion paths only reload the Z product. */
  if(reload_products || k==2 || legacy)scaled=(float)scaled;
  v[i][k]=(float)(scaled+c[k]);
 }
}
static float sr_separation(const float a[3],const float b[3]){float d[3];for(int k=0;k<3;k++)d[k]=(float)((double)a[k]-b[k]);return sr_length(d);}
int sr_collision_sweep(sr_drive *cars,const sr_drive *previous,int count,sr_collision_event*out)
{
 if(!cars || !previous || !out || count<1 || count>6)return 0;
 sr_collision_event hit={0};hit.fraction=2;
 for(int a=0;a<count;a++) {
  float ca[3],old_a[4][3],new_a[4][3];sr_body*A=&cars[a].body;sr_mean(A->corner,ca);
  int legacy=sr_physics_before_v10(cars[a].physics);
  sr_expanded(A->previous_corner,old_a,0,legacy);sr_expanded(A->corner,new_a,1,legacy);
  for(int b=0;b<count;b++)if(a!=b) {
   sr_body*B=&cars[b].body;float cb[3],old_b[4][3],new_b[4][3];sr_mean(B->corner,cb);
   if(sr_separation(ca,cb)>=(A->length+B->length)*2)continue;
   sr_expanded(B->previous_corner,old_b,0,legacy);sr_expanded(B->corner,new_b,0,legacy);
   for(int c=0;c<4;c++)for(int e=0;e<4;e++) {
    int i=edges[e][0],j=edges[e][1];float t=sr_collision_gate_of(cars[a].physics==SR_PHYSICS_OSR_5_7,old_a[c],new_a[c],old_b[i],new_b[i],old_b[j],new_b[j]);
    if(t<hit.fraction){hit.fraction=t;hit.a=a;hit.b=b;hit.corner=c;hit.edge=e;}
   }
  }
 }
 if(hit.fraction>=2){*out=hit;return 1;}
 float t=hit.fraction,back=(float)(1.-t);hit.affected=(1u<<hit.a)|(1u<<hit.b);
 for(int n=0;n<count;n++)if(hit.affected&(1u<<n)) {
  cars[n].contact_hit=1;
  sr_drive*r=cars+n;const sr_drive*old=previous+n;sr_body*b=&r->body;
  for(int k=0;k<3;k++) {
   b->position[k]=(int)((double)b->previous_position[k]*back+(double)b->position[k]*t);
   float now=(float)((double)b->angle[k]*t),was=(float)(-(double)r->previous_angle[k]*back);b->angle[k]=sr_physics_difference(r->physics,now,was);
  }
  for(int i=0;i<4;i++) {
   float keep=(float)(1.-t);
   for(int k=0;k<3;k++){float was=(float)((double)b->previous_corner[i][k]*keep),now=(float)((double)b->corner[i][k]*t);b->corner[i][k]=(float)((double)now+was);}
   /* 0x209a2–0x20a45 interpolate the two wheel records on the x87
    * stack. Narrowing the first product changes integer heights on a
    * swept contact, even when the two input heights are identical. */
   double old_height=(double)old->suspension.wheel[i].height*back;
   double old_length=(double)old->suspension.wheel[i].length*back;
   if(r->physics==SR_PHYSICS_OSR_5_7){old_height=(float)old_height;old_length=(float)old_length;}
   r->suspension.wheel[i].height=(int)(old_height+(double)r->suspension.wheel[i].height*t);
   b->wheel_height[i]=r->suspension.wheel[i].height;
   r->suspension.wheel[i].length=(float)(old_length+(double)r->suspension.wheel[i].length*t);
   r->suspension.wheel[i].corner_height=b->corner[i][1];
   for(int k=0;k<2;k++)r->contact_position[i][k]=(int)((double)old->contact_position[i][k]*back+(double)r->contact_position[i][k]*t);
  }
 }
 sr_drive*A=cars+hit.a,*B=cars+hit.b;int i=edges[hit.edge][0],j=edges[hit.edge][1];
 for(int k=0;k<3;k++)hit.point[k]=A->body.corner[hit.corner][k];
 float d0=sr_separation(B->body.corner[i],hit.point),d1=sr_separation(B->body.corner[j],hit.point);
 if(d0+d1==0)return 0;
 /* 0x20ca9 stores the reciprocal once. The relative velocity and the
  * spark velocity use different weights for the first end of the edge. */
 const int legacy=sr_physics_before_v10(A->physics);
 double total=(double)d0+d1;
 float reciprocal=(float)(1./total);
 float s=legacy?(float)(d0/total):(float)((double)d0*reciprocal);
 double om=1.-s,si=(double)d1*reciprocal;
 if(legacy){om=(float)om;si=(float)(d1/total);}
 float relative[3];
 for(int k=0;k<3;k++) {
  float bj=(float)((double)B->body.velocity[j][k]*s),bi=(float)((double)B->body.velocity[i][k]*om);
  double residual=(double)A->body.velocity[hit.corner][k]-bi;
  if(legacy || k==2)residual=(float)residual;
  relative[k]=(float)(residual-bj);
  bi=(float)((double)B->body.velocity[i][k]*si);
  double sum=(double)A->body.velocity[hit.corner][k]+bi;
  if(legacy || k==1)sum=(float)sum;
  sum+=bj;
  if(legacy)sum=(float)sum;
  hit.velocity[k]=(float)(sum*.5);
 }
 /* 0x210ca truncates the x87 magnitude for sound before narrowing it
  * to the float passed to the damage and spark callbacks. */
 double speed=sqrt((double)relative[1]*relative[1]+(double)relative[0]*relative[0]+(double)relative[2]*relative[2]);
 int impact_speed=sr_trunc_i32(speed);
 hit.sample=impact_speed>10000?0x11:impact_speed>5000?0x10:0xf;
 hit.impulse=(float)speed;hit.edge_share=s;
 if((A->damage_factor!=0 && !sr_damage_apply(&A->damage_state,hit.corner==1 || hit.corner==3?3:1,hit.corner,1,hit.impulse,A->damage_factor)) ||
    (B->damage_factor!=0 && !sr_damage_apply(&B->damage_state,hit.edge,edges[hit.edge][s>=.5f],(float)(fabs((double)s-.5)*2.),hit.impulse,B->damage_factor)))return 0;
 for(int n=0;n<2;n++) {
  sr_drive*r=n?B:A;float centre[3],u[3],along[3],across[3];sr_mean(r->body.corner,centre);
  for(int k=0;k<3;k++)u[k]=(float)((double)hit.point[k]-centre[k]);
  float len=sr_length(u);if(len){float inv=(float)(1./len);for(int k=0;k<3;k++)u[k]=(float)((double)u[k]*inv);}else for(int k=0;k<3;k++)u[k]=0;
  float facing=sr_angle(u[0],u[2]),rel[3];for(int k=0;k<3;k++)rel[k]=(float)((double)relative[k]*(n?1.f:-1.f));
  double dot=(double)rel[1]*u[1]+(double)rel[0]*u[0]+(double)rel[2]*u[2];
  if(legacy)dot=(float)dot;
  for(int k=0;k<3;k++){along[k]=(float)((double)u[k]*dot);across[k]=(float)((double)rel[k]-along[k]);}
  for(int c=0;c<4;c++) {
   float vx=(float)((double)r->body.corner[c][0]-centre[0]),vz=(float)((double)r->body.corner[c][2]-centre[2]),a=sr_angle(vx,vz);
   double distance=sr_physics_difference(r->physics,a,facing);
   distance=legacy?distance/3.14159274f:distance*0.31830987334251404f;
   float weight=(float)((1.-fabs(distance))*.3);
   /* 0x218b4..0x2192b keeps the angle, sine and cosine in registers.
    * X is reloaded before weighting, while Z remains on the x87 stack. */
   double rotation=(double)a-facing;
   if(legacy)rotation=(float)rotation;
   double sn=sin(rotation),cs=cos(rotation);
   if(legacy){sn=(float)sn;cs=(float)cs;}
   float px=(float)((double)across[0]*cs-(double)across[2]*sn);
   double pz=(double)across[2]*cs+(double)across[0]*sn;
   if(legacy)pz=(float)pz;
   float x=(float)((double)along[0]+(float)((double)px*weight)),z=(float)((double)along[2]+(float)((double)pz*weight));
   r->body.velocity[c][0]=(float)((double)x+r->body.velocity[c][0]);r->body.velocity[c][2]=(float)((double)z+r->body.velocity[c][2]);
  }
 }
 *out=hit;return 1;
}
static float sr_separate_pair(sr_drive*A,sr_drive*B)
{
 const int legacy=sr_physics_before_v12(A->physics);
 float centre[2][3],dir[3],corners[2][4][3];sr_drive*car[2]={A,B};
 for(int n=0;n<2;n++)for(int k=0;k<3;k++) {
  const float(*p)[3]=car[n]->body.corner;float sum=(float)((double)p[2][k]+p[0][k]);sum=(float)((double)sum+p[3][k]);sum=(float)((double)sum+p[1][k]);centre[n][k]=(float)((double)sum*.25);
 }
 for(int k=0;k<3;k++)dir[k]=(float)((double)centre[1][k]-centre[0][k]);
 for(int n=0;n<2;n++)for(int c=0;c<4;c++)for(int k=0;k<3;k++) {
  /* 0x1d6ce keeps X and Y on the x87 stack; only the enlarged Z is stored. */
  double d=(double)car[n]->body.corner[c][k]-centre[n][k];
  if(legacy)d=(float)d;
  d*=1.39999998f;
  if(legacy || k==2)d=(float)d;
  corners[n][c][k]=(float)(d+centre[n][k]);
 }
 double sn=sin((double)1.57079637f),cs=cos((double)1.57079637f);
 if(legacy){sn=(float)sn;cs=(float)cs;}
 float deepest=0,t=0,u=0;
 for(int pass=0;pass<2;pass++)for(int c=0;c<4;c++) {
  const float*P=corners[pass][c];float first=0;int inside=1;
  for(int e=0;e<4;e++) {
   const float*Q=corners[!pass][edges[e][0]],*R=corners[!pass][edges[e][1]];float d[3];double v[3];
   for(int k=0;k<3;k++){d[k]=(float)((double)R[k]-Q[k]);v[k]=(double)P[k]-Q[k];if(legacy || k!=1)v[k]=(float)v[k];}
   float nx=(float)(d[0]*cs-d[2]*sn),nz=(float)(d[2]*cs+d[0]*sn);
   double side=v[1]*d[1]+v[0]*nx+v[2]*nz;if(legacy)side=(float)side;if(!e)first=(float)side;else if(side*first<0)inside=0;
  }
  if(!inside)continue;
  for(int e=0;e<4;e++) {
   const float*Q=corners[!pass][edges[e][0]],*R=corners[!pass][edges[e][1]];float ex=(float)((double)R[0]-Q[0]);double depth=(double)R[2]-Q[2];float ez=(float)depth;if(legacy)depth=ez;
   float den=(float)(depth*dir[0]-(double)dir[2]*ex);
   /* 0x1dd0b and 0x1e165 keep both differences on the x87 stack and
    * multiply by one reciprocal, which rounds unlike two divisions. */
   if(den){double a=(double)Q[0]-P[0],b=(double)P[2]-Q[2],inverse=1./den;
    if(legacy){a=(float)a;b=(float)b;t=(float)((a*ez+b*ex)/den);u=(float)((a*dir[2]+b*dir[0])/den);}
    else{t=(float)((a*ez+b*ex)*inverse);u=(float)((a*dir[2]+b*dir[0])*inverse);}}
   if(!pass)t=-t;if(u<0 || u>1)continue;if(t>deepest)deepest=t;
  }
 }
 if(deepest<=0)return 0;
 float px=(float)((double)dir[0]*deepest),pz=(float)((double)dir[2]*deepest);
 for(int n=0;n<2;n++)for(int c=0;c<4;c++) {
  double sign=n?1.:-1.;sr_body*b=&car[n]->body;
  b->corner[c][0]=(float)((double)b->corner[c][0]+px*sign);b->corner[c][2]=(float)((double)b->corner[c][2]+pz*sign);
  b->previous_corner[c][0]=(float)((double)b->previous_corner[c][0]+px*sign);b->previous_corner[c][2]=(float)((double)b->previous_corner[c][2]+pz*sign);
 }
 if(A->body.speed<5 && B->body.speed<5 && !A->wall.spin && !B->wall.spin) {
  float v1[3]={0},v2[3]={0};for(int k=0;k<3;k+=2){v1[k]=(float)((double)A->body.corner[2][k]-B->body.corner[0][k]);v2[k]=(float)((double)A->body.corner[0][k]-B->body.corner[2][k]);}
  float sum=(float)((double)sr_length(v1)+sr_length(v2));if(sum<A->body.width*3)for(int n=0;n<2;n++) {
   car[n]->wall.spin_target=sr_physics_difference(car[n]->physics,car[n]->body.angle[1],.628318548f);car[n]->wall.spin=sr_physics_difference(car[n]->physics,car[n]->wall.spin_target,car[n]->body.angle[1])<0?-1:1;
  }
 }
 return deepest;
}
#ifdef SR_TEST_SEPARATION
void sr_test_separation(int a,int b,int moved);
#endif
int sr_collision_separate(sr_drive*cars,int count,unsigned*contacts)
{
 if(!cars || !contacts || count<1 || count>6)return 0;unsigned hits=0;
 for(int a=0;a<count;a++) {
  float ca[3];sr_mean(cars[a].body.corner,ca);
  for(int b=a+1;b<count;b++) {
   float cb[3];sr_mean(cars[b].body.corner,cb);
   /* Original 0x1e5d8 broad phase uses the first two mean coordinates. */
   double x=(double)ca[0]-cb[0],y=(double)ca[1]-cb[1];
   if(sqrt(x*x+y*y)<cars[a].body.length+cars[b].body.length){
    int moved=sr_separate_pair(cars+a,cars+b)>0;
    hits+=moved;
#ifdef SR_TEST_SEPARATION
    sr_test_separation(a,b,moved);
#endif
   }
  }
 }
 *contacts=hits;return 1;
}
