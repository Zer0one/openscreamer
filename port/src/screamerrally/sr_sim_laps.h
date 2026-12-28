#ifndef OS_RALLY_RACE_H
#define OS_RALLY_RACE_H
#ifdef __cplusplus
extern "C" {
#endif
/* Race rules consume path-crossing events, not proximity to the finish line.
 * State and records belong to the host; no persistence or presentation occurs. */
enum { SR_RACE_FREE=8, SR_RACE_LINKED=32, SR_RACE_SPLIT_SCREEN=64, SR_RACE_ATTRACT=128 };
enum { SR_EVENT_LAP=1, SR_EVENT_BEST_LAP=2, SR_EVENT_LAP_RECORD=4,
       SR_EVENT_FINISH=8, SR_EVENT_RACE_RECORD=16, SR_EVENT_SPLIT=32 };
enum { SR_CAR_LEFT=4 };
typedef struct {
 int laps,furthest_lap,split,furthest_split;
 float race_time,lap_time,best_lap,split_time[5],best_split[5];
 unsigned flags;float finish_delay;       /* 1, 2: over the line; SR_CAR_LEFT: its player is no longer there */
} sr_race_car;
typedef struct {
 unsigned mode;int target_laps,entrants,keep_records;
 float lap_record,race_record,split_record[5];
} sr_race_rules;
typedef struct {unsigned events;int slot;float gap;int gap_sign;} sr_race_event;
/* Initialize clocks and best-time sentinels; existing content records are
 * supplied separately in rules. Counts are bounded before any mutation. */
int sr_race_init(sr_race_car *car);
int sr_race_lap(sr_race_car *car,sr_race_rules *rules,int by,
                   int timed,int place,sr_race_event *event);
/* Original split samples the player's lap clock even for another entrant.
 * leader_times is indexed by absolute split, supplied by the host. The caller
 * passes the relevant entry and receives a leader update through leader_time. */
int sr_race_split(sr_race_car *car,const sr_race_rules *rules,int by,
                     int place,int show_gap,float player_time,int *leader_time,
                     sr_race_event *event);
#ifdef __cplusplus
}
#endif
#endif
