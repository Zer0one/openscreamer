/* The CONTROLS page's table: changing places, the file, and whose controller is whose. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "engine/keys.h"
#include "host/control_choice.h"

/* two games: gear up is Alt in one and the right Shift in the other, the rest is the same */
static int keys(int player, int control, int code)
{
    static const int own[2][6] = { { OS_KEY_UP, OS_KEY_DOWN, OS_KEY_LEFT, OS_KEY_RIGHT, 0, OS_KEY_LCTRL }, { 'w', 'x', 'a', 'd', '2', '1' } };
    if (player == 0 && control == 4) return code == OS_KEY_LALT || code == OS_KEY_RSHIFT;
    return own[player][control] == code ? 2 : 0;
}
static int inputs(int player, int control, int code)
{
    (void)player;
    return control == 0 ? code == OS_PAD_A || code == OS_PAD_RT : control == 4 && code == OS_PAD_RB ? 2 : 0;
}

static void file(void)
{
    static const char path[] = "control_choice_test.controls";
    control_choice a, b;
    choice_reset(&a);
    assert(choice_save(&a, path));                           /* nothing chosen: no file */
    FILE *f = fopen(path, "r");
    assert(!f);
    choice_set(&a, 0, 0, 1, OS_KEY_UP, keys);
    choice_set(&a, 0, 1, 2, '=', keys);
    choice_set(&a, 1, 1, 5, OS_PAD_RS_DOWN, inputs);
    a.which[0] = CHOICE_PAD_NONE;
    a.which[1] = CHOICE_PAD_GIVEN;
    strcpy(a.device[1].kind, "0300"); strcpy(a.device[1].name, "A Pad = with, signs");
    assert(choice_save(&a, path));
    choice_load(&b, path);
    assert(!memcmp(&a, &b, sizeof a));
    /* what cannot be is left as the original has it */
    f = fopen(path, "w");
    fputs("player3.left.key=A\nplayer1.left.key=NO KEY\nplayer1.brake.key=F1\nplayer1.fly.key=A\nplayer2.left.pad=X\n"
          "player1.right.key=@player9.left\nplayer1.gear_up.key=PAGE UP\nplayer1.controller=\nrubbish\n", f);
    fclose(f);
    choice_load(&b, path);
    choice_reset(&a);
    a.key[0][4] = OS_KEY_PAGEUP;
    assert(!memcmp(&a, &b, sizeof a));
    choice_reset(&a);
    assert(choice_save(&a, path) && !fopen(path, "r"));      /* and gone again */
}

static void share(void)
{
    control_device d[3] = { { "a", "1", "" }, { "b", "", "" }, { "a", "2", "" } };
    const int none[2] = { -1, -1 }, crossed[2] = { 1, 0 };
    int whose[2];
    control_choice c;
    choice_reset(&c);
    choice_share(&c, d, 3, 1, none, whose);
    assert(whose[0] == 0 && whose[1] == -1);
    choice_share(&c, d, 3, 2, crossed, whose);               /* the automatic ones keep theirs */
    assert(whose[0] == 1 && whose[1] == 0);
    c.which[1] = CHOICE_PAD_GIVEN; c.device[1] = d[2];
    choice_share(&c, d, 3, 2, none, whose);                  /* the very one, wherever it is in the order */
    assert(whose[0] == 0 && whose[1] == 2);
    control_device other[2] = { d[2], d[1] };
    choice_share(&c, other, 2, 2, none, whose);
    assert(whose[0] == 1 && whose[1] == 0);
    choice_share(&c, other, 1, 1, none, whose);              /* alone at the machine: the second's is nobody's */
    assert(whose[0] == 0);
    choice_share(&c, other, 1, 2, none, whose);             /* and his when he comes */
    assert(whose[0] == -1 && whose[1] == 0);
    choice_share(&c, d, 2, 2, none, whose);                  /* the same kind, when that one is not there */
    assert(whose[0] == 1 && whose[1] == 0);
    choice_share(&c, d + 1, 1, 2, none, whose);
    assert(whose[0] == 0 && whose[1] == -1);
    c.which[0] = CHOICE_PAD_NONE;
    choice_share(&c, d, 3, 2, none, whose);
    assert(whose[0] == -1 && whose[1] == 2);
}

int main(void)
{
    control_choice c;
    choice_reset(&c);
    assert(!choice_touched(&c, 0) && !choice_touched(&c, 1));
    assert(choice_set(&c, 0, 0, 0, OS_KEY_UP, keys) == -1 && !choice_touched(&c, 0));
    /* a key of the other player's */
    assert(choice_set(&c, 0, 0, 0, 'w', keys) == 6 && c.key[0][0] == 'w' && c.key[1][0] == CHOICE_ORIGINAL(0, 0));
    /* and back: the first has his own again, the second takes the key itself */
    assert(choice_set(&c, 0, 1, 0, 'w', keys) == 0 && c.key[1][0] == 'w' && c.key[0][0] == CHOICE_ORIGINAL(0, 0));
    assert(!choice_touched(&c, 0) && choice_touched(&c, 1));
    /* where the games do not agree, either's key is in use */
    choice_reset(&c);
    assert(choice_set(&c, 0, 0, 4, OS_KEY_LALT, keys) == -1 && c.key[0][4] == OS_KEY_LALT);
    assert(choice_set(&c, 0, 0, 5, OS_KEY_RSHIFT, keys) == -1);
    choice_reset(&c);
    assert(choice_set(&c, 0, 0, 5, OS_KEY_RSHIFT, keys) == 4 && c.key[0][4] == CHOICE_ORIGINAL(0, 5));
    /* a controller's inputs are each player's own; one of an original's two is a choice */
    assert(choice_set(&c, 1, 1, 1, OS_PAD_A, inputs) == 6 && c.pad[1][0] == CHOICE_ORIGINAL(1, 1) && c.pad[0][0] == CHOICE_ORIGINAL(0, 0));
    assert(choice_set(&c, 1, 0, 0, OS_PAD_A, inputs) == -1 && c.pad[0][0] == OS_PAD_A);
    assert(choice_set(&c, 1, 0, 4, OS_PAD_RB, inputs) == -1 && c.pad[0][4] == CHOICE_ORIGINAL(0, 4));

    assert(choice_key_reserved(OS_KEY_F12) && choice_key_reserved('c') && !choice_key_reserved('b') && !choice_key_reserved(OS_KEY_KP_0));
    assert(!strcmp(choice_key_name('w'), "W") && !choice_key_name(OS_KEY_OTHER) && !choice_key_name(OS_KEY_NONE));
    for (int k = 1; k < OS_KEY_OTHER; k++) assert(!choice_key_name(k) || strlen(choice_key_name(k)) <= 7);
    for (int i = 1; i < OS_PAD_INPUTS; i++) assert(strlen(choice_pad_name(i)) <= 7);
    file();
    share();
    return 0;
}
