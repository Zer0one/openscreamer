/* A race drawn between two of its steps (common/between.h): the way of every value is the short
   one, a car at rest stays as it is to the last bit, and what the step made comes back.  No game data. */
#include <stdio.h>
#include <string.h>

#include "common/between.h"
#include "common/draw.h"
#include "common/maths.h"
#include "common/view.h"
#include "engine/state.h"

scene_object g_car[MAX_CARS];
int g_ncar;
#define PI 3.14159265f
float wrap_pi(float a)
{
    while (a > PI) a -= 2.0f * PI;
    while (a < -PI) a += 2.0f * PI;
    return a;
}
void os_state_bytes(os_state *io, void *at, size_t bytes) { (void)io; (void)at; (void)bytes; }

static int g_bad;
static void near_to(const char *what, float is, float wanted)
{
    const float off = wrap_pi(is - wanted);
    if (off > 1e-4f || off < -1e-4f) { printf("%s: %g, not %g\n", what, (double)is, (double)wanted); g_bad++; }
}

/* each turn of a car from just over 0 to just under a whole turn: Rally's angles are never less than 0 */
static void turns(void)
{
    for (int k = 0; k < 10; k++) {
        car_pose pose = { 0 };
        float *const at[10] = { &pose.steer, &pose.body_pitch, &pose.body_roll, &pose.spin, &pose.wheel_spin[0], &pose.wheel_spin[3],
                                &g_car[0].yaw, &g_car[0].pitch, &g_car[0].roll, &pose.wheel_spin[1] };
        static const char *const name[10] = { "steer", "body pitch", "body roll", "spin", "wheel 0", "wheel 3", "yaw", "pitch", "roll", "wheel 1" };
        g_car[0].pose = &pose;
        *at[k] = 0.02f;
        between_keep(NULL, 0);
        *at[k] = 2.0f * PI - 0.02f;
        between_show(0.5f);
        const car_pose *p = g_car[0].pose;
        const float shown[10] = { p->steer, p->body_pitch, p->body_roll, p->spin, p->wheel_spin[0], p->wheel_spin[3],
                                  g_car[0].yaw, g_car[0].pitch, g_car[0].roll, p->wheel_spin[1] };
        near_to(name[k], shown[k], 0.0f);
        between_back();
        if (g_car[0].pose != &pose || *at[k] != 2.0f * PI - 0.02f) { printf("%s: the step's own did not come back\n", name[k]); g_bad++; }
        g_car[0].yaw = g_car[0].pitch = g_car[0].roll = 0.0f;
    }
}

static void at_rest(void)
{
    car_pose pose = { .steer = 0.1f, .body_pitch = 6.2799f, .body_roll = 0.0031f, .body_drop = 7.3f, .wheel_in = { 1.1f, 2.2f, 3.3f, 4.4f },
                      .spin = 1.7f, .wheel_spin = { 0.3f, 6.1f, 2.9f, 4.4f }, .env_scroll = 77.0f, .env_u = 3.0f };
    g_car[0].x = 12345.6f; g_car[0].y = -987.6f; g_car[0].z = 33.3f; g_car[0].yaw = 6.1f; g_car[0].pitch = 0.2f; g_car[0].roll = 6.28f;
    g_car[0].pose = &pose;
    const scene_object stood = g_car[0];
    between_keep(NULL, 0);
    for (int i = 1; i <= 6; i++) {
        between_show((float)i / 6.0f);
        if (memcmp(&stood.x, &g_car[0].x, 6 * sizeof(float)) || memcmp(&pose, g_car[0].pose, sizeof pose)) { printf("a car at rest moved at %d/6\n", i); g_bad++; }
        between_back();
    }
}

int main(void)
{
    static const mesh model;
    g_ncar = 1;
    g_car[0].m = &model;
    turns();
    at_rest();
    if (!g_bad) puts("between: fine");
    return g_bad != 0;
}
