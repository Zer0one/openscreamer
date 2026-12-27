#ifndef OS_RENDER_3DFX_H
#define OS_RENDER_3DFX_H
#include <stddef.h>
#include <stdint.h>
#include "common/glide/gpu_backend.h"

/* Native scene-to-Glide boundary. The caller owns simulation, assets, timing,
 * window and presentation. Input is copied before return; output is BGRA8.
 * A failed call never falls back to the software polygon renderer. */
typedef struct os_3dfx os_3dfx;
typedef struct { float x, y, reciprocal_z, u, v; } os_3dfx_vertex;
typedef struct {
    /* Pixel/palette storage is immutable until renderer close. Increment
     * revision when updating an existing storage address. */
    uint64_t revision;
    const uint8_t *indices;
    size_t bytes;
    const uint16_t *palette; /* 256 RGB565 entries; NULL: no texture */
    unsigned width, height, type; /* original filler: 16, 64, 128, 160, 224, 256, 288 */
    uint32_t flat_rgb;
    unsigned surface_owner; /* frame-local 1..255: preserve material order within one object */
    float depth_bias; /* native scene reciprocal-depth multiplier, zero means 1 */
    const uint32_t *blend_to; /* type 288: 80 channel-table row colours */
    const float *blend_amount;
    unsigned extent_u,extent_v; /* source rectangle, for original texture conversion */
    uint16_t bank_key; /* S2 opaque texture inherits this RGB565 word from the material bank */
    float texture_quality; /* zero uses full source size */
} os_3dfx_material;
enum {OS_3DFX_PROFILE_GENERIC,OS_3DFX_PROFILE_RALLY,OS_3DFX_PROFILE_S2};
int os_3dfx_available(void);
os_3dfx *os_3dfx_open_backend(int backend,unsigned width,unsigned height,char *error,size_t capacity);
os_3dfx *os_3dfx_open(unsigned width, unsigned height, char *error, size_t capacity);
void os_3dfx_close(os_3dfx *renderer);
/* Native scene visibility, independent of the S2 patch's painter mode.
 * Set between frames; disabled by default. */
int os_3dfx_scene_depth(os_3dfx *renderer,int enabled);
/* Native reconstruction of the supplied variant's texture/material pipeline.
 * Select between frames; context-local, with no frontend/game globals. */
int os_3dfx_profile(os_3dfx *renderer,int profile);
int os_3dfx_begin(os_3dfx *renderer, const uint32_t *background, size_t bytes);
/* Original Rally backdrop rectangles, expressed in the current physical viewport. */
typedef struct {
    float left,right,top,horizon,bottom,u_left,u_right,v_top,v_bottom;
    int origin_x,origin_y; /* physical origin of the temporary rendering surface */
} os_3dfx_backdrop;
int os_3dfx_rally_backdrop(os_3dfx *,const os_3dfx_backdrop *,const uint8_t *bck,uint16_t ground);
int os_3dfx_draw(os_3dfx *renderer, const os_3dfx_material *material,
                 const os_3dfx_vertex vertices[3], float fog_near, float fog_far, uint32_t fog_color);
/* Paint the three opaque dial lines onto black in an isolated tile. */
int os_3dfx_rally_needle(os_3dfx *renderer,const int points[4][2],uint32_t *pixels,size_t bytes);
int os_3dfx_rally_menu_shade(os_3dfx *renderer);
int os_3dfx_rally_menu_clear_white(os_3dfx *renderer);
int os_3dfx_rally_menu_fade(os_3dfx *renderer,int white,unsigned level);
int os_3dfx_end(os_3dfx *renderer, uint32_t *output, size_t bytes);
void os_3dfx_rally_fog_target(os_3dfx *renderer,uint32_t colour);
/* The card's fog registers, which stay from one picture to the next (the table is made of the
 * distance and of the colour that was in force then).  All zeros: as a card just opened. */
typedef struct { int32_t profile, distance, coloured, table_coloured; float near; } os_3dfx_fog;
void os_3dfx_fog_get(const os_3dfx *renderer,os_3dfx_fog *fog);
int os_3dfx_fog_set(os_3dfx *renderer,const os_3dfx_fog *fog);
#endif
