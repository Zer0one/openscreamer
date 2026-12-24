#ifndef OS_RALLY_FRAME_H
#define OS_RALLY_FRAME_H
#include "screamerrally/sr_sim_collision.h"
#ifdef __cplusplus
extern "C" {
#endif
enum {SR_FRAME_CARS=6};
typedef struct {sr_car_input pedals;float steer;int analog,moving;} sr_frame_input;
typedef struct {sr_drive_frame car[SR_FRAME_CARS];sr_collision_event impact;unsigned separations;sr_wall_state wall[18];int wall_car[18],wall_count,walls_before_sweep,walls_before_car_retry;
 sr_surface_audio first_audio[SR_FRAME_CARS];unsigned retried;
} sr_frame_result;
/* 0x23d34 coupled physics: stage-major first pass, swept hit, at most one
 * shortened pair retry, separation. Controls/presentation follow in the host.
 * Caller-owned state, transactional failure, no clock or frontend services. */
int sr_frame_step(sr_drive *,int,const sr_world *,const sr_frame_input *,float step,float elapsed,sr_frame_result *);
#ifdef __cplusplus
}
#endif
#endif
