/*
 * between.c - a race drawn between two of its steps (between.h).
 */

#include <string.h>

#include "common/between.h"
#include "common/draw.h"
#include "common/maths.h"
#include "common/view.h"
#include "engine/state.h"

enum { POSES = 16, POSE_VALUES = 15 };
#define FAR_OFF 2500.0f     /* further than anything moves in 1/50 s: the fastest car does 600 */

typedef struct { int there, phase; float at[3], turn[3]; } object_kept;

/* before the last step */
static struct {
    int         objects, view_there, shot;
    camera      view;
    object_kept object[MAX_CARS];
    float       pose[POSES][POSE_VALUES];
} kept;

/* what the step made of them, while a picture has them on the way */
static struct {
    int             objects;
    float           place[MAX_CARS][6];
    const car_pose *pose[POSES];
} between_now;
static car_pose between_shown[POSES];

static float way(float a, float b, float part)  { return a + (b - a) * part; }
static float turn(float a, float b, float part) { return b - wrap_pi(b - a) * (1.0f - part); }

static void pose_values(const car_pose *p, float v[POSE_VALUES])
{
    v[0] = p->steer; v[1] = p->body_pitch; v[2] = p->body_roll; v[3] = p->body_drop;
    memcpy(v + 4, p->wheel_in, sizeof p->wheel_in);
    v[8] = p->spin; memcpy(v + 9, p->wheel_spin, sizeof p->wheel_spin);
    v[13] = p->env_scroll; v[14] = p->env_u;
}

static void pose_between(car_pose *p, const float before[POSE_VALUES], float part)
{
    float v[POSE_VALUES];
    pose_values(p, v);
    for (int k = 0; k < 13; k++)                        /* (Rally's body turns are 0 to a whole turn: a nose just down is just under one) */
        v[k] = k < 3 || k >= 8 ? turn(before[k], v[k], part) : way(before[k], v[k], part);
    for (int k = 13; k < 15; k++) {                     /* (texels, round at 256) */
        const float by = v[k] - before[k];
        v[k] = fmodf(v[k] - (by - 256.0f * roundf(by / 256.0f)) * (1.0f - part) + 256.0f, 256.0f);
    }
    p->steer = v[0]; p->body_pitch = v[1]; p->body_roll = v[2]; p->body_drop = v[3];
    memcpy(p->wheel_in, v + 4, sizeof p->wheel_in);
    p->spin = v[8]; memcpy(p->wheel_spin, v + 9, sizeof p->wheel_spin);
    p->env_scroll = v[13]; p->env_u = v[14];
}

void between_keep(const camera *view, int shot)
{
    int poses = 0;
    kept.objects = g_ncar;
    kept.view_there = view != NULL;
    kept.shot = shot;
    if (view) kept.view = *view;
    for (int i = 0; i < g_ncar; i++) {
        const scene_object *o = &g_car[i];
        kept.object[i] = (object_kept){ o->m != NULL, o->phase, { o->x, o->y, o->z }, { o->yaw, o->pitch, o->roll } };
        if (o->pose && poses < POSES) pose_values(o->pose, kept.pose[poses++]);
    }
}

void between_cut(void) { kept.objects = kept.view_there = 0; }

void between_flight(int shot) { kept.shot = shot; }

void between_show(float part)
{
    int poses = 0;
    between_now.objects = kept.objects == g_ncar ? g_ncar : 0;
    for (int i = 0; i < between_now.objects; i++) {
        scene_object *o = &g_car[i];
        const object_kept *b = &kept.object[i];
        const int pose = o->pose && poses < POSES ? poses++ : -1;
        memcpy(between_now.place[i], &o->x, sizeof between_now.place[i]);
        if (pose >= 0) between_now.pose[pose] = o->pose;
        if (!o->m || !b->there || (o->sprite && o->phase < b->phase)) continue;
        if (fabsf(o->x - b->at[0]) > FAR_OFF || fabsf(o->y - b->at[1]) > FAR_OFF || fabsf(o->z - b->at[2]) > FAR_OFF) continue;
        o->x = way(b->at[0], o->x, part); o->y = way(b->at[1], o->y, part); o->z = way(b->at[2], o->z, part);
        o->yaw = turn(b->turn[0], o->yaw, part);
        o->pitch = turn(b->turn[1], o->pitch, part);
        o->roll = turn(b->turn[2], o->roll, part);
        if (pose < 0) continue;
        between_shown[pose] = *o->pose;
        pose_between(&between_shown[pose], kept.pose[pose], part);
        o->pose = &between_shown[pose];
    }
}

void between_back(void)
{
    int poses = 0;
    for (int i = 0; i < between_now.objects; i++) {
        scene_object *o = &g_car[i];
        memcpy(&o->x, between_now.place[i], sizeof between_now.place[i]);
        if (o->pose && poses < POSES) o->pose = between_now.pose[poses++];
    }
    between_now.objects = 0;
}

camera between_view(const camera *to, int shot, float part)
{
    camera c = *to;
    const camera *b = &kept.view;
    if (!kept.view_there || kept.shot != shot) return c;
    c.x = way(b->x, c.x, part); c.y = way(b->y, c.y, part); c.z = way(b->z, c.z, part);
    c.yaw = turn(b->yaw, c.yaw, part); c.pitch = turn(b->pitch, c.pitch, part); c.roll = turn(b->roll, c.roll, part);
    return c;
}

/* THE STATE (engine/state.h): a state loaded in the middle of a way goes on along it */
void between_state_list(os_state *io) { os_state_var(io, kept); }
