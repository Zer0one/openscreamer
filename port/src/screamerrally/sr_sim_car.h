/* Rally vehicle model, independent of SDL, rendering and executable layouts.
 * R2a: parameters, player setup, gearbox, engine, steering and pedal forces. This is not
 * a vehicle integrator: wheel contacts/suspension must supply the feedback. */
#ifndef OS_RALLY_CAR_H
#define OS_RALLY_CAR_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { SR_CAR_SPECS = 20, SR_GEARS = 4 };
/* The DOS runtime truncates with masked x87 exceptions. FISTP stores
 * integer indefinite for a NaN or an unrepresentable truncated result. */
static inline int32_t sr_trunc_i32(double x)
{
    return x > -2147483649.0 && x < 2147483648.0 ? (int32_t)x : INT32_MIN;
}

/* Integer position arithmetic in the original wraps at 32 bits. */
static inline int32_t sr_add_i32(int32_t a,int32_t b)
{
    return (int32_t)((uint32_t)a+(uint32_t)b);
}
static inline int32_t sr_sub_i32(int32_t a,int32_t b)
{
    return (int32_t)((uint32_t)a-(uint32_t)b);
}

typedef struct {
    float top_speed, max_rpm;
    int automatic, gears;
    float max_steer, acceleration, grip;
    float wheel_grip[4], drive_share[4];
    float alignment, brake_ratio;
    int spring, ride_height, extension, camera_back, camera_height;
} sr_car_spec;

typedef struct {
    int steering, gearing, tyre, front_spring, rear_spring, brake_balance;
} sr_car_setup;

typedef struct {
    sr_car_spec spec;
    int tyre;
    float engine_strength, spring_average;
    int spring[4];
    float extension[4];
} sr_car_tuning;

/* CAR_PARAMS typed text from a decoded GAME/CARS.DTR. No file access, global
 * state or original executable. Returns 1..20 rows, or zero without writing. */
int sr_car_specs_read(const char *text, size_t size, sr_car_spec out[SR_CAR_SPECS]);
/* Player setup only. Track is zero based; preferred_gearing is TRACK_DATA's
 * three tyre entries. digital_steering=0 selects the axis scaling, 1 the keys.
 * Neither the base parameters nor the requested setup are changed. */
int sr_car_tune(sr_car_tuning *out, const sr_car_spec *base,
                   const sr_car_setup *setup, int track,
                   const int preferred_gearing[3], int digital_steering);
/* Original uncontrolled-car branch of 0x14388; mode bit 1 means Arcade. */
int sr_car_tune_ai(sr_car_tuning *,const sr_car_spec *,const sr_car_setup *,int track,const int preferred_gearing[3],unsigned mode);

typedef struct {
    float rpm, shift_time, wheel_speed;
    float accelerator, front_brake, rear_brake;
    int gear;                       /* 0 neutral, 1..spec.gears */
} sr_powertrain;

typedef struct {
    float speed, slip_angle, wheel_grip, damage, throttle_gate;
    int speed_penalty;               /* original car flag 0x10 */
    float cpu_handicap;              /* car +0x48 when its controller is null */
} sr_engine_feedback;

typedef struct {
    float accelerator, brake;         /* normalized 0..1 */
    int gear_up, gear_down;           /* active controls, not host key codes */
} sr_car_input;

/* Physics and input stages are separate because Rally samples the pedals AFTER
 * the engine update. The race host owns ordering, time and state. step is the
 * physics interval; raw_step is the unsplit frame interval used by the gearbox.
 * Invalid arguments return zero and leave state unchanged. No audio is emitted. */
int sr_engine_step(sr_powertrain *state, const sr_car_tuning *tuning,
                      const sr_engine_feedback *feedback,
                      const sr_car_input *input, float step, float raw_step,
                      int race_started);
int sr_car_pedals(sr_powertrain *state, const sr_car_tuning *tuning,
                     const sr_car_input *input);

enum { SR_STEER_AXIS=0, SR_STEER_KEYS=1, SR_STEER_BUTTONS=2 };
typedef struct { float requested, angle; } sr_steering;
typedef struct {
    float direction;                  /* combined control value, -1..1 */
    float travel;                     /* axis full travel; Rally default .8 */
    float easing;                     /* selected row of the race's easing table */
    int kind, crashed;
} sr_steering_input;
/* Player steering stage after road tracking. The host supplies the original
 * easing-table coefficient for this frame. Crash suppression also releases
 * the accelerator and applies the rear brake, as in Rally's player routine. */
int sr_steering_step(sr_steering *steering, sr_powertrain *pedals,
                        const sr_car_tuning *tuning,
                        const sr_engine_feedback *feedback,
                        const sr_steering_input *input);
typedef struct { float x, height, y; } sr_wheel_position;
typedef struct { int found, height, kind, normal[3]; } sr_ground_sample;
typedef struct { int touching, height, kind; float normal[3]; } sr_wheel_contact;
/* Resolve four supplied terrain queries as Rally 0x21d2c does. Missing queries
 * retain their previous kind/normal; inferred contacts change only height and
 * touching. Returns zero transactionally for invalid/degenerate geometry.
 * Querying the scene and applying suspension forces belong to later stages. */
int sr_wheel_contacts(sr_wheel_contact state[4],
                         const sr_wheel_position positions[4],
                         const sr_ground_sample ground[4]);
typedef struct {
    float vertical_speed, length, rest, travel, corner_height;
    int height, bump, touching;
} sr_spring;
typedef struct {
    sr_spring wheel[4];
    int body_height, mean_length, mean_ground;
    float grounded;
} sr_suspension;
typedef struct {
    float step, speed, top_speed, softness, slip;
    float easing[200];
    int rough_phase[4], rough_mask[4], previous_contact[4], skid_height[4];
    int spring_rate[4], suppress_upward;
} sr_suspension_input;
int sr_suspension_step(sr_suspension *state,
                          const sr_wheel_contact contact[4],
                          const sr_suspension_input *input);
/* One tyre's native force/integration stage; coordinates are game x/up/z. */
typedef struct { float position[3];int skid;float error;} sr_tyre_state;
typedef struct {
 float step,angle,velocity[3],normal[3],position[3],previous[3];
 float wheel_speed,heading,front_brake,rear_brake,accelerator,side_slip,damage;
 float wheel_grip,surface_grip,grip,drive_share,rpm,max_rpm,grounded,reverse_easing;
 int wheel,gear,automatic;
} sr_tyre_input;
int sr_tyre_step(sr_tyre_state *out,const sr_tyre_input *in);
/* Native private recordings retain the arithmetic used to create them. */
typedef enum { SR_PHYSICS_DOS, SR_PHYSICS_OSR_5_7, SR_PHYSICS_OSR_8_9, SR_PHYSICS_OSR_10, SR_PHYSICS_OSR_11, SR_PHYSICS_OSR_12 } sr_physics;
static inline int sr_physics_before_v10(sr_physics physics)
{
    return physics==SR_PHYSICS_OSR_5_7 || physics==SR_PHYSICS_OSR_8_9;
}
/* Route tracking and overlap separation kept fewer x87 intermediates. */
static inline int sr_physics_before_v12(sr_physics physics)
{
    return physics!=SR_PHYSICS_DOS && physics!=SR_PHYSICS_OSR_12;
}
/* The tyre's coasting decay rounded its factor to single precision. */
static inline int sr_physics_before_v13(sr_physics physics)
{
    return physics!=SR_PHYSICS_DOS;
}
int sr_tyre_step_versioned(sr_tyre_state *out,const sr_tyre_input *in,sr_physics physics);
typedef struct {
 int position[3],previous_position[3],width,length;
 float angle[3],previous_heading;
 float corner[4][3],previous_corner[4][3],velocity[4][3],previous_velocity[4][3];
 int wheel_height[4],ground_height[4];
 float speed,direction,slope,turn_rate,slip,correction_time,ground_roll,ground_pitch;
} sr_body;
int sr_body_corners(sr_body *body);
int sr_body_angles(sr_body *body,float angle_easing);
int sr_body_angles_versioned(sr_body *body,float angle_easing,int legacy_math);
int sr_body_motion(sr_body *body,float step);
int sr_body_motion_physics(sr_body *body,float step,sr_physics physics);
int sr_body_motion_versioned(sr_body *body,float step,int legacy_math);
typedef struct { int outside,valid,x,y;float angle; } sr_wall_sample;
typedef struct {int emitted;float point[3],velocity[3],impulse;} sr_wall_effect;
typedef struct {
    int touching,move_x,move_y,wheel,spin,damage_side;
    float angle,spin_target,impact,damage_share;
    float vertical_speed[4];sr_wall_effect effect;
    int wheel_move_x[4],wheel_move_z[4];
    float wheel_angle[4];
} sr_wall_state;
typedef struct {
    float speed,top_speed,slip,requested_steer,max_steer,road_heading,right_way;
    int ai_driver; /* no controls attached: DOS car word 0xb4 is zero */
} sr_wall_input;
int sr_wall_step_versioned(sr_wall_state *state,sr_body *body,const sr_wall_sample walls[4],
                              const sr_wall_input *input,sr_physics physics);
int sr_wall_step(sr_wall_state *state,sr_body *body,
                    const sr_wall_sample walls[4],const sr_wall_input *input);
typedef struct {
    float engine,wheel[4],body[4];
    int spring_rate[4];unsigned look;
} sr_damage;
int sr_damage_apply(sr_damage *state,int side,int wheel,float share,
                        float impact,float multiplier);
int sr_decimal_read(const char *text,size_t size,float *value);
#ifdef __cplusplus
}
#endif
#endif
