/* s2_menu_host.h - what stands under Screamer 2's own menu: see s2_menu_host.c */
#ifndef OPENSCREAMER_S2_MENU_HOST_H
#define OPENSCREAMER_S2_MENU_HOST_H

#include <stdint.h>
#include "common/backdrop.h"
#include "common/mesh.h"
#include "common/scene.h"
#include "screamer2/s2_sim.h"

/* the engine's objects in its draw list (0x753a0), as s2_menu.h finds them, drawn by the
   port's renderer over what is on the screen.  Meshes by container and name, loaded once;
   their materials are the library the container had when the object was loaded. */
#define S2_MENU_MESHES 160

extern struct s2_menu_mesh { char key[64]; mesh m; int ok; } g_s2m_mesh[S2_MENU_MESHES];
extern int g_s2m_nmesh;
extern struct s2_menu_mlb { char lib[32]; int base,count; uint8_t *storage; } g_s2m_mlb[48];
extern int g_s2m_nmlb;
extern scene g_s2m_scene;
extern sky g_s2m_sky;
extern int g_s2m_have_scene, g_s2m_have_sky;
extern int g_s2m_frames;

const mesh *s2_menu_mesh(const char *cont, const char *name, const char *lib);
int s2_menu3d(void);                             /* the game's own menu made ready (1), for its steps (s2_sim.h) */

struct os_state;
void s2_menu_things_state_list(struct os_state *io);   /* what the menu has read of the game's files, by name */
void s2_menu_host_state_list(struct os_state *io);     /* the screen under its routines */

#endif
