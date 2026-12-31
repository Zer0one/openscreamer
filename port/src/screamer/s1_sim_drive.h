/*
 * s1_sim_drive.h - the player's car: engine, gearbox, brakes, steering, skidding.
 *
 * PORTED FROM THE GAME, not invented.  The original updates the player's car
 * once a frame with about 25 small routines (the list is in s1_sim_drive.c); this file
 * carries the ones that decide how the car MOVES, with the game's own
 * constants.  Field comments give the offset inside the game's player record
 * (which lives at 0xf918 in the data segment), so the two can be compared.
 *
 * Units are the game's: distance in world units, speed in units per second,
 * angles in radians.  The speedometer is  km/h = speed * 340 / 21000  (the
 * car table's own comment gives 340 km/h for a max speed of 21000).
 */
#ifndef OPENSCREAMER_S1_SIM_DRIVE_H
#define OPENSCREAMER_S1_SIM_DRIVE_H

/* one row of CARS_DATA in GEN.DAT's CARS.DTR -- the game copies it verbatim
   into the player record at +0x470 */
typedef struct {
    char  name[12];       /* "AUTO00" */
    int   livery;         /* 0 or 0x8000: the second paint job */
    float maxspd;         /* +0x480 */
    float maxrpm;         /* +0x484 */
    float grip;           /* +0x488 */
    float accel;          /* +0x48c */
    int   automatic;      /* +0x490  1 = the game shifts for you */
    int   nshift;         /* +0x494  number of gears */
    float ratio[7];       /* +0x498.. gear 1..nshift (index 0 unused) */
} s1_car_spec;

typedef struct {
    float throttle;       /* 0..1 */
    float brake;          /* 0 or 1 (a key) */
    float steer;          /* -1 = full right .. +1 = full left */
    int   shift;          /* +1 / -1 on the frame a gear key goes down */
} s1_drive_input;

typedef struct {
    s1_car_spec spec;

    /* where it is: x, y on the ground, z up (the port's axes) */
    float x, y, z;
    float yaw;            /* +0x4cc  heading; forward = (sin yaw, -cos yaw) */
    float pitch, roll;    /* +0x4c8, +0x4d0 -- set by the caller from the ground */

    float speed;          /* +0x50c */
    float speed_was;      /* +0x588  at the beginning of the step: what the springs feel is the change since */
    int   lamps;          /* +0x7b4  the paint's picture: 0x4000 = not braking, 0x2000 = at or under 4000 units/s */
    int   shake;          /* +0x4bc  the view from inside is shaken while the wheels spin off the line */
    float rpm;            /* +0x7a8 */
    int   gear;           /* +0x7ac  0 = neutral */
    int   launch;         /* states 5 and 6 at +0x148: 1 = wheels spinning off the line (2 inside the step that ends it) */
    int   crashed;        /* state 1 or 2 at +0x148: thrown up by a wall, or about to be: set by the caller */
    int   time_out;       /* the clock has run out (flag 0x40 at 0x18e19): set by the caller */
    int   waiting;        /* the lights are not green yet (flag 1 at 0x18e18 clear): set by the caller */

    /* how this step's controls are made (controls.h): bit 1 = the steering is a
       stick's, bit 2 = the brake is a trigger's.  The caller sets it before
       s1_drive_step(); it is not in s1_drive_input because that is what replay
       files are made of. */
    int   analog;
    float throttle;       /* +0x144 */
    float brake;          /* +0x114 */
    float steer;          /* +0x108  front-wheel angle */
    float steer_max;      /* +0x10c */
    float turn;           /* +0x2f4  heading change this step */
    float radius;         /* +0x2f8  turning radius, 0 = straight */
    float arc_x, arc_y;   /* +0x1c, +0x24  where turning takes the car next step */
    int   corner_out[2];  /* +0x6c, +0xc4  the front-left / front-right corner was off the track: set by the caller */

    float lock;           /* +0x110  wheels locked / sliding straight on */
    float slip;           /* +0x4f0  how far past the grip limit */
    float slide_want;     /* +0x4f4 */
    float slide;          /* +0x4fc  sideways speed while skidding */
    float pace, pace_to;  /* +0x300  how much of its way the car goes, 1 = all; what that eases to in the network
                             game, set by the caller, 0 without one (s1_race_link.c) */
    float drift;          /* +0x128  angle between the body and its heading */
    int   spin;           /* +0x170  1 = lost it */

    float yaw_rate;       /* +0x548  knocked sideways by a wall */
    float shove, shove_x, shove_y;   /* +0x54c, +0x550, +0x558 */

    float wheelbase;      /* +0x2ec  distance between the axles */
    float axle_rear;      /* +0x2b0  the rear axle behind the car's place */
    float surface;        /* +0x670  grip of the surface under the car, 1 = tarmac */
    int   rough;          /* +0x2f0  a front wheel is on rough ground (grass) */
    float slide_dx, slide_dy;   /* +0x500, +0x508  which way a slide carries the car */
    int   grass[4];       /* wheel +0x2c  this wheel is on grass (front-left, rear-left, front-right, rear-right) */

    /* derived once from the spec, as the game does when the race loads */
    float k_rpm;          /* +0x174 */
    float k_engine_brake; /* +0x178 */
    float k_brake;        /* +0x17c */
    float k_wall;         /* +0x180 */
    float grip_slide;     /* +0x184 */
    float grip_spin;      /* +0x188 */
    float grip_decel;     /* +0x18c */
    float grip_lock;      /* +0x190 */
} s1_car_state;

/* THE LENGTH OF THE RACE'S STEP: a fiftieth of a second, the shortest picture the game takes, or with
   Screamer: Physics at 30Hz a thirtieth (host/settings.h, screamer_physics), and with it the easing's
   row.  The race sets it for every step (s1_race.c); all that moves a race goes by it. */
extern float g_step;
void  s1_drive_rate(int steps);              /* 50 or 30 a second */

int   s1_cars_dtr_load(s1_car_spec *out, int max, const char *path);
/* a corner's or a wheel's place, and the push off a wall, in whole units */
void  s1_drive_corner(const s1_car_state *c, float x, float z, float angle, float at[2]);
void  s1_drive_wall_push(float from_x, float from_y, float wall_angle, float across, float push[2]);
int   s1_drive_wall_crash(const s1_car_state *c, float road_angle);
void  s1_drive_init(s1_car_state *c, const s1_car_spec *spec, float wheelbase, float axle_rear);
/* one step: the car's way, engine, pedals and wheel; after them, with the springs, the crash and the smoke in
   between (s1_race.c), what the tyres do.  s1_drive_skid and s1_drive_launch: 1 = the tyres smoke */
void  s1_drive_step(s1_car_state *c, const s1_drive_input *in);
int   s1_drive_skid(s1_car_state *c);
int   s1_drive_launch(s1_car_state *c);
void  s1_drive_spin(s1_car_state *c);
/* the car ran into something whose face lies `angle` radians off its heading */
void  s1_drive_hit_wall(s1_car_state *c, float push_x, float push_y, float side,
                     float wall_angle);
float s1_drive_kmh(const s1_car_state *c);
/* the game's per-frame smoothing factor for stiffness i (see s1_sim_drive.c) */
float s1_drive_damp(int i);
/* 0x22b60: a value eased towards another with that factor */
void  s1_drive_approach(float *v, float target, int i);
void  s1_drive_approach_turn(float *v, float target, int i);
void  s1_drive_approach_whole(int *v, int target, int i);
/* 0x2216c, 0x221dc: a place of the car's model, x to the left and z to the tail, turned as the body stands and
   tilted by the slope: how far from the car's own, across, up and along the ground, in whole units */
void  s1_drive_body_place(const s1_car_state *c, int x, int z, int at[3]);
/* 0x2216c: a point of a car's own frame (whole units) turned into the world by minus its heading, or back by its heading; cut */
void  s1_drive_turn(float out[2], float x, float z, float angle);

#endif
