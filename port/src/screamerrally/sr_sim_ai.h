#ifndef OS_RALLY_AI_H
#define OS_RALLY_AI_H
#include "screamerrally/sr_sim_drive.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
 float target[3],route_heading,road_heading,clock,step,aggression,easing;
 int route_speed,arcade,started,id;
} rally_ai_input;
typedef struct {float steering,accelerator,handbrake,pace;} rally_ai_output;
typedef struct {
 int position[3],width,length,controlled;
 float speed,distance,lateral;unsigned flags;
} rally_ai_vehicle;
/* Snapshot in entrant order; only flags are updated. No renderer/host globals. */
int rally_ai_traffic_step(rally_ai_output *,const rally_drive *,const rally_ai_input *,rally_ai_vehicle *,int count);
/* Numerical steering/throttle stage adapted from the original Rally controller.
 * Target advancement and traffic selection are host services. */
int rally_ai_lookahead(float *distance,float speed,float clock,int arcade);
int rally_ai_step(rally_ai_output *out,const rally_drive *car,const rally_ai_input *input);
#ifdef __cplusplus
}
#endif
#endif
