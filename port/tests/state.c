/* state.c - engine/state.h: a block written and read back, and every way a block is refused */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/state.h"

static int g_a = 1, g_b[5] = { 1, 2, 3, 4, 5 };
static struct { char c; double d; } g_s = { 'x', 2.5 };
static const char *g_text = "one";              /* an address: written as a number */
static const char *const texts[] = { "one", "two", "three" };
static int g_grown;                             /* 1: the second list is longer than it was */

static void first(os_state *io)
{
    os_state_var(io, g_a);
    os_state_var(io, g_b);
}

static void second(os_state *io)
{
    int32_t n = 0;
    while (texts[n] != g_text) n++;
    os_state_var(io, g_s);
    os_state_number(io, &n);
    if (os_state_reading(io)) g_text = texts[n % 3];
    if (g_grown) os_state_var(io, g_a);
}

static const os_state_piece pieces[] = { { "first", first }, { "second", second }, { NULL, NULL } };
static const os_state_piece renamed[] = { { "first", first }, { "other", second }, { NULL, NULL } };

/* ---- addresses: the same things at two places, as in two runs of the program ---- */
typedef struct { int n; } row;
typedef struct chip { int reg; struct chip *self; int *inside; int cells[4]; } chip;
static struct world {
    row   table[4];
    char  file[64];
    chip  model;
    int  *block;                /* 3 numbers, or nothing */
    char  text[16];
    struct part { int lap; const char *given; int place; } part;        /* a record with a thing its beginning gives it */
    row  *at_row;               /* a row of the table, or none */
    char *at_place;             /* a place in the file */
} worlds[2], *W = &worlds[0];
static int g_numbers[2][3];

static void places(os_state *io)
{
    static const size_t in_chip[] = { offsetof(chip, self), offsetof(chip, inside) };
    os_state_row(io, &W->at_row, W->table, sizeof W->table[0], 4);
    os_state_place(io, &W->at_place, W->file, sizeof W->file);
    os_state_self(io, &W->model, sizeof W->model, in_chip, 2);
    static const size_t in_part[] = { offsetof(struct part, given) };
    os_state_outside(io, &W->part, sizeof W->part, in_part, 1);
    os_state_block(io, W->block, sizeof g_numbers[0]);
    os_state_text(io, W->text, sizeof W->text);
}
static const os_state_piece with_places[] = { { "places", places }, { NULL, NULL } };

static uint32_t g_pixels[64], *g_picture;
static void planes(os_state *io) { os_state_planes(io, g_picture, 64, sizeof g_pixels[0]); }
static const os_state_piece with_planes[] = { { "planes", planes }, { NULL, NULL } };

static void world_set(int which)
{
    W = &worlds[which];
    memset(W, 0, sizeof *W);
    W->at_row = &W->table[2];
    W->at_place = W->file + 40;
    W->model.reg = 5; W->model.self = &W->model; W->model.inside = &W->model.cells[3];
    W->block = g_numbers[which];
    g_numbers[which][0] = 10; g_numbers[which][1] = 20; g_numbers[which][2] = 30;
    W->part.lap = 3; W->part.given = which ? "the second run's" : "the first run's"; W->part.place = 2;
    strcpy(W->text, "abc");
    memset(W->text + 4, which ? 0x11 : 0x77, sizeof W->text - 4);        /* what lies after a text's end is nobody's */
}

static int fails;
#define CHECK(what) do { if (!(what)) { printf("FAILED line %d: %s\n", __LINE__, #what); fails++; } } while (0)

static void change(void)
{
    g_a = 7; g_b[2] = 99; g_s.d = -1.0; g_text = texts[2];
}
static int changed(void) { return g_a == 7 && g_b[2] == 99 && g_s.d == -1.0 && g_text == texts[2]; }
static int as_saved(void) { return g_a == 1 && g_b[2] == 3 && g_s.d == 2.5 && g_s.c == 'x' && g_text == texts[0]; }

int main(void)
{
    const os_state_whose whose = { 1, 2, 0x1234567890abcdefull };
    const size_t size = os_state_size(pieces);
    unsigned char *block = malloc(size), *other = malloc(size);
    CHECK(size % 8 == 0 && size > 64);
    CHECK(!os_state_write(pieces, &whose, block, size - 8));    /* not the size that was told */
    memset(block, 0xa5, size);
    CHECK(os_state_write(pieces, &whose, block, size));
    memset(other, 0x5a, size);
    CHECK(os_state_write(pieces, &whose, other, size));
    CHECK(!memcmp(block, other, size));                          /* no byte is left as it was */

    change();
    CHECK(os_state_read(pieces, &whose, block, size) && as_saved());
    CHECK(os_state_refused()[0] == 0);

    /* each refusal leaves the variables as they are, and says why */
    #define REFUSED(...) do { change(); CHECK(!(__VA_ARGS__)); CHECK(changed()); CHECK(os_state_refused()[0] != 0); } while (0)
    REFUSED(os_state_read(pieces, &whose, block, size - 8));                    /* cut short */
    REFUSED(os_state_read(pieces, &whose, block, 16));
    REFUSED(os_state_read(pieces, &whose, NULL, 0));
    for (size_t at = 0; at < size; at += 5) {                                   /* a byte damaged, anywhere */
        memcpy(other, block, size);
        other[at] ^= 0x10;
        REFUSED(os_state_read(pieces, &whose, other, size));
    }
    os_state_whose who = whose;
    who.game = 2;        REFUSED(os_state_read(pieces, &who, block, size)); who = whose;
    who.edition = 3;     REFUSED(os_state_read(pieces, &who, block, size)); who = whose;
    who.content ^= 1;    REFUSED(os_state_read(pieces, &who, block, size));
    REFUSED(os_state_read(renamed, &whose, block, size));                       /* a piece of another name */
    CHECK(strstr(os_state_refused(), "other") != NULL);
    g_grown = 1;                                                                /* a list that is longer now */
    REFUSED(os_state_read(pieces, &whose, block, size));
    g_grown = 0;
    memset(other, 0, size);
    REFUSED(os_state_read(pieces, &whose, other, size));                        /* not a state at all */

    change();
    CHECK(os_state_fits(pieces, &whose, block, size) && changed());             /* looking touches nothing */
    CHECK(os_state_read(pieces, &whose, block, size) && as_saved());
    free(block); free(other);

    /* the same things at another place give the same block, and a block gives them back there */
    {
        const size_t n = os_state_size(with_places);
        unsigned char *one = malloc(n), *two = malloc(n);
        world_set(0); CHECK(os_state_write(with_places, &whose, one, n));
        world_set(1); CHECK(os_state_write(with_places, &whose, two, n));
        CHECK(!memcmp(one, two, n));
        W->at_row = NULL; W->at_place = W->file; W->model.self = NULL; W->model.inside = NULL; W->model.reg = 0;
        g_numbers[1][1] = -1; strcpy(W->text, "zzzzzz");
        const char *const given = W->part.given;
        W->part.lap = 9; W->part.place = 0;
        CHECK(os_state_read(with_places, &whose, one, n));
        CHECK(W->part.lap == 3 && W->part.place == 2 && W->part.given == given);     /* what the beginning gave stays */
        CHECK(W->at_row == &W->table[2] && W->at_place == W->file + 40);
        CHECK(W->model.reg == 5 && W->model.self == &W->model && W->model.inside == &W->model.cells[3]);
        CHECK(g_numbers[1][1] == 20 && !strcmp(W->text, "abc"));
        /* an address that names nothing in its table, and a block that is not there */
        W->at_row = (row *)g_numbers; W->block = NULL;
        CHECK(os_state_write(with_places, &whose, two, n));
        W->at_row = &W->table[1]; W->block = g_numbers[1]; g_numbers[1][2] = 77;
        CHECK(os_state_read(with_places, &whose, two, n));
        CHECK(W->at_row == NULL && g_numbers[1][2] == 0);
        free(one); free(two);
    }
    /* numbers written byte place by byte place: the same numbers back, and where only their low
       bytes differ, two states differ in one stretch */
    {
        const size_t n = os_state_size(with_planes);
        unsigned char *one = malloc(n), *two = malloc(n);
        for (int i = 0; i < 64; i++) g_pixels[i] = 0x01020300u + (uint32_t)i;
        g_picture = g_pixels;
        CHECK(os_state_write(with_planes, &whose, one, n));
        for (int i = 0; i < 64; i++) g_pixels[i] ^= 0x55;
        CHECK(os_state_write(with_planes, &whose, two, n));
        size_t first = n, last = 0, differ = 0;
        for (size_t i = os_state_head_size(); i < n; i++) if (one[i] != two[i]) { if (first == n) first = i; last = i; differ++; }
        CHECK(differ == 64 && last - first == 63);              /* (the pixels' low bytes, side by side) */
        memset(g_pixels, 0, sizeof g_pixels);
        CHECK(os_state_read(with_planes, &whose, one, n));
        CHECK(g_pixels[0] == 0x01020300u && g_pixels[63] == 0x0102033fu);
        g_picture = NULL;                                       /* nothing there: zeros, and nothing is set */
        CHECK(os_state_write(with_planes, &whose, two, n));
        g_picture = g_pixels;
        CHECK(os_state_read(with_planes, &whose, two, n) && g_pixels[5] == 0);
        free(one); free(two);
    }
    printf(fails ? "state: %d checks failed\n" : "state: ok\n", fails);
    return fails != 0;
}
