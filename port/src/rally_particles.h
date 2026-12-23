#ifndef OS_RALLY_PARTICLES_H
#define OS_RALLY_PARTICLES_H
#include <stdint.h>
enum {RALLY_SPARKS=60};
typedef struct {float position[3],angle[3],velocity[3],life;int active;} rally_spark;
/* Original 0x23378 / 0x24c5c, with explicit clock seed and caller-owned data.
 * group 1 replaces the first 30, group 0 the second 30 sparks. */
int rally_sparks_emit(rally_spark[RALLY_SPARKS],const float[3],const float[3],float impulse,int group,uint32_t clock_seed);
int rally_sparks_emit_state(rally_spark[RALLY_SPARKS],const float[3],const float[3],float impulse,int group,uint32_t clock_seed,uint32_t *next_state);
/* 0x24c5c submits integer world coordinates and 11-bit orientation. */
void rally_spark_pose(const rally_spark *,int position[3],int angle[3]);
int rally_sparks_step(rally_spark[RALLY_SPARKS],float step,float elapsed);
#endif
