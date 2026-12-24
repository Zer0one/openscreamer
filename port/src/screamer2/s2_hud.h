/* s2_hud.h - Screamer 2's race screen: see s2_hud.c */
#ifndef OPENSCREAMER_S2_HUD_H
#define OPENSCREAMER_S2_HUD_H

extern char g_s2_gt[64][40];
extern float g_s2_dial_speed, g_s2_dial_revs;

void s2_hud_load(void);
void s2_dark_box(int x, int y, int w, int h);
int s2_text(int x, int y, const char *str, int font, int colour, int space);
int s2_text_wide(const char *str, int font, int space);
void s2_text_centred(int y, const char *str, int font, int colour, int space);
void s2_sprite_centred(int y, int n);
void s2_hud_draw(float dt);

#endif
