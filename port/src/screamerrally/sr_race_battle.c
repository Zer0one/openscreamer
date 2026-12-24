#include "screamerrally/sr_menu_state.h"
#include "screamerrally/sr_sim_grid.h"
#include "screamerrally/sr_sim_laps.h"
#include <string.h>

/* STARTL 0x2af24, local mode 3. Generate the CPU roster from the current
 * team's model before the two Battle players overwrite the first slots. */
int sr_battle_prepare(const sr_profile *profile,sr_battle_start *out)
{
 if(!out || !sr_profile_valid(profile) || profile->circuit_slot>=profile->open_tracks)return 0;
 const sr_choice *c=&profile->choice;
 sr_battle_start race={.count=profile->battle_opponents?6:2,.mode=SR_RACE_SPLIT_SCREEN,
  .track=sr_track_order[profile->circuit_slot],.laps=c->laps,.detail=c->detail,
  .damage_enabled=!c->disable_damage,.music=c->music,.standard={2,2,-1,2,2,2}};
 if(!sr_roster_models(race.models,c->car,3,0,profile->fifth[c->team],2-c->difficulty))return 0;
 for(int i=0;i<2;i++){
  race.models[i]=profile->battle_car[i];
  race.automatic[i]=!profile->manual[i];
  memcpy(race.names[i],i==0?profile->name:profile->second_name,3);
 }
 *out=race;
 return 1;
}
