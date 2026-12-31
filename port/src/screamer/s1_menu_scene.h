/* s1_menu_scene.h - the three-dimensional room of Screamer's menu, its letters made of cubes: see s1_menu_scene.c */
#ifndef OPENSCREAMER_S1_MENU_SCENE_H
#define OPENSCREAMER_S1_MENU_SCENE_H

#include <stdint.h>
#include "common/mesh.h"
#include "common/scene.h"
#include "common/view.h"
#include "screamer/s1_menu.h"
#include "screamer/s1_sim_drive.h"

/*
 * THE MENU'S 3D SCENE (build/decomp/menu_scene.c).
 *
 * The original's menu is one 3D scene drawn over a still picture:
 *  - every letter of a menu page is a CUBE (ALETTER.3DX, 516 units; 80 of
 *    them, records of 100 bytes at 0x1db74).  The cube's texture has one
 *    frame per character (record +0x20 = 0x35e * (character - 32) + 0x226),
 *    its front face shows the frame's top half and its back the bottom half:
 *    the chosen line shows fronts, the others are turned half round;
 *  - the cars stand in a row 4000 apart, the track models 40000 apart, each
 *    turning on the spot, and the camera slides along the row;
 *  - the name screen is a ring of 26 cubes, the camera walking round it;
 *  - one camera (0x29530) eases from a start to a target by a factor that
 *    runs from 1 to 0 (0x20378, speed 0x2037c; raised to the 4th power when
 *    0x1d23c is set); screens change through a fade of the palette (0x29738).
 * Engine space here: x across (+x is screen LEFT), height up, z towards the
 * viewer; the camera looks along -z.  Port: x = x, y = z, z = height.
 */
typedef struct {
    float pitch, roll, head0, head1, p0[3], p1[3], f, speed;
    int   pow4;
    float now[3], head;
} s1_ms_cam;
typedef struct {
    int   used, line, part, code, unsel, ring, bounce;
    int next_code, flipping; float flip_time;
    float a4, head, s[3], t[3], ax, ay, p, rate, delay, top;
    float pos[3];
    int no_blank;                          /* a blank is no cube here: the columns of a table */
} s1_ms_letter;
#define S1_MS_LETTERS 256     /* the launcher's CONTROLS page has 229 */

extern s1_ms_cam g_mc;
extern s1_ms_letter g_ml[S1_MS_LETTERS];
extern mesh g_ms_cube, g_ms_car[7], g_ms_map[6];
extern int g_ms_car_ok[7], g_ms_map_ok[6], g_ms_cube_ok;
extern int g_ms_part;                   /* the part of the line that is lit with its words (0: all of it) */
extern int g_ms_style, g_ms_shown, g_ms_leaving, g_ms_ready;
extern float g_ms_wave, g_ms_logo[2], g_ms_turn_car, g_ms_turn_map;

void s1_ms_cam_go(float x, float h, float z, float head);
void s1_ms_cam_step(float dt);
void s1_ms_cam_leave(void);
void s1_ms_cam_leave_step(float dt);
camera s1_ms_cam_port(void);
scene_object s1_ms_thing(const mesh *m, const float at[3], float pitch, float head, int phase, const car_pose *pose);
void s1_ms_begin(const uint8_t *bg);
void s1_ms_load(void);
void s1_ms_load_letters(void);
void s1_ms_page_build(const s1_menu_item *items, int n, int sel, int fly);
void s1_ms_values_update(int page, const s1_menu_item *items, int n);
int s1_ms_page_step(float dt, int sel);
void s1_ms_ring_step(float dt, int letter);
void s1_ms_letters_draw(const camera *cam);
void s1_ms_logos(float dt);
void s1_ms_enter(int scr, int pick_car, int pick_track, int letter);

struct os_state;
void s1_ms_state_list(struct os_state *io);   /* the menu's room in Screamer's state (engine/state.h) */

#endif
