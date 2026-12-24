#ifndef OS_RALLY_SESSION_H
#define OS_RALLY_SESSION_H
#include "screamerrally/sr_sim_ai.h"
#include "screamerrally/sr_sim_clock.h"
#include "screamerrally/sr_world_path.h"
#include "screamerrally/sr_sim_laps.h"
#include "screamerrally/sr_sim_competition.h"
#include "screamerrally/sr_sim_collision.h"
#include "screamerrally/sr_sim_sparks.h"
enum {RALLY_MODE_ATTRACT=0x80};
enum {RALLY_ENTRANTS=6,RALLY_SESSION_SPLITS=5005};
#ifdef __cplusplus
extern "C" {
#endif
/* Optional read-only diagnostic observer supplied by the caller. The service
 * owns no log/file; original-input audits use this at the actual live AI call. */
typedef void (*rally_ai_observer)(void *,const rally_drive *,const rally_ai_input *,const rally_ai_vehicle *,const rally_ai_vehicle *,int,const rally_ai_output *,float);
typedef void (*rally_track_observer)(void *,unsigned,int,const float [3],float,float,int,int,const rally_path_cursor *);
typedef struct rally_session {
 rally_drive car[RALLY_ENTRANTS];rally_race_car timing[RALLY_ENTRANTS];
 rally_path_cursor cursor[RALLY_ENTRANTS];rally_path path[2];rally_race_rules rules;
 rally_race_event event[RALLY_ENTRANTS];int place[RALLY_ENTRANTS],finish_place[RALLY_ENTRANTS],finish_count,leader[RALLY_SESSION_SPLITS];
 unsigned seed;
 unsigned frames,collisions;int count;float clock;
 rally_clock_sample time;
 const rally_path_metrics *metrics[2];
 rally_competition_config competition_config;
 rally_competitor competitor[RALLY_ENTRANTS];
 rally_competitor competition_before[RALLY_ENTRANTS];
 unsigned traffic_flags[RALLY_ENTRANTS];
 rally_collision_event impact;int wall_sample[18],wall_sample_count,wall_samples_before_pair,wall_samples_before_car_retry;
 rally_surface_audio surface_audio[RALLY_ENTRANTS],retry_audio[RALLY_ENTRANTS];
 unsigned audio_retry_mask;
 rally_spark spark[RALLY_SPARKS];
 int competition_on,difficulty;unsigned mode;
 int attack_place; /* Shared rank of two independently clocked Time Attack drivers. */
 const struct rally_session *attack_peer; /* Borrowed for traffic avoidance after finishing. */
 int attack_driver;
 rally_track_observer track_observer;void *track_observer_user;
 rally_ai_observer ai_observer;void *ai_observer_user;
} rally_session;
typedef struct {rally_car_input pedals;float steer;int analog;int sampled_kind_plus_one;} rally_local_input;
int rally_session_init_mode(rally_session *,const rally_drive *,int,const rally_path *,const rally_path *,
                            int laps,unsigned mode,const rally_world *);
/* Sample for the local listener, or -1 when the sweep produces no sound. */
int rally_session_pair_sample(const rally_session *);
/* Zero ticks replays the fixed 40 ms standalone format. */
int rally_session_tick_players(rally_session *,const rally_world *,const rally_local_input *,int players,int autopilot,unsigned ticks);
int rally_session_replay_tick(rally_session *,const rally_world *,const rally_local_input *,rally_clock_sample,int steering_kind);
int rally_session_step_players(rally_session *,const rally_world *,const rally_local_input *,int players,int autopilot);
/* Prepared vehicles and immutable spline views are supplied by the host. */
int rally_session_init(rally_session *session,const rally_drive *cars,int count,const rally_path *player_path,const rally_path *ai_path,int laps,const rally_world *world);
/* Metrics are immutable and borrowed for the session lifetime; config is copied. */
int rally_session_competition(rally_session *,const rally_path_metrics *,const rally_path_metrics *,const rally_competition_config *,int difficulty,unsigned mode);
int rally_session_step(rally_session *session,const rally_world *world,const rally_car_input *input,float steer,int analog,int autopilot);
#ifdef __cplusplus
}
#endif
#endif
