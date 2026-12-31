/*
 * s1_sim_drive.c - the player's car, ported from STARTL.EXE.
 *
 * Every frame the game runs (0x2002f) these on the player record at 0xf918:
 *
 *   0x16f24  integrate: move the car, apply wall shove, wrap the angles
 *   0x15a70  -> 0x18a04 race clock, 0x18da0 ENGINE + GEARBOX, 0x16094 THROTTLE,
 *               0x16140 BRAKE, 0x1628c STEERING
 *   0x15b9c  -> 0x168a4 suspension bob, 0x17d04 SKID / SPIN, 0x1813c surface
 *               sound, 0x18518 crash states, 0x188a8 spin recovery, 0x19970 smoke
 *   0x15aa8  -> 0x1820c lap markers, 0x19490 lap count, 0x11e74/0x11f98/0x16b88
 *               body-corner collision, 0x11a30 wheel contact, 0x16c90 WALL HIT,
 *               0x16698 ride height from the four wheels
 *
 * The routines in capitals are ported below, line for line where the
 * decompiler output was complete (build/decomp/player_update.c keeps it).
 * The collision (which corner is off the track, which wall is nearest) is in
 * main.c, player_walls(), also from the game; so are the four-wheel ground
 * contact (s1_player_wheels), the suspension (s1_suspension_step), the crash and
 * the smoke.
 *
 * THE DAMPING TABLE.  The game smooths values with
 *     v = (v - target) * damp[i] + target                     (0x22b60)
 * where damp[i] comes from a table built at start-up (0x1571c), fifty rows:
 *     damp[row][i] = pow(0.5 + i * 0.005, 50 / (row + 1))
 * so `i` is a stiffness from 0.5 (snappy) to 0.995 (lazy), defined at 50
 * frames a second.  A frame takes the row (int)(1 / its length) (0x1fcc4): at
 * the shortest, 0.02 s, that is the last one, 49, whose numbers are the plain
 * 0.5 + i * 0.005 (the length comes to rest at 0.020000007, seen in DOS); at a
 * thirtieth of a second it is row 29.  The port's step is exactly the one or the
 * other (g_step).
 */
#include "screamer/s1_sim_drive.h"

#include "common/maths.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host/port.h"

float g_step = 0.02f;

void s1_drive_rate(int steps) { g_step = steps == 30 ? (float)(1.0 / 30.0) : 0.02f; }

/* The program works a sum out at 53 bits on the x87 (control word 0x127f) and rounds it to a
   float where it is stored: written so, the table and the two easings below give its numbers to
   the last bit (checked against its own routines; in float sums up to one in twelve was another). */
static float s1_damp(int i)                                    /* 0x1571c */
{
    static float table[2][100];                                /* (both rows at the first use: the same in every state) */
    if (table[0][0] == 0.0f)
        for (int n = 0; n < 200; n++)
            table[n / 100][n % 100] = (float)pow((double)(float)((double)(n % 100) * 0.005f + 0.5), 50.0 / (n < 100 ? 50.0 : 30.0));
    return table[g_step != 0.02f][i];
}

float s1_drive_damp(int i) { return s1_damp(i); }

static void s1_approach(float *v, float target, int i)        /* 0x22b60 */
{
    *v = (float)(((double)*v - target) * s1_damp(i) + target);
}

void s1_drive_approach(float *v, float target, int i) { s1_approach(v, target, i); }

/* 0x220fc: the same for an angle -- near the target it eases through a sine */
static void s1_approach_angle(float *v, float target, int i)
{
    if (fabs((double)target - *v) < 1.5707963f)
        *v = (float)(sin((double)*v - target) * s1_damp(i) + target);
    else
        s1_approach(v, target, i);
}

static double s1_sqrt0(double x) { return x < 0.0 ? 0.0 : sqrt(x); }   /* 0x22bcc */

/* the numbers the program keeps as floats, at the 53 bits its sums take them with */
#define S1_TURN     ((double)6.2831855f)
#define S1_HALF     ((double)3.1415927f)
#define S1_QUARTER  ((double)1.5707964f)

/* 0x21ff8: an angle kept from 0 to a whole turn eases to another the short way round.  In a float it
   can come to rest some last bits short of the whole turn: cut to 2048ths that is 2047, not 0, and
   the picture keeps that little lean, as the program's does. */
void s1_drive_approach_turn(float *v, float target, int i)
{
    const double d = (double)*v - target;
    if (d != 0.0) *v = (float)((d <= -S1_HALF ? d + S1_TURN : d >= S1_HALF ? d - S1_TURN : d) * s1_damp(i) + target);
    if (*v < 0.0f) *v = (float)(*v + S1_TURN);
    else if (*v >= S1_TURN) *v = (float)(*v - S1_TURN);
}

/* 0x22b94: a whole number, cut again at every step */
void s1_drive_approach_whole(int *v, int target, int i)
{
    *v = (int)(((double)*v - (float)target) * s1_damp(i) + (float)target);
}

/* 0x16f24 brings the angles into one turn at the start of a frame, once: the ground's tilt too,
   which the port keeps as it was worked out (its lean is + to the right, the program's to the left) */
static double s1_tilt(float a) { return a < 0.0f ? (double)(float)(a + S1_TURN) : (double)a; }

/* The car's place on the ground is in whole units: the program cuts it after every sum (0x4d7b4) */
#define S1_WHOLE(v) ((double)(int)(v))
static void s1_move(float *place, double by) { *place = (float)S1_WHOLE(*place + by); }

/* per-gear pull, the table at 0x1d84 in the data segment */
static const float GEAR_PULL[8] = { 0.0f, 5.0f, 3.5f, 2.0f, 0.95f, 0.78f, 0.72f, 0.0f };

/* --------------------------------------------------------------- CARS.DTR */

/* values carry a type letter: d decimal, f float, x hex, s string */
static double s1_dtr_num(const char *tok)
{
    if (tok[0] == 'x') return (double)strtoul(tok + 1, NULL, 16);
    return atof(tok + 1);
}

int s1_cars_dtr_load(s1_car_spec *out, int max, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[512];
    int in = 0, n = 0, field = 0;
    while (fgets(line, sizeof line, f) && n < max) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!in) { if (!strncmp(p, "CARS_DATA", 9)) in = 1; continue; }
        if (!strncmp(p, "END_LIST", 8)) break;
        for (char *tok = strtok(p, " \t\r\n"); tok; tok = strtok(NULL, " \t\r\n")) {
            if (tok[0] == '*') break;                  /* comment to end of line */
            s1_car_spec *c = &out[n];
            switch (field) {
            case 0:
                memset(c, 0, sizeof *c);
                snprintf(c->name, sizeof c->name, "%s", tok + 1);
                break;
            case 1: c->livery    = (int)s1_dtr_num(tok); break;
            case 2: c->maxspd    = (float)s1_dtr_num(tok); break;
            case 3: c->maxrpm    = (float)s1_dtr_num(tok); break;
            case 4: c->grip      = (float)s1_dtr_num(tok); break;
            case 5: c->accel     = (float)s1_dtr_num(tok); break;
            case 6: c->automatic = (int)s1_dtr_num(tok); break;
            case 7: c->nshift    = (int)s1_dtr_num(tok); break;
            default: c->ratio[field - 7] = (float)s1_dtr_num(tok); break;   /* 1..6 */
            }
            if (++field == 14) { field = 0; n++; }
        }
    }
    fclose(f);
    return n;
}

/* ------------------------------------------------------------------ set-up */

/* the tail of 0x136c8: turn the table row into the constants the frame uses */
void s1_drive_init(s1_car_state *c, const s1_car_spec *spec, float wheelbase, float axle_rear)
{
    memset(c, 0, sizeof *c);
    c->spec = *spec;
    c->wheelbase = wheelbase;
    c->axle_rear = axle_rear;
    c->lamps = 0x4000 | 0x2000;
    c->surface = 1.0f;
    c->pace = 1.0f;
    c->k_rpm          = (float)((double)spec->maxrpm / spec->maxspd * 0.02223);
    c->k_engine_brake = (float)(spec->maxspd * 0.03);
    c->k_brake        = (float)(spec->maxspd * 0.3);
    c->k_wall         = (float)(spec->maxspd * 0.3);
    c->grip_slide     = (float)((double)spec->grip * 16000.0);
    c->grip_spin      = (float)((double)spec->grip * 26000.0);
    c->grip_decel     = (float)((double)spec->grip * 16000.0);
    c->grip_lock      = (float)((double)spec->grip * 11500.0);
}

float s1_drive_kmh(const s1_car_state *c) { return c->speed * 340.0f / 21000.0f; }

/* ------------------------------------------------------------------ 0x18da0 */

static void s1_engine(s1_car_state *c, const s1_drive_input *in)
{
    const s1_car_spec *s = &c->spec;
    const double M = s->maxrpm, dt = g_step;

    /* 0x18df0 -> 0x193e7: until the green light none of the gearbox or the
       drive is run -- the engine just follows the pedal, as it does in
       neutral.  So the player can rev on the grid, and an automatic car held
       over 8500 rpm at the green takes first with its wheels spinning.
       When the time is out (0x18dba) the same, slower: the car rolls. */
    if (c->time_out || c->waiting) {
        s1_approach(&c->rpm, (float)(c->throttle * M), c->time_out ? 0x3d : 0x4b);
        if (c->speed < dt * 500.0) c->gear = 0;
        return;
    }

    if (!s->automatic) {
        if (in->shift > 0 && c->gear < s->nshift) c->gear++;
        if (in->shift < 0 && c->gear > 0)         c->gear--;
    } else {
        /* change up past 8500 rpm, down below 4000 (each nudged by the gear) */
        if (c->rpm > (float)(c->gear + 8500)) {
            if (c->gear < s->nshift) c->gear++;
        } else if (c->rpm < (float)(4000 - c->gear) && c->gear > 1) {
            c->gear--;
        }
        if (c->launch) c->gear = 1;
    }

    if (c->gear == 0) {
        /* neutral: the car coasts down and the engine follows the pedal */
        c->speed = (float)(c->speed - dt * 500.0);
        if (c->speed < 0.0f) c->speed = 0.0f;
        s1_approach(&c->rpm, (float)(c->throttle * M), 0x4b);
    } else {
        const double ratio = s->ratio[c->gear], slope = sin(s1_tilt(c->pitch));
        /* +0x510, the speed cap: 1000 under the table's on the flat, less uphill, more downhill */
        const float top = (float)(s->maxspd - (slope * 4.0 + 1.0) * 1000.0);

        /*
         * Normally the engine is locked to the wheels.  The exception is
         * pulling away: high revs and almost no speed with the pedal down --
         * the wheels spin (state 5), the revs fall and the car gains a flat
         * 1000 units/s each second until the two meet.
         */
        if (s->grip * 6000.0 < c->rpm && c->speed < 2000.0f && in->throttle > 200.0f / 1023.0f) {
            if (!c->crashed) c->launch = 1;
            c->rpm = (float)(c->rpm - dt * 500.0);
        } else {
            c->rpm = (float)((double)c->speed * c->k_rpm * ratio);
            if (c->launch) c->launch = 2;            /* (state 6: over at the end of this step) */
        }

        /* how hard this gear pulls: strongest in the middle of its range */
        const float vgear = (float)(M / (c->k_rpm * ratio));        /* speed at max rpm */
        float pull, curve;
        if (s->nshift == 1) {
            pull  = s->accel;
            curve = (float)s1_sqrt0(((double)vgear - c->speed) / vgear);
        } else {
            float a = (float)(2.0 - ((double)vgear - c->speed) / (vgear * 0.5) - 1.0);
            if (c->gear == 1 && a < 0.0f) a = 0.2f;
            curve = (float)((sin(a * S1_QUARTER) + 1.0) * 0.5);
            pull  = (float)((double)s->accel * GEAR_PULL[c->gear]);
        }
        if (c->rpm < c->throttle * M)                /* the slope takes 100 rpm a second times its sine */
            c->rpm = (float)(((double)c->throttle * pull * curve - slope * 100.0) * dt + c->rpm);

        if (c->rpm <= M) {
            if (c->throttle * M < c->rpm) {          /* engine braking */
                c->rpm = (float)(c->rpm - s1_sqrt0(c->rpm / M) * c->k_engine_brake * dt);
                if (c->rpm < M * c->throttle) c->rpm = (float)(M * c->throttle);
            }
        } else {                                     /* over-revving */
            c->rpm = (float)(c->rpm - (slope * 100.0 + 4000.0 + (c->rpm - M) * 2.0) * dt);
            if (c->rpm < M * c->throttle) c->rpm = (float)(M * c->throttle);
        }

        const float before = c->speed;
        c->speed = c->launch == 1 ? (float)(dt * 1000.0 + c->speed)
                                  : (float)(c->rpm / (c->k_rpm * ratio));
        if (c->speed > top) c->speed = top;
        /* slowing faster than the tyres can manage locks them */
        if (c->grip_decel * dt < (double)before - c->speed) c->lock = 1.0f;
    }

    /* stopped: back to neutral.  (From there the automatic box revs up in
       neutral and takes first again past 8500 rpm, which is the launch.) */
    if (c->speed < dt * 500.0) c->gear = 0;
}

/* ------------------------------------------------------- 0x16094 / 0x16140 */

static void s1_pedals(s1_car_state *c, const s1_drive_input *in)
{
    /* no drive while sliding, locked or spinning, with the wheels spinning off the line, in a
       crash or when the time is out */
    if (c->throttle >= 0.0f && c->slide_want == 0.0f && !c->launch && !c->crashed && c->lock == 0.0f && !c->spin && !c->time_out)
        c->throttle = in->throttle;
    else
        c->throttle = 0.0f;

    /* 0x16174: a joystick axis IS the brake (word / 1023); a key or a button
       brings it up to full.  When the time is out the engine routine holds it
       at half an axis (0x18dc3), which a key's counts as full */
    if (in->brake <= 0.0f && !c->time_out) c->brake = 0.0f;
    else if (c->analog & 4)  c->brake = c->time_out ? 512.0f / 1023.0f : in->brake;
    else                     s1_approach(&c->brake, 1.0f, 0x52);

    /* (the body's angle with its sign, not its size: swung out the other way the car brakes on) */
    if (c->drift < 0.1) {
        const float less = (float)((double)c->k_brake * g_step * c->brake);
        c->speed = (float)((double)c->speed - less);
        if (c->speed < 0.0f) c->speed = 0.0f;
        if ((double)c->brake * c->speed > c->grip_lock && !c->spin) {
            /* braking that hard with a front wheel on the grass spins the
               car instead of locking the wheels (0x16259) */
            if (c->rough) c->spin = 1;
            else          c->lock = c->brake;
        }
    }
}

/* ------------------------------------------------------------------ 0x1628c */

/* 0x2216c: a place on the ground turned by an angle, in whole units */
static void s1_turn_place(double out[2], const double in[2], float angle)
{
    const float cs = (float)cos(angle), sn = (float)sin(angle);
    const double x = in[1] * sn + in[0] * cs, y = in[1] * cs - in[0] * sn;
    out[0] = S1_WHOLE(x); out[1] = S1_WHOLE(y);
}

void s1_drive_turn(float out[2], float x, float z, float angle)
{
    const double in[2] = { x, z };
    double to[2];
    s1_turn_place(to, in, angle);
    out[0] = (float)to[0]; out[1] = (float)to[1];
}

void s1_drive_body_place(const s1_car_state *c, int x, int z, int at[3])
{
    const double in[2] = { x, z }, tilt = s1_tilt(c->pitch);
    const float cs = (float)cos(tilt), sn = (float)sin(tilt);
    double out[2];
    s1_turn_place(out, in, (float)-((double)c->yaw + c->drift));
    at[0] = (int)out[0];
    at[1] = (int)(out[1] * sn);
    at[2] = (int)(out[1] * cs);
}

/* 0x11e74, 0x11a30: where a corner or a wheel is: its place in the model (x to the left, z to
   the tail), drawn in by the lean, turned by `angle` (the heading, and the skid for a wheel) */
void s1_drive_corner(const s1_car_state *c, float x, float z, float angle, float at[2])
{
    const float cr = (float)fabs(cos(s1_tilt(-c->roll))), cp = (float)fabs(cos(s1_tilt(c->pitch)));
    const double in[2] = { S1_WHOLE((double)x * cr), S1_WHOLE((double)z * cp) };
    double out[2];
    s1_turn_place(out, in, -angle);
    at[0] = (float)(c->x + out[0]);
    at[1] = (float)(c->y + out[1]);
}

/* 0x11f98: the push that puts a corner `across` units from the wall's line, along its normal */
void s1_drive_wall_push(float from_x, float from_y, float wall_angle, float across, float push[2])
{
    const double from[2] = { from_x, from_y };
    double in[2], back[2];
    s1_turn_place(in, from, -wall_angle);
    in[0] = across;
    s1_turn_place(back, in, wall_angle);
    push[0] = (float)(back[0] - from_x);
    push[1] = (float)(back[1] - from_y);
}

static void s1_steering(s1_car_state *c, const s1_drive_input *in)
{
    int stiff = c->launch == 1 ? 0x58
              : (c->lock == 0.0f && c->slide_want == 0.0f && !c->spin) ? 0x50 : 0x55;

    /* 18 degrees of lock at a standstill, falling to 1 degree at top speed */
    c->steer_max = (float)((1.0 - s1_sqrt0((double)c->speed / c->spec.maxspd)) * (double)0.296706f + (double)0.017453292f);

    const float want = (float)((double)in->steer * c->steer_max);       /* (parts of 1024: player_input.h) */
    /* 0x163bb: a stick's wheel is where the stick is, unless the car is
       sliding or leaving the line -- then it is eased like the keys' */
    if ((c->analog & 2) && stiff == 0x50) c->steer = want;
    else s1_approach(&c->steer, want, stiff);
    if (!(c->analog & 2) && fabs((double)c->steer) < 1e-5) c->steer = 0.0f;
    /* 0x16458: on the grass the wheel is tugged about -- by up to 0.05 rad at a
       crawl, less the faster the car goes, one way or the other from one spot
       to the next -- and held to the lock */
    if (c->rough) {
        int spot = (int)c->x + (int)c->y;
        double tug = ((spot & 1) ? -1.0 : 1.0) * ((double)(spot & 0x3f) * 0.0008);
        c->steer = (float)(s1_sqrt0(1.0 - (double)c->speed / c->spec.maxspd) * tug + c->steer);
        if (fabsf(c->steer) > c->steer_max) c->steer = c->steer < 0.0f ? -c->steer_max : c->steer_max;
    }
    /* 0x16535: with a front corner in the wall the wheel does not turn towards that side, and not
       at all in a crash (state 1; the frame before it, state 2, still steers) */
    if ((c->steer > 0.0f && c->corner_out[0]) || (c->steer < 0.0f && c->corner_out[1]) || c->crashed == 1) c->steer = 0.0f;

    if (c->steer != 0.0f) {
        /* the car turns about a point one wheelbase / tan(lock) to its side, level with the rear
           axle: its place goes along that circle, with no slip at the rear wheels */
        c->radius = (float)(c->wheelbase / tan(c->steer));
        c->turn   = (float)((double)g_step * c->speed / c->radius);
        c->yaw    = (float)((double)c->turn + c->yaw);
        const double at[2] = { S1_WHOLE((double)c->radius), c->axle_rear };
        double here[2], there[2];
        s1_turn_place(here, at, -c->yaw);
        s1_turn_place(there, here, -c->turn);
        c->arc_x = (float)(here[0] - there[0]);
        c->arc_y = (float)(here[1] - there[1]);
    } else {
        c->radius = 0.0f;
        c->turn   = 0.0f;
    }
}

/* ------------------------------------------------------- 0x17d04 / 0x188a8 */

int s1_drive_skid(s1_car_state *c)
{
    const double dt = g_step;
    int smoke = 0;                               /* (the wheels locked, or the body well off its heading) */

    if (!c->spin && !c->launch && !c->crashed) {
        if (c->lock == 0.0f || c->time_out) {
            /* cornering force: speed squared times how fast the heading turns,
               and more for every wheel that is on the grass -- 1000 a front
               wheel, 600 a rear one (0x17e5c) */
            const int grass = (c->grass[0] + c->grass[2]) * 1000 + (c->grass[1] + c->grass[3]) * 600;
            float f = (float)((c->turn < 0.0f ? -grass : grass)
                              + (double)c->speed * c->speed * c->turn * 0.0001 / dt * c->surface);
            if (!(fabs((double)f) > c->grip_slide)) {
                c->slide_want = 0.0f;
                c->slip = 0.0f;
            } else if (!((float)((c->brake + 0.5) * f) > c->grip_spin)) {
                /*
                 * Past the limit: the body swings out (slip), and the car is
                 * to run wide at  surface * 0.2 * speed^2 / radius.
                 *
                 * THE GAME IS LOP-SIDED HERE, and the port follows it.  The
                 * force f and the turning radius carry the SIGN of the turn.
                 * The spin test just above (0x17efa..0x17f0f) compares f
                 * itself, not its size, with the limit: with f negative it
                 * can never be passed.  And the running-wide speed below is
                 * negative for a negative radius, which the `< 10` test at
                 * the end of this routine (0x1809b) wipes out every frame.
                 * So only turning the way that makes the heading GROW does a
                 * car run wide or spin from cornering alone; turning the
                 * other way the body swings out and that is all.  Until
                 * 2026-10-11 the port made both directions alike ("always
                 * outward"), which the game's code does not do.
                 */
                f = (float)(f > 0.0f ? (double)f - c->grip_slide : (double)f + c->grip_slide);
                const float side = (float)(c->yaw - S1_QUARTER);
                c->slip = (float)(f * 0.00015);
                if (fabs((double)c->slip) > (double)1.5393804f)
                    c->slip = (f < 0.0f ? -1.0f : 1.0f) * 1.5393804f;
                c->slide_want = c->radius != 0.0f
                              ? (float)((double)c->speed * c->speed / c->radius * (c->surface * 0.2)) : 0.0f;
                c->slide_dx = (float)sin(side);
                c->slide_dy = (float)-cos(side);
            } else {
                c->spin = 1;                     /* too much, especially braking */
            }
        } else {
            /* wheels locked: slide straight on until the speed comes down, the nose drifting the
               way it was turning, seven times the part of the top speed */
            c->lock = (float)((double)s1_damp(98) * c->lock);
            if ((double)c->lock * c->speed < 2000.0) c->lock = 0.0f;
            const float part = (float)((double)c->lock * c->speed / c->spec.maxspd);
            s1_approach(&c->slip, (float)((c->turn < 0.0f ? -1.0 : 1.0) * part * dt * 7.0), 7);
            c->yaw = (float)(c->slip * 0.2 + c->yaw);
            smoke = 1;
        }
        s1_approach_angle(&c->drift, (float)(s1_sqrt0(fabs(cos(s1_tilt(-c->roll))) * 2.0) * c->slip), 0x5a);
    }
    s1_approach(&c->slide, c->slide_want, 0x50);
    if (c->slide < 10.0f) c->slide = 0.0f;
    return smoke || fabs((double)c->drift) > 0.23;
}

/* 0x18518, states 5 and 6: with the wheels spinning off the line the front ones pull the car
   round, every frame, and the view from inside shakes; the state goes when they grip */
int s1_drive_launch(s1_car_state *c)
{
    if (c->launch != 1) { if (c->launch) c->shake = 0; c->launch = 0; return 0; }
    if (!c->gear) return 0;
    c->shake ^= 0x1f;
    c->yaw = (float)(c->steer * 0.3 + c->yaw);
    return 1;
}

/* 0x188a8: a spin throws the tail round once and then settles */
void s1_drive_spin(s1_car_state *c)
{
    const double dt = g_step;
    if (c->spin == 1) {
        float dir = (c->turn < 0.0f) ? 1.0f : -1.0f;
        c->spin = (int)(dir + 3.0f);                     /* 2 or 4 */
        c->drift = (float)(dir * S1_TURN + c->drift);
    } else if (c->spin > 1) {
        const int dir = c->spin - 3;
        const float rate = (float)((fabs((double)c->drift) + 0.2) / S1_HALF);
        int done = 0;
        if (dir > 0) { c->drift = (float)(c->drift - dt * rate * 3.0); if (c->drift < 0.0f) done = 1; }
        if (dir < 0) { c->drift = (float)(c->drift + dt * rate * 3.0); if (c->drift > 0.0f) done = 1; }
        if (done) { c->drift = 0.0f; c->spin = 0; }
    }
}

/* ------------------------------------------------------------------ 0x16f24 */

static void s1_integrate(s1_car_state *c)
{
    const double dt = g_step, roll = s1_tilt(-c->roll);

    if (c->yaw < 0.0f)    c->yaw = (float)(c->yaw + S1_TURN);
    if (c->yaw > S1_TURN) c->yaw = (float)(c->yaw - S1_TURN);
    c->speed_was = c->speed;                     /* 0x15bec */
    c->lamps = (c->brake == 0.0f ? 0x4000 : 0) | (c->speed <= 4000.0f ? 0x2000 : 0);       /* 0x173a9 */

    if (!c->crashed && !c->launch && c->pace_to > 0.0f) s1_approach(&c->pace, c->pace_to, 0x58);      /* 0x16fdf */
    /* forward: straight on, or along the circle the steering routine worked out */
    if (c->crashed || c->launch) {
        s1_move(&c->x, sin(c->yaw) * c->speed * dt);
        s1_move(&c->y, -(cos(c->yaw) * c->speed * dt));
    } else if (c->steer == 0.0f) {
        const double flat = cos(s1_tilt(c->pitch));
        const float dx = (float)(sin(c->yaw) * flat), dy = (float)(cos(c->yaw) * -flat);
        s1_move(&c->x, (double)dx * c->speed * dt * c->pace);
        s1_move(&c->y, (double)dy * c->speed * dt * c->pace);
    } else {
        s1_move(&c->x, fabs(cos(roll)) * c->arc_x * c->pace);
        s1_move(&c->y, fabs(cos(roll)) * c->arc_y * c->pace);
    }

    /* shoved off a wall */
    s1_move(&c->x, (double)c->shove_x * c->shove * dt);
    s1_move(&c->y, (double)c->shove_y * c->shove * dt);
    c->yaw_rate = (float)((double)s1_damp(80) * c->yaw_rate);
    c->yaw = (float)(c->yaw_rate * dt + c->yaw);
    c->shove = (float)((double)s1_damp(91) * c->shove);
    if (fabsf(c->shove) < 250.0f) c->shove = 0.0f;

    /*
     * Running wide in a skid (0x172d8): the car is moved along (sin, -cos) of
     * heading - 90 degrees by the slide speed.  The game sets that direction
     * when the slide starts (0x17f4d) and keeps it; the slide speed is never
     * negative (see the skid routine), so there is one direction only.
     */
    const double k = s1_sqrt0(fabs(cos(roll)) * 2.0) * dt;
    s1_move(&c->x, k * ((double)c->slide * c->slide_dx));
    s1_move(&c->y, k * ((double)c->slide * c->slide_dy));
}

/* 0x16c90: glancing a wall scrubs speed by how squarely it was hit.
   `side` is (front-right corner out) - (front-left corner out): the game turns
   the nose with exactly that, so a hit with the tail alone does not steer. */
/* 0x16d0b: a crash when the speed, by how far the car is turned from the road (a quarter turn = 1), is too much */
int s1_drive_wall_crash(const s1_car_state *c, float road_angle)
{
    float off = (float)fabs((double)c->yaw - road_angle);
    while (off > S1_HALF) off = (float)((double)off - S1_HALF);
    if (off > S1_QUARTER) off = (float)((double)S1_HALF - off);
    off = (float)((double)off / S1_QUARTER);
    return (double)c->speed * off > c->k_wall;
}

void s1_drive_hit_wall(s1_car_state *c, float push_x, float push_y, float side,
                    float wall_angle)
{
    const float len = (float)sqrt((double)push_x * push_x + (double)push_y * push_y);
    if (len < 1e-3f) return;
    /* how squarely the wall was hit: |sin(heading + wall angle)| (0x16cec) */
    const float square = (float)fabs(sin((double)c->yaw + wall_angle));
    c->shove_x = (float)((double)push_x / len);
    c->shove_y = (float)((double)push_y / len);
    /* 0x16df4: square^4 * speed * 2 + 2000, at most 5000 -- so a glancing
       scrape gets little more than the flat 2000, and only a square hit the
       full shove */
    c->shove = (float)(pow(square, 4.0) * (c->speed * 2.0) + 2000.0);
    if (c->shove > 5000.0f) c->shove = 5000.0f;
    c->speed = (float)(c->speed - c->speed * 0.9 * square);
    if (c->speed <= 0.0f) c->speed = 0.0f;
    c->yaw_rate = (float)((double)side * square * 5.0);        /* the nose is turned along the wall */
    c->lock = 0.0f;
    c->slip = 0.0f;
    c->slide_want = 0.0f;
    if (!c->spin) c->drift = 0.0f;
}

void s1_drive_step(s1_car_state *c, const s1_drive_input *in)
{
    s1_integrate(c);
    s1_engine(c, in);
    s1_pedals(c, in);
    s1_steering(c, in);
}
