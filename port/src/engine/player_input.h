/*
 * player_input.h - one player's six controls, from what is held to what the car gets.
 *
 * The host finds what a player holds (controls.c: keys and a game controller, by SDL; another
 * host its own way) and the program keeps one player_input for each player from step to step.
 * No window system, no files and no state of its own here.
 */
#ifndef OS_PLAYER_INPUT_H
#define OS_PLAYER_INPUT_H
#include <stdint.h>

#ifndef OS_PLAYERS
#define OS_PLAYERS 2                /* players at one machine: the originals have two key banks */
#endif

typedef struct {
    float throttle;       /* 0..1 */
    float brake;          /* 0..1 */
    float steer;          /* -1 = full right .. +1 = full left */
    int   steer_analog;   /* the steering comes from a stick: no easing (0x163e0) */
    int   brake_analog;   /* the brake comes from a trigger: no easing (0x16187) */
    int   steer_switches[2]; /* Keep simultaneous left and right for DOS replay records. */
    int   shift;          /* +1 / -1 on the step a gear control goes down */
    int   up_held, down_held;   /* the two gear controls as they are (Screamer 2 latches a press itself) */
} controls_state;

/* what is held now: the six controls as switches (accelerate, brake, left, right, gear up,
   gear down) and the axes as the game makes them (+-0x3ff, player_axis) */
typedef struct {
    int held[6];
    int stick, gas, stop;
} player_sample;

/* what is kept between two steps */
typedef struct {
    int steer_stick;                /* the steering last came from the stick */
    int gear_was[2];
    int32_t words[6];               /* Rally with a DOS joystick configuration: its six words, */
    int sampled_kind_plus_one;      /* and the steering's kind + 1 (0: the port's own bindings) */
} player_input;

/* an axis as the game makes it: +-0x3ff, and nothing under 0x66 (0x24ed4) */
static inline int player_axis(int raw)
{
    int v = raw * 0x3ff / 32767;
    if (v > 0x3ff) v = 0x3ff;
    if (v < -0x3ff) v = -0x3ff;
    return (v < 0x66 && v > -0x66) ? 0 : v;
}

/* 0x18e0a: one gear a press (the game's latch at +0x140) */
static inline void player_gears(player_input *me, int up, int down, controls_state *out)
{
    out->shift = (up && !me->gear_was[0]) ? +1 : (down && !me->gear_was[1]) ? -1 : 0;
    out->up_held = up; out->down_held = down;
    me->gear_was[0] = up; me->gear_was[1] = down;
}

static inline void player_step(player_input *me, const player_sample *in, controls_state *out)
{
    const int *sw = in->held;
    me->sampled_kind_plus_one = 0;
    /* 0x1611c: the pedal is the word over 1023, key or axis alike */
    out->throttle = sw[0] ? 1.0f : (float)in->gas / 1023.0f;
    /* 0x16174: an axis IS the brake; a switch is eased to full (s1_sim_drive.c) */
    out->brake_analog = !sw[1] && in->stop > 0;
    out->brake = sw[1] ? 1.0f : (float)in->stop / 1023.0f;
    /* 0x1633b: the wheel wants word / 1024 of the lock.  Keys: left less
       right, eased.  A stick: the one signed word, taken as it is. */
    if (sw[2] || sw[3]) me->steer_stick = 0;
    else if (in->stick) me->steer_stick = 1;
    out->steer_switches[0] = sw[2];
    out->steer_switches[1] = sw[3];
    out->steer_analog = me->steer_stick;
    out->steer = me->steer_stick ? (float)-in->stick * 0.0009765625f
                                 : (float)((sw[2] - sw[3]) * 0x3ff) * 0.0009765625f;
    player_gears(me, sw[4], sw[5], out);
}

/* a mirrored picture: the wheel reversed, in everything that says how it is held.  Rally's six words
   too, which its replays keep: two keys change places, an axis changes its sign */
static inline void player_wheel_reversed(player_input *me, controls_state *c)
{
    const int left = c->steer_switches[0];
    c->steer = 0.0f - c->steer;
    c->steer_switches[0] = c->steer_switches[1]; c->steer_switches[1] = left;
    if (!me->sampled_kind_plus_one) return;
    const int32_t was = me->words[2];
    const int keys = me->sampled_kind_plus_one == 2;
    me->words[2] = keys ? me->words[3] : -was;
    me->words[3] = keys ? was : -me->words[3];
}
#endif
