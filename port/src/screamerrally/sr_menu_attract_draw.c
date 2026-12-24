#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/render_format.h"
#include "host/port.h"
#include "host/sdl/window.h"
#include "common/picture.h"
#include "common/text.h"
#include "screamer2/s2_draw.h"
#include "screamer2/s2_hud.h"
#include "screamerrally/sr_menu_attract.h"
#include "screamerrally/sr_menu_attract_draw.h"
#include "screamerrally/sr_menu_text.h"

/* Indexed originals publish a black surface before restoring the palette and
 * drawing sprite 2. Switching to the name scene blanks the video again. */
void rally_attract_blank(SDL_Renderer *renderer, SDL_Texture *texture, const char *stage)
{
    os_pixels_fill(fb, 0, (size_t)FB_W * FB_H);
    g_show_to_k = 0;
    g_show_fade = 1;
    const char *captures = getenv("OS_RALLY_ATTRACT_CAPTURES");
    if (captures) {
        char path[1200];
        snprintf(path, sizeof path, "%s/%s.ppm", captures, stage);
        write_ppm(path);
    }
    if (texture) {
        show_picture(texture);
        SDL_RenderClear(renderer);
        SDL_RenderCopy(renderer, texture, NULL, NULL);
        SDL_RenderPresent(renderer);
    }
}

/* The font and sprite banks belong to the race. STARTL 0x2f5bc uses its
 * own sprite list and substitutes the whole attract overlay for the HUD. */
void rally_attract_draw(const rally_attract_frame *frame, const rally_text_line *text)
{
    int old_origin = g_oy, old_clip[4];
    memcpy(old_clip, g_clip, sizeof old_clip);
    g_clip[0] = g_clip[2] = 0;
    g_clip[1] = FB_W;
    g_clip[3] = FB_H;
    g_oy=0;
    if (frame->clear) {
        os_pixels_fill(fb,os_pixel565(0),(size_t)FB_W*FB_H);
    } else if (frame->sprite<0 && !frame->black && !os_renderer()) {
        for (int i=0; i<FB_W*FB_H; ++i)
            fb[i]=os_pixel_darken(fb[i],.6f,g_s2_dark[0]);
    }
    /* STRT3FX loads ATTRACTH through the same original sprite service as
     * GAMEH, including its independent origin and bitmap resampling. */
    g_rally_race_text=1;
    g_rally_glide_hud=g_3dfx_rows && FB_H==480 && g_s==2;
    if (frame->sprite>=0) {
        const hud_sprite *sprite=g_spr+frame->sprite;
        int x=((320-(sprite->w+sprite->ox)/g_s)>>1)-(sprite->ox/2)/g_s;
        hud_sprite_draw(x,frame->y,frame->sprite);
    }
    for (int i=0; i<frame->lines; ++i)
        s2_text_centred(frame->text_y+i*16,text[frame->first_line+i],0,1,2);
    g_rally_glide_hud=0;
    g_rally_race_text=0;
    /* START65H 0xcea27 and STRT3FX 0xc0393 set presentation state;
     * the flash is applied after the title has entered the framebuffer. */
    float white=frame->white,black=frame->black;
    if(os_highcolor()){
        white=(int)(white*31.f)/31.f;
        black=(int)(black*31.f)/31.f;
    }
    g_show_to=0xffffffffu;g_show_to_k=white;
    g_show_fade=1.f-black;
    g_oy=old_origin;
    memcpy(g_clip,old_clip,sizeof old_clip);
}
