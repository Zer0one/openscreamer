/* s1_draw_smoke.h - the smoke of Screamer's tyres and crashes: see s1_draw_smoke.c */
#ifndef OPENSCREAMER_S1_DRAW_SMOKE_H
#define OPENSCREAMER_S1_DRAW_SMOKE_H

extern int g_skidding;
extern int g_crash_puff;
extern float g_puff_timer;

void s1_smoke_init(const char *gfxdir);
void s1_smoke_step(float dt);
void s1_smoke_dump(void);

struct os_state;
void s1_smoke_state_list(struct os_state *io);   /* the tyre smoke's part of Screamer's state (engine/state.h) */

#endif
