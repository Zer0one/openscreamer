/* Native Rally race rules. Original record addresses exist only in test tools. */
#include "screamerrally/sr_sim_laps.h"
#include <math.h>
#include <string.h>
#include <limits.h>
static int valid_time(float t){return isfinite(t) && t>=0 && t<=10000000;}
static int valid(const rally_race_car *c,const rally_race_rules *r)
{
 if(!c || !r || r->target_laps<1 || r->target_laps>1000 || r->entrants<1 || r->entrants>16 ||
    c->laps< -100000 || c->laps>100000 || c->furthest_lap<0 || c->furthest_lap>100000 ||
    c->split< -500000 || c->split>500000 || c->furthest_split<0 || c->furthest_split>500000 ||
    (!isfinite(c->finish_delay) || fabsf(c->finish_delay)>10000000) || !valid_time(c->race_time) || !valid_time(c->lap_time) || !valid_time(c->best_lap) ||
    !valid_time(r->lap_record) || !valid_time(r->race_record))return 0;
 for(int i=0;i<5;i++)if(!valid_time(c->split_time[i]) || !valid_time(c->best_split[i]) || !valid_time(r->split_record[i]))return 0;
 return 1;
}
int rally_race_init(rally_race_car *car)
{
 if(!car)return 0;
 rally_race_car c={0};c.best_lap=3599.999f;
 for(int i=0;i<5;i++)c.best_split[i]=3599.999f;
 *car=c;return 1;
}
int rally_race_lap(rally_race_car *car,rally_race_rules *rules,int by,int timed,int place,rally_race_event *event)
{
 if(!event || !valid(car,rules) || by< -1 || by>1 || place<1 || place>rules->entrants*2-1)return 0;
 rally_race_car c=*car;rally_race_rules r=*rules;rally_race_event e={0};
 c.laps+=by;
 if(c.laps>c.furthest_lap) {
  c.furthest_lap=c.laps;
  if(!(r.mode&RALLY_RACE_ATTRACT)) {
   e.events|=RALLY_EVENT_LAP;
   if(timed && c.lap_time<c.best_lap) {
    c.best_lap=c.lap_time;e.events|=RALLY_EVENT_BEST_LAP;
    if(c.best_lap<r.lap_record && r.keep_records){r.lap_record=c.best_lap;e.events|=RALLY_EVENT_LAP_RECORD;}
   }
   if(c.split_time[4]<c.best_split[4]) {
    memcpy(c.best_split,c.split_time,sizeof c.best_split);
    /* The original updates split records even when the lap/race record
     * persistence flag is disabled. Keep this distinct from keep_records. */
    if(c.split_time[4]<r.split_record[4])memcpy(r.split_record,c.split_time,sizeof r.split_record);
   }
   if(c.laps==r.target_laps && !(r.mode&RALLY_RACE_FREE)) {
    c.flags|=3;c.finish_delay=(float)((r.entrants-place)*.2);e.events|=RALLY_EVENT_FINISH;
    if(timed && c.race_time<r.race_record && r.keep_records){r.race_record=c.race_time;e.events|=RALLY_EVENT_RACE_RECORD;}
   }
  }
  c.lap_time=0;
 }
 *car=c;*rules=r;*event=e;return 1;
}
int rally_race_split(rally_race_car *car,const rally_race_rules *rules,int by,int place,int show_gap,float player_time,int *leader_time,rally_race_event *event)
{
 if(!event || !leader_time || !valid(car,rules) || (!(rules->mode&RALLY_RACE_ATTRACT) && (by< -5 || by>5)) || place<1 || place>rules->entrants*2-1 || !valid_time(player_time))return 0;
 rally_race_car c=*car;rally_race_event e={0};int leader=*leader_time;
 if(!(rules->mode&RALLY_RACE_ATTRACT)) {
  int previous=c.split;c.split+=by;
  if(c.split< -500000 || c.split>500000)return 0;
  if(c.split>c.furthest_split) {
   int slot=previous%5;if(slot<0)return 0;c.furthest_split=c.split;e.events=RALLY_EVENT_SPLIT;e.slot=slot;
   if(place==1)leader=(int)c.race_time;
   else if(show_gap || (rules->mode&RALLY_RACE_SPLIT_SCREEN)) {
    e.gap=fabsf((float)leader-c.race_time);e.gap_sign=1;
   }
   if((rules->mode&RALLY_RACE_FREE) && rules->split_record[slot]!=3599.999f) {
    e.gap=fabsf((float)((double)rules->split_record[slot]-c.split_time[slot]));
    e.gap_sign=c.split_time[slot]-rules->split_record[slot]>=0?1:-1;
   }
   c.split_time[slot]=player_time;
  }
 }
 *car=c;*leader_time=leader;*event=e;return 1;
}
