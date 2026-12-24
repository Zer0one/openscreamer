#ifndef OS_RALLY_COMPETITION_H
#define OS_RALLY_COMPETITION_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { SR_COMPETITION_MAX=6 };
typedef struct {float skills[3][7],spacing_km,spacing_strength,overtake_seconds;} sr_competition_config;
typedef struct {float progress,distance,handicap;unsigned flags;int controlled,place;} sr_competitor;
/* Rally GAME/MISC.DTR tables, including the DISTANCER stage absent in S2.
 * No I/O, original-record aliases or frontend dependencies. */
int sr_competition_read(const char*,size_t,sr_competition_config*);
void sr_competition_rank(sr_competitor*,int count);
int sr_competition_step(sr_competitor*,int count,const sr_competition_config*,int difficulty,unsigned mode,float clock);
#ifdef __cplusplus
}
#endif
#endif
