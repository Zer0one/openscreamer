#ifndef OS_RALLY_AI_H
#define OS_RALLY_AI_H
#include "screamerrally/sr_sim_drive.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
 float target[3],route_heading,road_heading,clock,step,aggression,easing;
 int route_speed,arcade,started,id;
} sr_ai_input;
typedef struct {float steering,accelerator,handbrake,pace;} sr_ai_output;
typedef struct {
 int position[3],width,length,controlled;
 float speed,distance,lateral;unsigned flags;
} sr_ai_vehicle;
/* Snapshot in entrant order; only flags are updated. No renderer/host globals. */
int sr_ai_traffic_step(sr_ai_output *,const sr_drive *,const sr_ai_input *,sr_ai_vehicle *,int count);
/* Numerical steering/throttle stage adapted from the original Rally controller.
 * Target advancement and traffic selection are host services. */
int sr_ai_lookahead(float *distance,float speed,float clock,int arcade);
int sr_ai_step(sr_ai_output *out,const sr_drive *car,const sr_ai_input *input);
#ifdef __cplusplus
}
#endif
#endif
