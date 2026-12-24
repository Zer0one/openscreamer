#ifndef OS_RALLY_FRAME_H
#define OS_RALLY_FRAME_H
#include "screamerrally/sr_sim_collision.h"
#ifdef __cplusplus
extern "C" {
#endif
enum {RALLY_FRAME_CARS=6};
typedef struct {rally_car_input pedals;float steer;int analog,moving;} rally_frame_input;
typedef struct {rally_drive_frame car[RALLY_FRAME_CARS];rally_collision_event impact;unsigned separations;rally_wall_state wall[18];int wall_car[18],wall_count,walls_before_sweep,walls_before_car_retry;
 rally_surface_audio first_audio[RALLY_FRAME_CARS];unsigned retried;
} rally_frame_result;
/* 0x23d34 coupled physics: stage-major first pass, swept hit, at most one
 * shortened pair retry, separation. Controls/presentation follow in the host.
 * Caller-owned state, transactional failure, no clock or frontend services. */
int rally_frame_step(rally_drive *,int,const rally_world *,const rally_frame_input *,float step,float elapsed,rally_frame_result *);
#ifdef __cplusplus
}
#endif
#endif
