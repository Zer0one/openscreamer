#ifndef OS_RALLY_SESSION_H
#define OS_RALLY_SESSION_H
#include "screamerrally/sr_sim_ai.h"
#include "screamerrally/sr_sim_clock.h"
#include "screamerrally/sr_world_path.h"
#include "screamerrally/sr_sim_laps.h"
#include "screamerrally/sr_sim_competition.h"
#include "screamerrally/sr_sim_collision.h"
#include "screamerrally/sr_sim_sparks.h"
enum {SR_MODE_ATTRACT=0x80};
enum {SR_ENTRANTS=6,SR_SESSION_SPLITS=5005};
#ifdef __cplusplus
extern "C" {
#endif
/* Optional read-only diagnostic observer supplied by the caller. The service
 * owns no log/file; original-input audits use this at the actual live AI call. */
/* (a test: the car before its AI, what the AI was given and answered, and the car and its timing after) */
typedef void (*sr_ai_observer)(void *,const sr_drive *,const sr_ai_input *,const sr_ai_vehicle *,const sr_ai_vehicle *,int,const sr_ai_output *,const sr_drive *,const sr_race_car *);
typedef void (*sr_track_observer)(void *,unsigned,int,const float [3],float,float,int,int,const sr_path_cursor *);
typedef struct sr_session {
 sr_drive car[SR_ENTRANTS];sr_race_car timing[SR_ENTRANTS];
 sr_path_cursor cursor[SR_ENTRANTS];sr_path path[2];sr_race_rules rules;
 sr_race_event event[SR_ENTRANTS];int place[SR_ENTRANTS],finish_place[SR_ENTRANTS],finish_count,leader[SR_SESSION_SPLITS];
 unsigned seed;
 unsigned frames,collisions;int count;float clock;
 sr_clock_sample time;
 const sr_path_metrics *metrics[2];
 sr_competition_config competition_config;
 sr_competitor competitor[SR_ENTRANTS];
 sr_competitor competition_before[SR_ENTRANTS];
 unsigned traffic_flags[SR_ENTRANTS];
 sr_collision_event impact;int wall_sample[18],wall_sample_count,wall_samples_before_pair,wall_samples_before_car_retry;
 sr_surface_audio surface_audio[SR_ENTRANTS],retry_audio[SR_ENTRANTS];
 unsigned audio_retry_mask;
 float knock[SR_ENTRANTS]; /* The hardest knock of the tick, by the force the damage is counted from. */
 sr_spark spark[SR_SPARKS];
 int competition_on,difficulty;unsigned mode;
 int attack_place; /* Shared rank of two independently clocked Time Attack drivers. */
 const struct sr_session *attack_peer; /* Borrowed for traffic avoidance after finishing. */
 int attack_driver;
 sr_track_observer track_observer;void *track_observer_user;
 sr_ai_observer ai_observer;void *ai_observer_user;
 int own;           /* the car of this machine's player: 0 but in a race of linked machines */
 int players;       /* linked machines: how many cars, from the first, have a player; 0 otherwise */
} sr_session;
typedef struct {sr_car_input pedals;float steer;int analog;int sampled_kind_plus_one;} sr_local_input;
int sr_session_init_mode(sr_session *,const sr_drive *,int,const sr_path *,const sr_path *,
                            int laps,unsigned mode,const sr_world *);
/* Sample for the local listener, or -1 when the sweep produces no sound. */
int sr_session_pair_sample(const sr_session *);
/* Zero ticks replays the fixed 40 ms standalone format. */
int sr_session_tick_players(sr_session *,const sr_world *,const sr_local_input *,int players,int autopilot,unsigned ticks);
int sr_session_replay_tick(sr_session *,const sr_world *,const sr_local_input *,sr_clock_sample,int steering_kind);
int sr_session_step_players(sr_session *,const sr_world *,const sr_local_input *,int players,int autopilot);
/* Prepared vehicles and immutable spline views are supplied by the host. */
int sr_session_init(sr_session *session,const sr_drive *cars,int count,const sr_path *player_path,const sr_path *ai_path,int laps,const sr_world *world);
/* Metrics are immutable and borrowed for the session lifetime; config is copied. */
int sr_session_competition(sr_session *,const sr_path_metrics *,const sr_path_metrics *,const sr_competition_config *,int difficulty,unsigned mode);
int sr_session_step(sr_session *session,const sr_world *world,const sr_car_input *input,float steer,int analog,int autopilot);
#ifdef __cplusplus
}
#endif
#endif
