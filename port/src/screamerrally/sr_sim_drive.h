#ifndef OS_RALLY_DRIVE_H
#define OS_RALLY_DRIVE_H
#include "screamerrally/sr_sim_car.h"
#include "screamerrally/sr_sim_smoke.h"
#include "common/series/lean.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { RALLY_SURFACES=64 };
typedef struct { float grip[3];int roughness,smoke,dispersion,rolling_sound,skid_sound; } rally_surface;
typedef struct {int sample,volume;} rally_tyre_sound;
typedef struct {rally_tyre_sound tyre;int landed;} rally_surface_audio;
/* STARTL 0x19912..0x19b16. Sample zero releases the road voice. */
static inline rally_tyre_sound rally_tyre_cue(float grip,float grounded,float speed,const rally_surface *surface)
{
 if(grounded>0 && grip<.93 && surface->skid_sound){
  double amount=(.93-(double)grip)*10.;
  int volume=(int)((amount<1.?amount:1.)*29952.);
  if(volume)return (rally_tyre_sound){7+surface->skid_sound,volume};
 }
 if(surface->rolling_sound)
  return (rally_tyre_sound){18+surface->rolling_sound,(int)((speed<50.f?speed:50.f)*655.f)};
 return (rally_tyre_sound){0,0};
}
typedef struct {
 int gearing[3];
 rally_surface surface[RALLY_SURFACES];
 /* TRACK_DATA words reached by the last easing row at spring indices 114..143. */
 uint32_t spring_track_words[30];
} rally_track;
typedef struct { int width,length;float wheel[4][3];unsigned char role[16];int body_height; } rally_model;
typedef struct {
 void *user;
 int (*ground)(void *user,int only_whether,int x,int z,int *height,int normal[3],int *kind);
 int (*nearest)(void *user,int walls,int x,int z,float record[7]);
} rally_world;
/* Original 0x1a394 body-only suspension loads; independent of tyre physics. */
typedef vehicle_lean rally_lean;
/* 0x157c4 publishes body block angles in 2048 steps per revolution. */
unsigned rally_model_angle_index(float radians);
float rally_model_angle(float radians);
void rally_wheel_block_pose(int role, const float anchor[3], int bump, float spin, float steer, int angles[3], int origin[3]);
int rally_lean_step(rally_lean *,const rally_suspension *,float speed,float previous_speed,float slip,float step,float collision_time,int width,int length,int blocked,const float easing[100]);
/* The DOS mesh publisher selects live physics or an interpolated copy. */
typedef struct { int position[3]; float angle[3]; } rally_vehicle_pose;
typedef struct {
 rally_car_tuning tuning;rally_track track;rally_model model;
 rally_body body;rally_suspension suspension;rally_powertrain engine;
 rally_steering steering;rally_wall_state wall;rally_wheel_contact contact[4];
 rally_damage damage_state;float damage_factor;
 rally_smoke smoke;rally_lean lean;float previous_speed,collision_time;int contact_hit;int contact_position[4][2],smoke_detail,smoke_carried;
 /* Sample of the external DOS 100 Hz timer shared by smoke and collision sparks. */
 uint32_t effect_ticks;int effect_ticks_valid;
 float grip,right_way,road_heading,clock,previous_angle[3],wheel_rotation[4];
 int wheel_skid[4];unsigned frames;int collisions,speed_penalty,ai_driver;
 float shown_steer;unsigned shown_look;
 float cpu_handicap;
 rally_physics physics;
 int using_display_pose;
 rally_vehicle_pose display_pose;
 int display_rear_wheels[2][3];
} rally_drive;
void rally_drive_publish_pose(rally_drive *,float fraction);
int rally_track_read(const char *text,size_t size,rally_track *out);
int rally_damage_factors_read(const char *text,size_t size,float factors[3]);
int rally_model_read(const unsigned char *data,size_t size,rally_model *out);
/* Original zero-based frame-rate table row (0..49), not a host refresh rate. */
int rally_easing_row(float step);
int rally_easing_coefficients(int row,float out[100]);
/* Original world axes (X, height, Z). The viewer owns camera history. */
typedef struct {
 int position[3];
 float pitch,yaw,roll,distance;
} rally_chase_pose;
void rally_chase_step(rally_chase_pose *pose,const rally_body *body,float top_speed,
                      const float easing[100],int far_view,int snap);
int rally_drive_init(rally_drive *state,const rally_car_tuning *tuning,
                      const rally_track *track,const rally_model *model,
                      const rally_world *world,int x,int z,float heading);
int rally_drive_step(rally_drive *state,const rally_world *world,
                      const rally_car_input *input,float steering,int analog,
                      float step,float raw_step);
/* Race-owned frame scratch. Stages: tyres, world/contact, body, controls.
 * Stage 4 advances engine/presentation without overwriting AI controls.
 * Enables coupled races to defer controls until after collision resolution. */
typedef struct {int previous_contact[4];float elapsed;rally_surface_audio audio;} rally_drive_frame;
/* The replay and live control paths meet after the DOS steering words
 * have been combined. Inputs in this entry already use the original units. */
int rally_drive_stage_sampled(rally_drive *,const rally_world *,const rally_car_input *,float direction,int kind,float step,float raw_step,int stage,rally_drive_frame *);
int rally_drive_stage(rally_drive *,const rally_world *,const rally_car_input *,float steering,int analog,float step,float raw_step,int stage,rally_drive_frame *);
#ifdef __cplusplus
}
#endif
#endif
