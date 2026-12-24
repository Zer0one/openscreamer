#include <stdio.h>

#include "screamerrally/sr_hud_instruments.h"
#include "screamerrally/sr_race_loading.h"
#include "screamerrally/sr_save_choice.h"

#define OPENSCREAMER_RALLY_LOADING_H

/* STARTL 0x2c7a0. Time Attack reads the three-lap time. The driver name is
 * looked up with the current length setting even in that branch. */
int rally_loading_records(const rally_choice_disk *scores,int category,int track,int length,
                                 char result[2][32])
{
 if(category<0 || category>2)return 0;
 for(int lap=0;lap<2;lap++){
  int group=rally_score_group(category,track,length,lap);
  if(group<0)return 0;
  int name_group=group;
  if(category==2 && !lap)name_group=rally_score_length_group(category,track,length);
  rally_score_row score,driver;
  if(!rally_score_read(scores,group,0,&score) || !rally_score_read(scores,name_group,0,&driver))return 0;
  char time[20]="--:--:--";
  if(score.time!=3599.999f)rally_format_race_time(time,sizeof time,score.time);
  snprintf(result[lap],32,"%s %.3s",time,driver.name);
 }
 return 1;
}
