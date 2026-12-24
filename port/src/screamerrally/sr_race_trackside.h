#ifndef OS_RALLY_TRACKSIDE_H
#define OS_RALLY_TRACKSIDE_H
#include "screamerrally/sr_sim_drive.h"
#include "screamerrally/sr_sim_angles.h"
#include <math.h>
#include <string.h>

/* CAMERASn.MCM, STARTL loader 0x14270. The embedded table in the original
 * camera record occupies 0xa00 bytes starting at offset 0x60. */
typedef struct {
    int position[3];
    float angle[3];
    int kind;
    float factor;
} rally_trackside_row;
typedef struct {
    rally_trackside_row rows[80];
    int count, index, followed, advance;
    float orbit[2];
} rally_trackside;

/* STARTL 0x2556b subtracts two saved floats in the x87 register before
 * truncating. Rounding the difference back to float can miss a crossing. */
static inline int rally_trackside_request(float clock,float elapsed)
{
    return (int)clock%10==0 && (int)((double)clock-elapsed)%10!=0;
}

static inline int rally_trackside_nearest(const rally_trackside *cam,const int position[3])
{
    int best=-1, row=cam->index;
    for(int i=0;i<cam->count;i++){
        double x=(cam->rows[i].position[0]>>6)-(position[0]>>6);
        double z=(cam->rows[i].position[2]>>6)-(position[2]>>6);
        double distance=sqrt(x*x+z*z);
        if(distance!=0 && (best<0 || distance<best)){best=(int)distance;row=i;}
    }
    return row;
}

/* STARTL 0x131ec, 0x13248, 0x1337c, 0x13474, 0x135ac and look-at 0x2ae40. */
static inline void rally_trackside_pose(rally_chase_pose *p,const rally_trackside_row *r,
                                        const int car[3],float speed,float dt,int changed,float orbit[2])
{
    const float tau=6.28318548f;
    if(r->kind==0){
        memcpy(p->position,r->position,sizeof p->position);
        p->pitch=r->angle[0];p->yaw=r->angle[1];p->roll=r->angle[2];
        return;
    }
    if(r->kind==1){
        if(changed)memcpy(p->position,r->position,sizeof p->position);
        else if(r->factor!=0){
            float k=(r->factor*speed)*111.f;
            p->position[0]=(int)(p->position[0]+cos(p->pitch)*sin(p->yaw)*k*dt);
            p->position[1]=(int)(p->position[1]+sin(p->pitch)*k*dt);
            p->position[2]=(int)(p->position[2]-cos(p->pitch)*cos(p->yaw)*k*dt);
        }
    }else if(r->kind==2){
        double share=.8-r->factor*.75;
        for(int k=0;k<3;k++)p->position[k]=(int)((r->position[k]-car[k])*share+car[k]);
    }else{
        int radius,height;
        float angle;
        if(r->kind==3){
            radius=1100;
            height=(int)(sin((double)orbit[0]*12.566371f)*220.+440.);
            angle=orbit[1]*tau;
            for(int k=0;k<2;k++){
                orbit[k]=(float)(orbit[k]+(r->factor*.5+.1)*dt);
                if(orbit[k]>1)orbit[k]-=1;
            }
        }else{
            radius=(int)(1320.+500.*r->factor);
            height=(int)(550.+200.*r->factor);
            angle=r->angle[1]+3.14159274f;
        }
        p->position[0]=car[0]+(int)((double)radius*cosf(angle));
        p->position[1]=car[1]+height;
        p->position[2]=car[2]-(int)((double)radius*sinf(angle));
    }
    float angles[3];
    rally_look_angles(angles,car,p->position);
    p->pitch=angles[0];
    p->yaw=angles[1];
    p->roll=r->kind<=2?r->angle[2]:0;
}
#endif
