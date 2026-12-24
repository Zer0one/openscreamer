#ifndef OS_RALLY_CAMERA_H
#define OS_RALLY_CAMERA_H
#include "screamerrally/sr_sim_angles.h"

/* Rally camera poses. STARTL 0x13690, 0x13928 and 0x13bcc. Axes are X, height, Z.
 * No game globals, renderer, input API or allocation belongs to this service. */
typedef struct {
    int position[3], height_offset, lateral_offset, along, up;
    float angle[3], lean[3];
} rally_camera_input;
typedef struct { int position[3]; float angle[3]; } rally_camera_pose;

/* STRT3FX 0x3720b validates the saved view, then 0x37732 chooses the
 * initial camera. Time Attack keeps the driver's view during playback. */
static inline int rally_camera_initial_view(unsigned mode,int saved)
{
    if(saved!=2 && saved!=3 && saved!=4 && saved!=6)saved=2;
    if(mode&0x40)return saved==6?2:saved;
    if((mode&0x80) || ((mode&0x100) && !(mode&4)))return 1;
    return saved;
}

/* STARTL 0x255bd reattaches even when a one-entrant replay wraps to
 * the same driver. A negative result leaves the current row intact. */
static inline int rally_camera_replay_target(unsigned mode,unsigned driver_flags,int current,int entrants)
{
    if(!(mode&0x100) || (driver_flags&1) || entrants<=0)return -1;
    return (current+1)%entrants;
}

/* STARTL 0x12c40 scans the common keyboard once, in F1..F10 order.
 * The first held key can belong to the other player. Zero means no change. */
static inline int rally_camera_key_view(unsigned keys,int player,unsigned mode,unsigned driver_flags)
{
    static const int views[]={2,4,6,3};
    if((mode&0x80) || (driver_flags&2))return 0;
    for(int i=0;i<10;i++){
        if(!(keys&(1u<<i)))continue;
        if(i/4==player && i<8)return views[i%4];
        return i==8+player && (mode&0x100)?1:0;
    }
    return 0;
}

static inline void rally_camera_in_car(rally_camera_pose *out,
                                        const rally_camera_input *in, int back)
{
    out->position[0]=in->position[0]+in->lateral_offset;
    out->position[1]=in->position[1]+in->height_offset+400;
    out->position[2]=in->position[2];
    out->angle[0]=(float)((double)in->angle[0]+in->lean[0]);
    out->angle[1]=in->angle[1];
    out->angle[2]=(float)((double)in->angle[2]+(double)in->lean[2]*.5);
    if(back) {
        out->angle[0]=(float)(-(double)in->angle[0]-in->lean[0]);
        out->angle[1]=(float)((double)in->angle[1]+3.14159274f);
        out->angle[2]=(float)(-(double)in->angle[2]-(double)in->lean[2]*.5);
    }
}

static inline void rally_camera_turn(float out[3],const float angle[3],float along,float up)
{
    /* Three rotations retain the original float stores between axes. */
    double s=sin((double)angle[2]),c=cos((double)angle[2]);
    float x=(float)(-up*s),y=(float)(up*c),z=along;
    s=sin(-(double)angle[0]);c=cos(-(double)angle[0]);
    float yy=(float)((double)y*c+(double)z*s);
    z=(float)((double)z*c-(double)y*s);y=yy;
    s=sin((double)angle[1]);c=cos((double)angle[1]);
    out[0]=(float)((double)x*c-(double)z*s);
    out[1]=y;
    out[2]=(float)((double)z*c+(double)x*s);
}

static inline void rally_camera_attached(rally_camera_pose *out,
                                          const rally_camera_input *in,
                                          const float easing[100],int changed,int held)
{
    if(changed && !held) {
        out->angle[0]=(float)(((double)in->angle[0]+in->lean[0])*.5-.3);
        out->angle[2]=(float)(((double)in->angle[2]+in->lean[2])*.5);
    } else {
        float pitch=(float)((double)rally_angle_difference(in->angle[0],-in->lean[0])*.5-.3);
        float roll=(float)((double)rally_angle_difference(in->angle[2],-in->lean[2])*.5);
        out->angle[0]=rally_angle_ease(out->angle[0],pitch,easing[60]);
        out->angle[2]=rally_angle_ease(out->angle[2],roll,easing[60]);
    }
    float heading=(float)((double)in->angle[1]+in->lean[1]);
    out->angle[1]=changed?heading:rally_angle_ease(out->angle[1],heading,easing[80]);
    float along[3],up[3];
    rally_camera_turn(along,out->angle,(float)in->along,0);
    rally_camera_turn(up,out->angle,0,(float)in->up);
    for(int i=0;i<3;i++)
        out->position[i]=(int)((double)(in->position[i]+(i==1?in->height_offset:0))+along[i]+up[i]);
}
#endif
