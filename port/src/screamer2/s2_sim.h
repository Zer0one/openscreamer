/*
 * SCREAMER 2: between the game's routines (s2_routines.h, s2_sim.c) and the rest of the port.
 */
#ifndef OS_S2_PORT_H
#define OS_S2_PORT_H

#include "engine/flow.h"
#include "common/rumble.h"
#include "common/scene.h"
#include <stddef.h>
#include <stdint.h>
void s2_menu_picture565(int x, int y, int w, int h, const uint8_t *px, const uint8_t *palette);
void s2_menu_high_fade(float f, int r, int g, int b);


/* ---- the routines' side (s2_sim.c) */
int  s2_reset(void);                         /* an empty block */
int  s2_available(void);                     /* the game's routines are in this build */
void s2_gen_strings(void);                   /* (the reference build's names, made by tools/s2c.py; else nothing) */
int  s2_dtr(const char *file, const char *section, uint32_t dest, int stride, int row);

/* a race: the track 1-7, its condition 0-2, the cars' teams 0-3 and models 0-4; car 0 is
   the player's.  0 if the game's files will not have it. */
extern int s2_level;                         /* 0 pro, 1 normal, 2 rookie; before s2_race_start */
int  s2_race_start(int track, int condition, int ncars, const int *team, const int *model);
void s2_sound_start(int track);            /* the samples of a race read and the mixer started: before s2_race_start */
void s2_controls(int accelerate, int brake, int left, int right, int gear_up, int gear_down);
/* the player's controls as controls.c has them: accelerate and brake 0..1, the steering -1 full right
   .. 1 full left (a stick's through the game's own curve when a controller is there) */
void s2_controls_pad(float throttle, float brake, float steer, int gear_up, int gear_down);
void s2_go(void);                            /* the start: before it the cars are held */
void s2_frame(float step);
void s2_frame_times(float raw);              /* a test: the next frames' unsmoothed time (0x133354) */
float s2_frame_raw(void);                   /* ... the last frame's, a replay's as written down with it */
float s2_anim_phase(void);                   /* the animations' clock (0x133358), 0 to 1 */
void s2_clock_set(float clock);              /* a test: the race's clock */                   /* one frame of the game's race routine, `step` seconds */
typedef struct {
    int   x, height, y;                      /* car +0x4d8.. : the game's world */
    float angle[3];                          /* car +0x4e4, +0x4e8 (the heading), +0x4ec */
    float speed, steer, rpm;
    int   gear;
    /* what 0x16878 hands the engine for the picture: the front wheels' turn (+0x13c, eased),
       the body's own nose-up and lean on its springs (+0xc18, +0xc20) and lift (+0x4f4),
       each wheel's turning (wheel +0x10) and how far its spring is pushed in (wheel +0x48) */
    float steer_shown, body_pitch, body_roll, wheel_spin[4];
    float wheel_at[4][3];                    /* where its axle is on the car (wheel +0x38, +0x3c, +0x40) */
    int   body_lift, wheel_in[4];
    /* which blocks of the car's model those are (0x2f519 finds them by name, 0x4bc03): the
       body's four (fauto, rauto, a third, MV_mauto: car +0x1f8 +0x200 +0x208 +0xbf4) and each
       wheel's two -- the first turns with the wheel, both steer (wheel +0x50, +0x58) */
    int   body_block[4], wheel_block[4][2];
    /* for the shadow (0x1f4a8): the ground's height under the car (+0x4f8) and its slope
       along and across the car (+0xc0c, +0xc14) */
    int   ground; float ground_pitch, ground_roll;
    int   wheel_down[4], wheel_ground[4], wheel_kind[4];   /* wheel +0x08 on the ground, +0x44 its height, +0x5C the road kind */
    int   shown;                             /* the car is in the picture (0x2c132 takes time attack's ghost out) */
    /* the car object's flags (its record +0x20, 0x16878): 0x200 braking, 0x400 / 0x8000 the
       wheels turning fast, 0x800 0x1000 0x2000 0x4000 a side knocked hard (0x19aaa, car +0xb8);
       the engine draws each texture's picture number flags >> 9 of its 128 (frames x phase >> 14,
       phase = flags >> 2) -- the brake lights, the wheels' blur, the dents */
    int   look;
    int   env;      /* which picture of the reflections' map (0x1f1ef, car +0xc80 -> the object's +0x3c) */
} s2_car_state;
void s2_car(int i, s2_car_state *c);
float s2_env_rate(void);
void  s2_replay_from_file(void);   /* a test: the kept replay read back from its file */    /* how fast the reflections slide, texture steps a unit moved (0xb04a8) */
/* the player's view: 2, 6 from the car; 4 close behind; 3 far behind (the one a race starts in) */
void s2_view_next(void);                     /* the port's one key for the views: the one after that shown, in the keys' order */
void s2_view(int view);                      /* (not taken once the game has locked the view: the race over) */
typedef struct {
    int   x, height, y;                      /* the camera's place, camera +0x48 */
    float angle[3];                          /* +0x54 down / up, +0x58 the heading (as a car's), +0x5c the lean */
    int   view;
    int   shot;                              /* view 1: which trackside camera (+0x24) -- a change is a cut */
    int   rows;                              /* +0x1c: the rows the scene is drawn in (200; view 6: the dashboard's first number / 2, 0x13cbd) */
    int   fade_near, fade_far;               /* the night's / fog's distances for this view (0x11373c, 0x113738, made positive) */
} s2_camera_state;
void s2_camera(s2_camera_state *c);
void s2_mirror_set(int on);               /* the mirror on or off (0x11f0c4) */
int  s2_mirror(s2_camera_state *c);        /* the mirror's camera after the last frame, or 0 when there is none to draw */
extern int s2_laps;                          /* how many laps a race is (0x130d48); before s2_race_start */
/* what the game's race screen (0x45882, 0x46b76, 0x456fb) shows of the player's car */
typedef struct {
    int   ncars, position, lap, laps, gear, finished, wrong_way, human_view;
    float clock;                             /* the race's, 0x13335c: the cars are let go at 3 */
    float this_lap, total;                   /* car +0xc3c, +0xc38 */
    const char *best_lap, *best_total;       /* 0x132fa4, 0x132fb0: as the game writes them */
    const char *message; float *message_left;        /* 0x132f98 ("+00:01:23" at a checkpoint) while 0x133078 > 0 */
    float *best_lap_left;                    /* 0x13307c: BEST LAP! blinks while it is > 0 */
    float speed, revs;                       /* car +0x500, car +0xc78 / car +0x60 */
    int   view;                              /* the camera's view (2 6 4 3 from the car, 1 trackside) */
    int   leader;                            /* the car that is first, if it is not the player's (and the mode marks it: 0x4962c), or -1 */
    int   bend;                              /* the bend's arrow to show now (a sprite), or -1 (0x454fc) */
    int   dash; const void *dash_rec;        /* the player's dashboard (0x124574) and its record of CRUSC.DTR's table, 0x58 bytes */
    float lap_best;                          /* the car's best lap of this race (+0xc40) */
    unsigned mode;                           /* the kind of game (0x130d10) */
    int   ghost;                             /* time attack: the ghost is shown (0x11f0a4) */
    const char *split_now, *split_best;      /* a free run: five texts of 11 bytes each -- this lap's times at A..E, and against the best lap's */
    int   team[4]; float ahead[4];           /* every car: its team, and how far the player is ahead of it / 200000, -1 .. 1 */
    int   car[4];                            /* ... and which car it is (its record's first word) */
    float *wrong_time;                       /* two players: seconds this car has gone the wrong way (car +0x20c), the screen's to count */
    int   place_text;                        /* two players: the car's place, for the end's "1ST POSITION" */
} s2_hud_state;
void s2_hud(s2_hud_state *h);
/* TWO PLAYERS ON ONE MACHINE (the mode's 0x40: the first two cars, no others) */
int  s2_feel_read(int player, rumble_feel *f);   /* what a player's car goes through (0, 1: two players), for the rumble; 1 once it has finished */
int  s2_two_players(void);                   /* this race is one */
void s2_hud_of(int player, s2_hud_state *h); /* what the race screen shows in a player's half (0x457d6's loop, 0x46aca, 0x4707c) */
void s2_view_of(int player, int view);       /* a player's view key (0x132b4) */
int  s2_camera_of(int player, s2_camera_state *c);   /* a player's camera; returns the car it follows */
void s2_controls_player(int player, float throttle, float brake, float steer, int gear_up, int gear_down);
void s2_robot_second(int on);                /* a test: the game's driver for the second player's car */
void s2_put(int i, int x, int y, float heading);
void s2_throw(int i, int height, float speed, float step);
void s2_dump(const char *path);
void s2_robot(int on);
typedef struct { int kind, car, x, height, y, phase, carried; } s2_puff;     /* (carried: x, height, y are from the car's place) */
int  s2_puffs(s2_puff *out, int max);
typedef struct { int id, kind; float x, height, y, angle[3]; } s2_spark;          /* (id: which of the game's sixty records) */
int  s2_sparks(s2_spark *out, int max);
typedef struct { int id; const char *name; float x, height, y, angle[3]; int flying; } s2_obstacle;
int  s2_obstacles(s2_obstacle *out, int max);
typedef struct { int id; const char *name; float x, height, y, heading, climb; int faces_screen; } s2_anim;
int  s2_anims(s2_anim *out, int max);     /* the track's animations that are to be seen now (birds ...) */
int  s2_laps_done(int i);
int  s2_touched(void);
void s2_state(void);
void s2_peek(int i, uint32_t from, int n);

/* ---- the port's side (main.c): the track */
/* what is under (x, y): 1 and its height, the surface's normal (x, up, y; any length) and
   the piece's road kind (its record's last word), or 0 */
int  s2_world_ground(int only_whether, int x, int y, int *height, int normal[3], int *kind);   /* (only_whether: 0x28ce6's argument 1 -- is there ground at all; nothing else is given) */
/* the road-centre point (walls = 0: angle, x, y) or the wall segment (1: angle, middle x, y,
   and its two ends) nearest (x, y), as the track's file has it; 0 if there is none near */
int  s2_world_nearest(int walls, int x, int y, float rec[7]);

/* the kind of game (the mode word): 1 arcade, 2 championship, 4 time attack, 8 free run */
extern int s2_mode, s2_ghost_on;
void s2_race_music(void);              /* the attract race's CD song, as its first picture comes */
void s2_view_keep(void);              /* a race is left: its view is the next one's */
void s2_race_again_mark(void);         /* RACE AGAIN or a replay was taken: the next race made ready is this one again */
void s2_attract_step(void);            /* a frame of the attract race (mode 0x80) */
int  s2_player_done(void);             /* the player's car has done its laps */
void s2_sound_end(float step);         /* the effects under the choices of a race's end */
void s2_sound_pause(float dt, int on); /* the effects under the race's pause screen */
int  s2_volume(int which);             /* the race record's CD (0) / effects (1) volume, 0..0x7fff */
void s2_volume_set(int which, int v);
int  s2_attack_plan(int track, int *team, int *model);   /* before the cars are loaded: time attack's ghost, its car into team[1], model[1] */
void s2_race_leave(void);                                /* as the race is left: the ghost kept, if it is to be */
int  s2_replay_offered(void);                             /* the end's screen has REPLAY (an arcade or league race, written down) */
void s2_replay_take(int on);                             /* REPLAY taken (1): the next start of this race is its replay */
int s2_replay_asked(void);                                     /* the race that begins is a replay */
int  s2_replaying(void);                                 /* this race is a replay (the mode's 0x100) */
void s2_replay_stop(void);                               /* ESC in a replay: its end */
void s2_replay_next_car(void);                           /* F11 in a replay: the cameras follow the next car */
void s2_replay_keep(void);                               /* the race's frames kept for REPLAY (done as the end's screen comes up) */
int  s2_replay_band(int *team, int *view);               /* a replay's band under the picture: shown, the followed car's team, the view */
/* the championship: a league's seven numbers (races, tracks opened, fifth car, league opened, the others' level, two for the
   weather), the order of the tracks, a race's weather and the seed it leaves, the cars by their places */
extern const int s2_league[4][7], s2_track_order[7];
extern unsigned s2_race_seed;
int  s2_champ_weather(int league, int race, int *left, unsigned number);
typedef struct { int car, team, model, done; float time; } s2_result;
int  s2_results(s2_result *r);
extern char s2_name[4];                                  /* the player's three letters */
int  s2_records_enter(void);                             /* the end's screen comes up: the race into the best times; the player's row or -1 */
const void *s2_records_list(void);                       /* the list to show: 15 float times, +0x3c 15 names of 4 bytes, +0xb4 15 teams, +0xf0 15 models */
void s2_splits_forget(void);                             /* the menu was gone back to: a free run has no best lap any more */
int  s2_player(void);                                    /* which car is the player's */

/* SCREAMER 2'S OWN MENU: the game's routines (s2_sim.c) and the port's screen (main.c) */
typedef struct { char cont[16], name[16], lib[32]; int x, y, z, a[3], frame;
    rally_reflection_motion slide;   /* the reflections' slide as its record holds it (+0x24 ..) */
    const int32_t (*block)[8]; int nblock;   /* Screamer 2: its blocks' records, 0x20 bytes each: a car's wheels turn there (0x11d6f) */
} s2_menu_item;   /* an object of the engine's list (lib: its materials) */
typedef struct { int x, y, z, a[3]; } s2_menu_cam;                                      /* its camera record */
int  s2_menu_detail(void);                               /* LEVEL OF DETAIL of a race from the menu, 0..2; -1 when not from there */
void s2_menu_detail_set(int detail);
int  s2_menu_run(void);                                  /* the game's own menu made ready (1), for its loop 0x38540 by steps: */
os_step_next s2_menu_own_step(void);                    /* ... on to its next picture, or to its end (engine/flow.h) */
void s2_menu_base(const uint8_t *six);
void s2_menu_palette(const uint8_t *six);
int  s2_screen_hi(void);                                  /* Screamer 2 at 640 x 400: STARTH's constants (docs/NOTES2.md S2-9) */
void s2_menu_fonts(void);
void s2_menu_picture(int x, int y, int w, int h, const uint8_t *px);
int  s2_menu_text(int x, int y, const char *str, int font, int colour, int space);
int  s2_menu_text_wide(const char *str, int font, int space);
void s2_menu_sprite(int x, int y, int n);
void s2_menu_dark(int x, int y, int w, int h);
void s2_menu_clear(uint8_t idx, int row, int rows);
void s2_menu_materials(const char *cont, const char *name, int flags);
void s2_menu_clip(int text, int x0, int y0, int x1, int y1);
void s2_menu_blend(const int smoke[3], const int dust[3]);       /* 0x504f2 */
void controls_held(int player, int sw[6]);                   /* controls.c: his six controls as held, keys and controller */
void controls_players(int n);                                /* ... how many players are read */
void controls_menu_mode(int on);                             /* ... the controller's buttons the menus' (1) or the car's (0) */
int  controls_pad(int player, int sw[6]);                   /* controls.c: a player's game controller as the six controls */    /* 0x50d6c (sprites) / 0x50fb9 (text) */
void s2_menu_materials_go(const char *cont, const char *name);   /* 0x50165: a library let go */
void s2_menu_materials_all_go(void);                             /* 0x50247: all of them */
void s2_menu_draw(s2_menu_item *it, int n, const s2_menu_cam *cm, int room);
void s2_menu_draw_view(s2_menu_item *it, int n, const s2_menu_cam *cm, int room, int row, int rows, int eye);
void s2_menu_anim_clock(int clock16);                            /* the animations' clock, 0 .. 65535 (0x1347a0) */
void s2_menu_scene_load(const char *cont, const char *name);
void s2_menu_scene_free(void);
int  s2_menu_show_first(void);
int  s2_menu_show_second(void);
int  s2_menu_again_first(void);          /* the last picture once more, while a network game waits */
int  s2_menu_again_second(void);
int  s2_race_linked(void);               /* a network game's race: how many play, 0 none */
int  s2_race_meet(int tag, int retries, float raw);     /* ... before a frame of it, which is to take so long; 0: the others are waited for */
int  s2_race_rules(void);                /* ... after it; 1: it is to be left */
int  s2_race_board_open(void);           /* the end's screen can be left */
const char *s2_entry_name(int car);
void s2_link_robot(float gas, float *throttle, float *brake, float *steer);   /* a test */
int  s2_menu_again_escape(void);         /* ESC pressed since the waiting began */
extern int g_s2m_frames;
void s2_menu_race_go(int track);
void s2_cd_volume(void);                                 /* the disc as loud as the race's record says */
void s2_race_results_keep(void);                         /* a race from the game's menu: what it leaves for the menu */
const uint8_t *s2_menu_keys(void);
float s2_menu_elapsed(void);
int  s2_menu_hundredths(void);

/* ---- the state (engine/state.h): see the end of s2_sim.c */
struct os_state;
void s2_block_state_list(struct os_state *io);       /* the game's block, and the menu's kept over a race */
void s2_sim_state_list(struct os_state *io);         /* the routines' variables beside it */
void s2_kept_state_list(struct os_state *io);        /* what outlives the parts ... */
void s2_kept_begin_state_list(struct os_state *io);  /* ... and of it what a part is begun with */
void *s2_slot_state(struct os_state *io, int id, size_t size);   /* a record of an os_slot, there or not */
void s2_menu_state_list(struct os_state *io);                  /* the game's own menu: its routines by steps, its answers' variables */
void s2_menu_sounds_state_list(struct os_state *io);           /* ... the sounds it has read, by their table's name */
void s2_name_state(struct os_state *io, const char **name);      /* a name s2_obstacles or s2_anims gave out */

#endif
