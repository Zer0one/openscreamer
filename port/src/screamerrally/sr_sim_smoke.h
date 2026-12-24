#ifndef OS_RALLY_SMOKE_H
#define OS_RALLY_SMOKE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum {SR_SMOKE_PER_CAR=16};
typedef struct {int active,phase,stored[3],position[3];} sr_smoke_puff;
typedef struct {sr_smoke_puff puff[16];float clock;} sr_smoke;
typedef struct {int flags[2],dispersion[2],world[2][3],relative[2][3],position[3];float speed;uint32_t seed;int force,detail,carried;} sr_smoke_input;
/* Original 0x1cd84 / 0x1cf74, retain each slot's single coordinate tuple across camera changes. */
int sr_smoke_emit(sr_smoke *,const sr_smoke_input *,float elapsed);
int sr_smoke_step(sr_smoke *,float step);
int sr_smoke_position(int out[3],const sr_smoke_puff *,const int position[3],float heading,float pitch,int carried);
#ifdef __cplusplus
}
#endif
#endif
