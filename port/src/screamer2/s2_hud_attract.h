/* s2_hud_attract.h - the texts over Screamer 2's attract race: see s2_hud_attract.c */
#ifndef OPENSCREAMER_S2_HUD_ATTRACT_H
#define OPENSCREAMER_S2_HUD_ATTRACT_H

extern struct s2_att { int stage, group, end, over; float x, shown, pause, black; } g_s2_att;

void s2_attract_start(void);
void s2_flat_rows(void (*draw)(float), float dt);
void s2_attract_draw(float dt);

struct os_state;
void s2_attract_state_list(struct os_state *io);

#endif
