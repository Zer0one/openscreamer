#ifndef OS_RALLY_COLLISION_H
#define OS_RALLY_COLLISION_H
#include "screamerrally/sr_sim_drive.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Fraction in [0,1], or 2 for no swept crossing. Points are x/up/z. */
float sr_collision_gate(const float[3],const float[3],const float[3],const float[3],const float[3],const float[3]);
typedef struct {float fraction,edge_share,point[3],velocity[3],impulse;int a,b,corner,edge;unsigned affected;int sample;} sr_collision_event;
int sr_collision_sweep(sr_drive *,const sr_drive *previous,int count,sr_collision_event *);
int sr_collision_separate(sr_drive *,int count,unsigned *contacts);
#ifdef __cplusplus
}
#endif
#endif
