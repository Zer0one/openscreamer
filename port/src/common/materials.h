/* materials.h - MAPn.MLB, the materials and their textures, and the palettes: see materials.c */
#ifndef OPENSCREAMER_MATERIALS_H
#define OPENSCREAMER_MATERIALS_H

#include <stdint.h>
#include "common/mesh.h"

/* ------------------------------------------------------- palette, materials */

/*
 * MAPn.MLB -- THE MATERIALS.  Read out of the game's polygon routines, which
 * leaves nothing to tune:
 *
 *   material record, 16 bytes, at the byte offset a face stores (face + 4):
 *     +0x00  ROUTINE SELECTOR -- not a size.  The renderer does
 *                call [record[0] + 0x722e0 + n]
 *            into a table of polygon fillers (it sits at 0x822e0 in the flat
 *            image).  16 = opaque texture, 64 = texture with palette index 0
 *            transparent, 224 = see-through (blended with what is behind it
 *            through a lookup table), 128 = no texture (table separators).
 *     +0x04  offset of the TEXTURE RECORD
 *     +0x08  U EXTENT   } the size, in texels, of this material's rectangle.
 *     +0x0C  V EXTENT   } A vertex's raw (u, v) is a 0..255 fraction of it:
 *                           texel_u = raw_u * U_EXTENT / 256
 *                           texel_v = raw_v * V_EXTENT / 256
 *
 *   texture record:
 *     +0x00  number of FRAMES
 *     +0x04  (unused here; looks like the texture's average colour)
 *     +0x08  data offset of frame 0, then of the further frames
 *
 *   WHICH FRAME (0x8ab47, 0xd5980):  frame = frames * phase >> 14, where phase
 *   is the drawn object's record +0x20 >> 2 -- or, when that is -1 as it is for
 *   every track piece, the low 14 bits of the ANIMATION CLOCK.  The clock
 *   (0x1fcc4) is a number that runs 0..65535 and round again every 3.33 s
 *   (it gains 0.3 a second and wraps at 1), so a track texture plays through
 *   four times in that: once every 0.83 s.  That is the START banner blowing
 *   in the wind (15 frames), track 1's giant TV screen (10) and its turning
 *   "Skulls" sign (20), and so on -- four to nine textures a track.
 *   A CAR's textures have 8 frames and its own phase picks one: frames 0-3 are
 *   the first paint job and 4-7 the second (CARS_DATA `animation` x8000 >> 2
 *   = 0x2000 -> frame 4).  Within a paint job (0x173a9): + 2 while NOT
 *   braking (the brake lights' other picture), + 1 at or under 4000 units/s
 *   (the wheel's still picture; the other is its blur).
 *   These were once taken for detail levels chosen by distance.  They are not.
 *
 *   pixels: 8-bit palette indices in a page that is ALWAYS 256 BYTES PER ROW,
 *   whatever the rectangle's width --
 *           pixel = data[texel_v * 256 + texel_u]
 *   which is the engine's `mov bh, v / mov bl, u / mov al, [ebx + data]`.
 *
 * So the road surface (extent 254x254) is a full 256x256 picture, a guardrail
 * is 254x32, the crowd 120x45, a lane line 12x200.  The two extent fields
 * were once taken for a pair of palette colours, and every texture for a
 * 256x16 strip; both readings are dead.
 */
#define MAT_FRAMES 128  /* the menu's letter cubes have 76; Screamer 2's cars 128, picked by the car's flags */
typedef struct {
    int type;               /* routine selector: 16, 64, 224, ... */
    int su, sv;             /* rectangle size in texels */
    int levels;             /* number of frames */
    int highcolor;
    uint16_t palette[256],bank_key;
    float texture_quality;
    const uint8_t *page;    /* frame 0, 256 bytes per row; NULL = untextured */
    long avail;             /* bytes readable from `page` */
    const uint8_t *frame[MAT_FRAMES];
    long frame_avail[MAT_FRAMES];
} material;
#define MAT_MAX 4096

extern material g_mat[MAT_MAX];
extern float g_obj_zbias;
extern int g_obj_over;
extern float g_obj_ground_vy;
extern float g_obj_eye_h;
extern float g_eye_h;
extern int g_wheel_bias;
extern int g_flat_colour;
extern int g_env_phase;
extern int g_env_mat;
extern int g_tex_phase;
extern int g_anim_clock;
extern float g_anim_time;
extern int g_nmat;
extern uint8_t *g_mlb;
extern uint64_t g_rally_menu_bank_revision;

int material_blends(int type);
int reflection_profile(void);
int32_t rd32(const uint8_t *p);
void mlb_load(const char *path);
void     mlb_none(void);
void     mlb_keep(int count);
int mlb_add(const char *path);
void mesh_rebase(mesh *m, int base);
int mlb_read(const char *path, int base, uint8_t **storage);
void pal_load(const char *path);

struct os_state;
void materials_state_list(struct os_state *io);   /* the materials' part of a game's state (engine/state.h) */

#endif
