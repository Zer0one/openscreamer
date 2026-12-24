#ifndef OS_RALLY_RACE_H
#define OS_RALLY_RACE_H
#ifdef __cplusplus
extern "C" {
#endif
/* Race rules consume path-crossing events, not proximity to the finish line.
 * State and records belong to the host; no persistence or presentation occurs. */
enum { RALLY_RACE_FREE=8, RALLY_RACE_SPLIT_SCREEN=64, RALLY_RACE_ATTRACT=128 };
enum { RALLY_EVENT_LAP=1, RALLY_EVENT_BEST_LAP=2, RALLY_EVENT_LAP_RECORD=4,
       RALLY_EVENT_FINISH=8, RALLY_EVENT_RACE_RECORD=16, RALLY_EVENT_SPLIT=32 };
typedef struct {
 int laps,furthest_lap,split,furthest_split;
 float race_time,lap_time,best_lap,split_time[5],best_split[5];
 unsigned flags;float finish_delay;
} rally_race_car;
typedef struct {
 unsigned mode;int target_laps,entrants,keep_records;
 float lap_record,race_record,split_record[5];
} rally_race_rules;
typedef struct {unsigned events;int slot;float gap;int gap_sign;} rally_race_event;
/* Initialize clocks and best-time sentinels; existing content records are
 * supplied separately in rules. Counts are bounded before any mutation. */
int rally_race_init(rally_race_car *car);
int rally_race_lap(rally_race_car *car,rally_race_rules *rules,int by,
                   int timed,int place,rally_race_event *event);
/* Original split samples the player's lap clock even for another entrant.
 * leader_times is indexed by absolute split, supplied by the host. The caller
 * passes the relevant entry and receives a leader update through leader_time. */
int rally_race_split(rally_race_car *car,const rally_race_rules *rules,int by,
                     int place,int show_gap,float player_time,int *leader_time,
                     rally_race_event *event);
#ifdef __cplusplus
}
#endif
#endif
