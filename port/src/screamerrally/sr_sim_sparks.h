#ifndef OS_RALLY_PARTICLES_H
#define OS_RALLY_PARTICLES_H
#include <stdint.h>
enum {SR_SPARKS=60};
typedef struct {float position[3],angle[3],velocity[3],life;int active;} sr_spark;
/* Original 0x23378 / 0x24c5c, with explicit clock seed and caller-owned data.
 * group 1 replaces the first 30, group 0 the second 30 sparks. */
int sr_sparks_emit(sr_spark[SR_SPARKS],const float[3],const float[3],float impulse,int group,uint32_t clock_seed);
int sr_sparks_emit_state(sr_spark[SR_SPARKS],const float[3],const float[3],float impulse,int group,uint32_t clock_seed,uint32_t *next_state);
/* 0x24c5c submits integer world coordinates and 11-bit orientation. */
void sr_spark_pose(const sr_spark *,int position[3],int angle[3]);
int sr_sparks_step(sr_spark[SR_SPARKS],float step,float elapsed);
#endif
