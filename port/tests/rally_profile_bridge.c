/* Private unlocked profiles for bounded integration campaigns. No user file
 * or production unlock rule is changed. */
#include "screamerrally/sr_menu_state.h"
int verification_profile(unsigned char*out,int car,int difficulty,int laps)
{
 rally_profile p;rally_profile_init(&p);p.open_tracks=7;p.open_league=3;
 for(int i=0;i<4;i++)p.fifth[i]=1;p.choice.car=car;p.choice.difficulty=difficulty;p.choice.laps=laps;
 return rally_profile_encode(&p,out,RALLY_PROFILE_BYTES);
}
