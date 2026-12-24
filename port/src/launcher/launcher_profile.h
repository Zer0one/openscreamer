#ifndef OS_LAUNCHER_PROFILE_H
#define OS_LAUNCHER_PROFILE_H
#include "engine/content_profile.h"
/* Stable saved IDs are independent of visible row order and GPU availability.
 * A frontend may use these profiles without SDL, a window or a DOS executable. */
typedef struct {int saved_id,label,game,renderer,highcolor;const char *title;} os_launch_profile;
static const os_launch_profile os_launch_profiles[] = {
 {1,66,OS_GAME_SCREAMER,0,0,"SCREAMER"},
 {2,67,OS_GAME_SCREAMER2,0,0,"SCREAMER 2"},
 {4,69,OS_GAME_SCREAMER2,0,1,"SCREAMER 2 (65K)"},
 {3,68,OS_GAME_SCREAMER2,1,1,"SCREAMER 2 (3DFX)"},
 {5,71,OS_GAME_RALLY,0,0,"SCREAMER RALLY"},
 {6,72,OS_GAME_RALLY,0,1,"SCREAMER RALLY (65K)"},
 {7,73,OS_GAME_RALLY,1,1,"SCREAMER RALLY (3DFX)"}
};
#define OS_LAUNCH_PROFILES (sizeof os_launch_profiles / sizeof os_launch_profiles[0])
#endif
