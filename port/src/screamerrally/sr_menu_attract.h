#ifndef OS_RALLY_ATTRACT_H
#define OS_RALLY_ATTRACT_H

#include "screamerrally/sr_sim_clock.h"
#include "screamerrally/sr_menu_text.h"

/* STARTL 0x2f5bc. The race host supplies the elapsed time, input event and
 * localized lines. The returned layers are submitted in original draw order. */
typedef struct {
    int stage, group, ending;
    float shown, pause, black;
} rally_attract;

typedef struct {
    int clear, sprite, y, first_line, lines, text_y, finish;
    float white, black;
} rally_attract_frame;

static inline rally_attract_frame rally_attract_step(rally_attract *s, float dt, int skip,
                                                     const rally_text_line *text, int count)
{
    rally_attract_frame frame = {.sprite = -1};
    if (skip) s->ending = 1;
    switch (s->stage) {
    case 0:
        frame.clear = 1;
        s->group = 2;
        s->stage++;
        break;
    case 1:
    case 2:
        /* After three seconds software darkens the previous surface in place.
         * The Glide build retains the panel until the next stage. */
        frame.clear = s->shown <= 3.f;
        s->pause += dt;
        if (s->shown <= 3.f) {
            frame.sprite = s->stage - 1;
            frame.y = 10;
            frame.first_line = frame.sprite;
            frame.lines = 1;
            frame.text_y = 165;
        }
        if ((double)s->shown + dt > 3.8) {
            frame.clear = 1;
            frame.sprite = -1;
            frame.lines = 0;
            s->stage++;
            s->shown = s->stage == 3 ? 1.f : 0.f;
        } else s->shown += dt;
        break;
    case 3:
        frame.white = s->shown;
        frame.sprite = 3;
        frame.y = 4;
        s->shown = (float)(s->shown - 1.5 * dt);
        if (s->shown < 0) {
            s->shown = 1;
            s->pause = 0;
            s->stage++;
        }
        break;
    case 4:
        frame.sprite = 3;
        frame.y = 4;
        if (s->pause != 0) {
            s->pause -= dt;
            if (s->pause < 0) s->pause = 0;
        } else {
            frame.first_line = s->group;
            frame.text_y = 100;
            while (s->group + frame.lines < count && text[s->group + frame.lines][0] != '#')
                frame.lines++;
            if (!frame.lines) {
                s->stage++;
                s->ending = 1;
            } else {
                s->shown = (float)(s->shown - .25 * dt);
                if (s->shown <= 0) {
                    s->group += frame.lines + 1;
                    s->shown = s->pause = 1;
                }
            }
        }
        break;
    }
    frame.black = s->black;
    if (s->ending && s->stage >= 4) s->black += 2.f * dt;
    if (s->ending && (s->stage < 3 || s->black >= 1)) {
        frame = (rally_attract_frame){.clear = 1, .sprite = 2, .y = 40, .finish = 1};
    }
    return frame;
}
#endif
