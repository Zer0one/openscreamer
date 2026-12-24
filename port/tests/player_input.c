/* What a player's controls become, and that two players keep nothing in common. */
#include <assert.h>
#include <string.h>
#include "../src/player_input.h"

int main(void)
{
    player_input me[2] = { 0 };
    controls_state a, b;
    player_sample up = { .held = { 1, 0, 0, 0, 1, 0 } }, none = { 0 };
    player_sample stick = { .stick = 512, .gas = 1023, .stop = 341 }, left = { .held = { 0, 1, 1, 0, 0, 0 }, .stick = 512 };

    assert(player_axis(0) == 0 && player_axis(32767) == 0x3ff && player_axis(-32768) == -0x3ff);
    assert(player_axis(3267) == 0 && player_axis(3268) == 0x66 && player_axis(-3268) == -0x66);

    /* one gear a press, each player's own */
    player_step(&me[0], &up, &a);
    assert(a.shift == 1 && a.up_held && a.throttle == 1.0f && !a.steer_analog);
    player_step(&me[1], &none, &b);
    assert(b.shift == 0 && !b.up_held);
    player_step(&me[0], &up, &a);
    player_step(&me[1], &up, &b);
    assert(a.shift == 0 && a.up_held && b.shift == 1);
    player_step(&me[0], &none, &a);
    player_step(&me[0], &up, &a);
    assert(a.shift == 1);

    /* the stick is the steering until a key takes it, and stays so in the middle */
    player_step(&me[1], &stick, &b);
    assert(b.steer_analog && b.steer == -0.5f && b.throttle == 1.0f && b.brake_analog && b.brake == 341 / 1023.0f);
    player_step(&me[1], &none, &b);
    assert(b.steer_analog && b.steer == 0.0f);
    player_step(&me[0], &none, &a);
    assert(!a.steer_analog);
    player_step(&me[1], &left, &b);
    assert(!b.steer_analog && b.steer == 1023 / 1024.0f && b.steer_switches[0] && !b.steer_switches[1] && !b.brake_analog && b.brake == 1.0f);
    return 0;
}
