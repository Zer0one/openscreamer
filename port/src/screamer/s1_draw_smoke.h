/* s1_draw_smoke.h - the smoke of Screamer's tyres and crashes: see s1_draw_smoke.c */
#ifndef OPENSCREAMER_S1_DRAW_SMOKE_H
#define OPENSCREAMER_S1_DRAW_SMOKE_H

extern int g_skidding;

void s1_smoke_init(const char *gfxdir);
void s1_smoke_puff(void);        /* the tyres smoke in this step: 0x19818 */
void s1_smoke_step(void);        /* 0x19970 */
void s1_smoke_dump(void);

struct os_state;
void s1_smoke_state_list(struct os_state *io);   /* the tyre smoke's part of Screamer's state (engine/state.h) */

#endif
