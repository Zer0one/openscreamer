/* s1_draw_smoke.h - the smoke of Screamer's tyres and crashes: see s1_draw_smoke.c */
#ifndef OPENSCREAMER_S1_DRAW_SMOKE_H
#define OPENSCREAMER_S1_DRAW_SMOKE_H

extern int g_skidding;
extern int g_crash_puff;
extern float g_puff_timer;

void smoke_init(const char *gfxdir);
void smoke_step(float dt);
void smoke_dump(void);

#endif
