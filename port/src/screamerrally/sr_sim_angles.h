#ifndef OS_RALLY_ANGLES_H
#define OS_RALLY_ANGLES_H
#include "screamerrally/sr_sim_car.h"
#include <math.h>
#include <stdint.h>

/* Rally's stored-angle easing: keep its asymmetric float-rounding points. */
static inline float rally_angle_ease(float value,float target,float coefficient)
{
    double difference;
    if(value<target) {
        double gap=(double)target-value;
        difference=gap>=3.14159274f?-((double)(float)gap-6.28318548f):(double)value-target;
    } else {
        double gap=(double)value-target;
        difference=gap>=3.14159274f?-((double)target-value+6.28318548f):(float)gap;
    }
    float angle=value==target?value:(float)(difference*coefficient+target);
    if(angle<0)angle=(float)((double)angle+6.28318548f);
    else if(angle>=6.28318548f)angle=(float)((double)angle-6.28318548f);
    return angle;
}

/* STARTL 0x14310 tests the first difference before its float store is
 * rounded. Later turns compare the stored angle, including negative pi. */
static inline float rally_wrap_difference(double difference)
{
    float angle=(float)difference;
    if(difference>3.14159274f){
        do {angle-=6.28318548f;} while(angle>3.14159274f);
    }
    while(angle< -3.14159274f)angle+=6.28318548f;
    return angle;
}

static inline float rally_angle_difference(float a,float b)
{
    return rally_wrap_difference((double)a-b);
}

static inline float rally_physics_difference(rally_physics physics,float a,float b)
{
    double difference=(double)a-b;
    return rally_wrap_difference(physics==RALLY_PHYSICS_DOS || physics==RALLY_PHYSICS_OSR_11 || physics==RALLY_PHYSICS_OSR_12?difference:(float)difference);
}

/* STARTL 0x2ae40. Distance squares wrap as 32-bit integers. The heading
 * uses floating-point coordinates instead. Watcom acos returns zero on a
 * domain error; the signed square-root helper returns zero below zero. */
static inline void rally_look_angles(float out[3],const int target[3],const int eye[3])
{
    uint32_t x=(uint32_t)eye[0]-(uint32_t)target[0];
    uint32_t y=(uint32_t)eye[1]-(uint32_t)target[1];
    uint32_t z=(uint32_t)eye[2]-(uint32_t)target[2];
    double fx=(float)(int32_t)x, fz=(float)(int32_t)z;
    double radius=sqrt(fx*fx+fz*fz);
    float heading=radius>0?(float)acos(fx/radius):0;
    if(fz<0)heading=6.28318548f-heading;
    out[1]=heading-1.57079637f;

    uint32_t horizontal=x*x+z*z;
    int32_t total=(int32_t)(horizontal+y*y);
    float length=total>0?(float)sqrt((double)total):0;
    double flat=(int32_t)horizontal>0?sqrt((double)(int32_t)horizontal):0;
    double pitch=0;
    if(length>0){
        float ratio=(float)(flat/length);
        if(ratio<=1.f)pitch=acos((double)ratio);
    }
    out[0]=(float)((int32_t)y<0?pitch:(double)6.28318548f-pitch);
    out[2]=0;
}
#endif
