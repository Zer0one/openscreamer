#ifndef OS_RALLY_COMPETITION_H
#define OS_RALLY_COMPETITION_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { RALLY_COMPETITION_MAX=6 };
typedef struct {float skills[3][7],spacing_km,spacing_strength,overtake_seconds;} rally_competition_config;
typedef struct {float progress,distance,handicap;unsigned flags;int controlled,place;} rally_competitor;
/* Rally GAME/MISC.DTR tables, including the DISTANCER stage absent in S2.
 * No I/O, original-record aliases or frontend dependencies. */
int rally_competition_read(const char*,size_t,rally_competition_config*);
void rally_competition_rank(rally_competitor*,int count);
int rally_competition_step(rally_competitor*,int count,const rally_competition_config*,int difficulty,unsigned mode,float clock);
#ifdef __cplusplus
}
#endif
#endif
