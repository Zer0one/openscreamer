#ifndef OS_RALLY_COLLISION_H
#define OS_RALLY_COLLISION_H
#include "screamerrally/sr_sim_drive.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Fraction in [0,1], or 2 for no swept crossing. Points are x/up/z. */
float rally_collision_gate(const float[3],const float[3],const float[3],const float[3],const float[3],const float[3]);
typedef struct {float fraction,edge_share,point[3],velocity[3],impulse;int a,b,corner,edge;unsigned affected;int sample;} rally_collision_event;
int rally_collision_sweep(rally_drive *,const rally_drive *previous,int count,rally_collision_event *);
int rally_collision_separate(rally_drive *,int count,unsigned *contacts);
#ifdef __cplusplus
}
#endif
#endif
