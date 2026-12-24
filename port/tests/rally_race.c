#undef NDEBUG
#include <assert.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "screamerrally/sr_sim_laps.h"
int main(void)
{
 rally_race_car c;rally_race_init(&c);
 rally_race_rules r={.target_laps=3,.entrants=4,.keep_records=1,.lap_record=100,.race_record=300,.split_record={20,40,60,80,100}};
 rally_race_event e;int leader=0;c.race_time=20;
 assert(rally_race_split(&c,&r,1,1,0,20,&leader,&e));assert(c.split==1 && c.split_time[0]==20 && leader==20);
 rally_race_car separate=c,copy=c;c.race_time=40;
 assert(rally_race_split(&c,&r,-1,1,0,40,&leader,&e));assert(c.split==0 && !e.events);
 assert(rally_race_split(&c,&r,1,1,0,40,&leader,&e));assert(c.split==1 && !e.events && c.split_time[0]==20);
 assert(!memcmp(&separate,&copy,sizeof copy));
 c.lap_time=90;c.race_time=90;
 assert(rally_race_lap(&c,&r,1,1,1,&e));assert(c.laps==1 && c.lap_time==0 && c.best_lap==90 && r.lap_record==90);
 assert(e.events&RALLY_EVENT_LAP_RECORD);
 c.lap_time=10;
 assert(rally_race_lap(&c,&r,-1,1,1,&e));assert(!e.events && c.lap_time==10);
 assert(rally_race_lap(&c,&r,1,1,1,&e));assert(!e.events && c.best_lap==90 && c.lap_time==10);
 c.lap_time=95;assert(rally_race_lap(&c,&r,1,1,1,&e));
 c.lap_time=85;c.race_time=270;assert(rally_race_lap(&c,&r,1,1,1,&e));assert(e.events&RALLY_EVENT_FINISH);assert(c.flags==3 && c.finish_delay==.6f && r.race_record==270);
 rally_race_car old=c;rally_race_rules saved=r;
 assert(!rally_race_lap(&c,&r,INT32_MAX,1,1,&e));assert(!memcmp(&old,&c,sizeof c) && !memcmp(&saved,&r,sizeof r));
 c.lap_time=NAN;old=c;assert(!rally_race_lap(&c,&r,1,1,1,&e));assert(!memcmp(&old,&c,sizeof c));
 /* Modes keep their original differences: attract advances only lap history;
  * free driving records laps but never finishes. */
 rally_race_init(&c);r.mode=RALLY_RACE_ATTRACT;c.lap_time=15;
 assert(rally_race_lap(&c,&r,1,1,1,&e));assert(c.laps==1 && c.furthest_lap==1 && c.lap_time==0 && !e.events);
 c.split=4;c.furthest_split=4;assert(rally_race_split(&c,&r,1,1,0,5,&leader,&e));assert(c.split==4 && !e.events);
 rally_race_init(&c);r.mode=RALLY_RACE_FREE;r.target_laps=1;c.lap_time=50;
 assert(rally_race_lap(&c,&r,1,1,1,&e));assert(!(e.events&RALLY_EVENT_FINISH) && !c.flags);
 /* A following car takes the player's lap clock for its split sample,
  * while the leader comparison uses the race clock. */
 rally_race_init(&c);r.mode=0;c.race_time=120;leader=100;
 assert(rally_race_split(&c,&r,1,2,1,37,&leader,&e));
 assert(c.split_time[0]==37 && leader==100 && e.gap==20 && e.gap_sign==1);
 /* Deterministic restart: same prescribed event sequence, private clocks. */
 rally_race_car a,b;rally_race_init(&a);rally_race_init(&b);rally_race_rules ra=r,rb=r;
 for(int k=0;k<3;k++) {
  a.lap_time=b.lap_time=60+k;a.race_time=b.race_time=(k+1)*61;
  assert(rally_race_lap(&a,&ra,1,1,1,&e));assert(rally_race_lap(&b,&rb,1,1,1,&e));
  assert(!memcmp(&a,&b,sizeof a) && !memcmp(&ra,&rb,sizeof ra));
 }
 /* The original ordered tie pass can temporarily rank a tied car seventh
 * among six. Preserve its negative finish timer, consumed/clamped next frame. */
 {rally_race_car tied;rally_race_init(&tied);rally_race_rules rule={.target_laps=1,.entrants=6};rally_race_event event;assert(rally_race_lap(&tied,&rule,1,0,7,&event));assert(tied.finish_delay<0 && (event.events&RALLY_EVENT_FINISH));}
 return 0;
}
