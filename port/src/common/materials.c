/*
 * materials.c - MAPn.MLB, the materials and their textures, and the palettes.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/render_format.h"
#include "host/host.h"
#include "host/port.h"
#include "common/materials.h"
#include "common/mesh.h"
#include "common/picture.h"
#include "common/raster.h"
#include "common/reflection_uv.h"
#ifdef OS_NATIVE_GLIDE
#include "screamer2/s2_draw_glide.h"
#endif
#include "engine/state.h"

int material_blends(int type)
{
    return type == 208 || type == 224 || type == 256 || type == 288;
}
material g_mat[MAT_MAX];
float    g_obj_zbias = 1.0f;
int      g_obj_over;     /* the object being drawn is not hidden by the road it stands in (scene_object.over) */
float    g_obj_ground_vy;   /* ...and the height in the view of the place it stands on (its middle) */
float    g_obj_eye_h;       /* ...and the camera's height over that road (over_ground) */
float    g_eye_h = 400.0f;  /* this picture: the camera's height over the road under it */
int      g_wheel_bias = 1;     /* OS_NOWHEELBIAS=1 turns it off */
int      g_flat_colour = -1;   /* >= 0: the face being drawn is one flat palette colour */
int      g_env_phase;    /* 0..65535: which reflection picture (routine 160) */
/* SCREAMER 2: THE REFLECTIONS' MAP.  A library loaded with flag 4 (0x4feb4: the race's "env" of
   gfx\envp<track><look>1.dat, the menu's of envm<..>.dat) is the engine's 0xae4e8, and while
   there is one routine 160 (0xcc510 .. 0xcd443) takes its PIXELS from that library's first
   material -- picture (frames x the object's +0x3c) >> 16 -- and only the size of the face's own
   material (a car's: 8 x 8, a placeholder of blue squares); 0x50165 / 0x50247 let it go.
   The material number of that first material, or -1 (Screamer 1: always -1) */
int      g_env_mat = -1;

int reflection_profile(void)
{
    if (os_game() == OS_GAME_RALLY || (g_rally_paint_world && g_env_mat >= 0 && !os_renderer()))
        return os_renderer() ? OS_REFLECTION_RALLY : OS_REFLECTION_RALLY_SOFTWARE;
    if (os_game() == OS_GAME_SCREAMER2 && g_env_mat >= 0)
        return os_renderer() ? OS_REFLECTION_S2_GLIDE_MAP : OS_REFLECTION_S2_MAP;
    return OS_REFLECTION_LOCAL;
}

int      g_tex_phase;    /* Low 14 bits select the texture frame. Rally also uses bits 17 and 18 in indexed span dispatch. */
int      g_anim_clock;   /* 0..65535, once round every 3.33 s (0x21538) */
float    g_anim_time;    /* the same as 0..1 (0x18e08) */
int      g_nmat;
uint8_t *g_mlb;
uint64_t g_rally_menu_bank_revision;

int32_t rd32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                     ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}
void mlb_load(const char *path)
{
    glide_close();
    memset(g_mat, 0, sizeof g_mat);
    g_nmat = 0;
    g_env_mat = -1;
    mlb_read(path, 0, NULL);
}

/* no library: the table as a part finds it */
void mlb_none(void)
{
    glide_close();
    memset(g_mat, 0, sizeof g_mat);
    g_nmat = 0;
    g_env_mat = -1;
}

/* the libraries from material `count` on let go: their places are empty again, as the next
   library added finds them */
void mlb_keep(int count)
{
    if (count < 0 || count >= g_nmat) return;
    glide_close();
    memset(&g_mat[count], 0, (size_t)(g_nmat - count) * sizeof g_mat[0]);
    g_nmat = count;
}

/* ANOTHER material library after the ones there are (Screamer 2: each car has its own;
   the engine keeps the library's address with every object loaded while it was the
   current one, object +0xb4, 0x4b4d4).  Gives the number its first material gets --
   mesh_rebase() moves an object's faces onto it -- or -1. */
int mlb_add(const char *path)
{
    const int base = g_nmat;
    return mlb_read(path, base, NULL) ? base : -1;
}

void mesh_rebase(mesh *m, int base)
{
    for (int f = 0; f < m->nface; f++) m->material[f] += base * 16;
    if (m->detail) { mesh_rebase(m->detail,base); mesh_rebase(m->detail+1,base); }
}

int mlb_read(const char *path, int base, uint8_t **storage)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "note: no materials at %s\n", path); return 0; }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc((size_t)len);
    if (!buf || fread(buf, 1, (size_t)len, f) != (size_t)len) {
        free(buf); fclose(f);
        fprintf(stderr, "note: cannot read %s\n", path);
        return 0;
    }
    fclose(f);
    if (storage) *storage = buf;
    if (base == 0) g_mlb = buf;

    char hic_path[600];
    snprintf(hic_path, sizeof hic_path, "%s", path);
    char *dot = strrchr(hic_path, '.');
    if (dot) strcpy(dot, ".HIC");
    FILE *hf = os_highcolor() && dot ? fopen(hic_path, "rb") : NULL;
    uint8_t *hic = NULL; size_t hic_bytes = 0;
    if (hf) {
        fseek(hf, 0, SEEK_END); long n = ftell(hf); rewind(hf);
        if (n >= 8 && n <= (8 << 20)) {
            hic = malloc((size_t)n); if (hic && fread(hic, 1, (size_t)n, hf) == (size_t)n) hic_bytes = (size_t)n;
        }
        fclose(hf);
    }
    if (os_highcolor() && !hic_bytes) {
        char why[700];
        snprintf(why, sizeof why, "missing or damaged RGB565 palette: %s\n", hic_path);
        free(hic); free(buf);
        os_fail(why);
    }
    const int stride = hic_bytes ? 32 : 16;
    /* Preserve original face byte offsets: every second slot of set 2 is metadata. */
    /* the material table runs up to the first texture record */
#ifdef OS_NATIVE_GLIDE
    const material *previous_key_source=NULL;
    uint16_t bank_key=0;
#endif
    long table_end = len;
    int ntex = 0;
    for (int k = 0; base + k < MAT_MAX && (long)(k + 1) * 16 <= table_end; k += stride / 16) {
        const int i = base + k;
        const uint8_t *p = buf + k * 16;
        int ro = rd32(p + 4);
        g_mat[i].type = rd32(p);
        if (stride == 32) {
            if ((long)k * 16 + 32 > len || !os_hic_palette(hic, hic_bytes, (uint32_t)rd32(p + 16), g_mat[i].palette)) {
                fprintf(stderr, "invalid high-colour material in %s\n", path); free(hic); return 0;
            }
            g_mat[i].highcolor = 1;
        }
        /* Screamer 2's routine 208 (the shadow, the smoke, the lamps: MISC.MLB) is Rally's to the instruction
           (STARTL 0xbf0f2, Rally's 0xbda22); the 3Dfx picture sets its blending up by 224. */
        if (g_mat[i].type == 208 && os_game() != OS_GAME_RALLY && os_renderer()) g_mat[i].type = 224;
        g_mat[i].su   = rd32(p + 8);
        g_mat[i].sv   = rd32(p + 12);
        g_nmat = i + stride / 16;
        if (ro <= 0 || (long)ro + 12 > len) continue;
        if (ro < table_end) table_end = ro;
        int doff = rd32(buf + ro + 8);
        if (doff <= 0 || doff >= len) continue;
        g_mat[i].levels = rd32(buf + ro);
        g_mat[i].page   = buf + doff;
        g_mat[i].avail  = len - doff;
        if (g_mat[i].levels < 1 || g_mat[i].levels > MAT_FRAMES) g_mat[i].levels = 1;
        for (int fr = 0; fr < g_mat[i].levels; fr++) {
            int fo = ((long)ro + 12 + 4 * fr <= len) ? rd32(buf + ro + 8 + 4 * fr) : 0;
            if (fo <= 0 || fo >= len) fo = doff;
            g_mat[i].frame[fr] = buf + fo;
            g_mat[i].frame_avail[fr] = len - fo;
        }
#ifdef OS_NATIVE_GLIDE
        if(os_game()==2 && os_renderer()) {
            material *current=&g_mat[i];
            if(current->type!=16)previous_key_source=current;
            else {
                /* The S2 uploader keeps its last generated RGB565 key across
                 * records. A repeated frame offset reuses its descriptor. */
                if(previous_key_source) {
                    const material *prev=previous_key_source;
                    int last=prev->levels-1;
                    while(last>0) {
                        int j=0;
                        while(j<last && prev->frame[j]!=prev->frame[last])j++;
                        if(j==last)break;
                        last--;
                    }
                    if(!s2_glide_bank_key(&bank_key,prev->frame[last],prev->frame_avail[last],
                                         prev->palette,prev->su,prev->sv)) {
                        fprintf(stderr,"invalid 3Dfx key source in %s\n",path);
                        free(hic);return 0;
                    }
                    previous_key_source=NULL;
                }
                current->bank_key=bank_key;
            }
        }
#endif
        ntex++;
    }
    free(hic);
    if (base) return 1;
    fprintf(stderr, "materials: %d records, %d with a texture\n", g_nmat, ntex);
    return 1;
}

void pal_load(const char *path)
{
    for (int i = 0; i < 256; i++) g_pal[i] = 0xFF000000u;
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "note: no palette at %s\n", path); return; }
    /* 6-bit VGA DAC values (0..63), so scale by 4 */
    unsigned char b[768];
    if (fread(b, 1, sizeof b, f) == sizeof b)
        for (int i = 0; i < 256; i++)
            g_pal[i] = 0xFF000000u
                     | ((uint32_t)(b[3*i]     * 4) << 16)
                     | ((uint32_t)(b[3*i + 1] * 4) << 8)
                     |  (uint32_t)(b[3*i + 2] * 4);
    fclose(f);
}

/* THE MATERIALS' STATE (engine/state.h): the clocks the textures and the reflections turn by,
   and what the picture made last left for the objects drawn after it.  The materials themselves
   are the game's files. */
void materials_state_list(os_state *io)
{
    os_state_var(io, g_obj_zbias); os_state_var(io, g_obj_over); os_state_var(io, g_obj_ground_vy);
    os_state_var(io, g_obj_eye_h); os_state_var(io, g_eye_h); os_state_var(io, g_flat_colour);
    os_state_var(io, g_env_phase); os_state_var(io, g_env_mat); os_state_var(io, g_tex_phase);
    os_state_var(io, g_anim_clock); os_state_var(io, g_anim_time);
}
