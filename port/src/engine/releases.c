/*
 * releases.c - the table of the games' releases (releases.h).
 *
 * The sums are the program's own, taken from each disc's files; a row for files the table does
 * not know is printed by the program started on them.
 */
#include <stddef.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/releases.h"

/* The containers that differ between two releases of a game, in the order of a row's sums. */
static const char *const telling_s1[] = { "LOCAL", "SOUND", "GRAF", "MAP5L", NULL };
static const char *const telling_s2[] = { "GAME", "LOCAL", "MAP4", "GAME1", "GRAF1", NULL };
static const char *const telling_sr[] = { "LOCAL", "GAME1", "GAME2", "GRAF2", "MENU11", NULL };

/* The first row of a game is the one taken where nothing chooses another.  Two discs on a row
   have the same game files to the byte (their music may differ: that is the disc's, not the row's:
   `pressings` below). */
static const os_release releases[] = {
    { OS_GAME_SCREAMER, "s1-europe", "Europe", "Screamer (Europe); Screamer (Europe) (Rerelease)", "en", OS_PROGRAM_ONLY, 0x2f9be71193d26356ull,
      { 0xd4c56d0af9cef413ull, 0xb155b3ca025fe8a8ull, 0xf64a498293ebd0feull, 0x8ac4eb239267a841ull } },
    { OS_GAME_SCREAMER, "s1-europe-rev1", "Europe (Rev 1)", "Screamer (Europe) (Rev 1)", "en", OS_PROGRAM_ONLY, 0x2a056e26923c4168ull,
      { 0xd4c56d0af9cef413ull, 0xce7fff9832e7b304ull, 0xf64a498293ebd0feull, 0x8ac4eb239267a841ull } },
    { OS_GAME_SCREAMER, "s1-italy", "Italy", "Screamer (Italy)", "it", OS_PROGRAM_ONLY, 0x1e16649c52f95218ull,
      { 0x303e5f09642ff398ull, 0xce7fff9832e7b304ull, 0xf64a498293ebd0feull, 0x8ac4eb239267a841ull } },
    { OS_GAME_SCREAMER, "s1-usa", "USA", "Screamer (USA)", "en", OS_PROGRAM_ONLY, 0x3b539a142d871c8aull,
      { 0xd4c56d0af9cef413ull, 0xce7fff9832e7b304ull, 0x223a129b9977b660ull, 0x599213b2a93c4d1bull } },
    { OS_GAME_SCREAMER2, "s2-europe", "Europe", "Screamer 2 (Europe)", "en", OS_S2_PROGRAM_A, 0xeeaff30d2a654d43ull,
      { 0x5e499823d01e8e30ull, 0x377803a672195b36ull, 0x43d753aeb393885bull, 0x667d9a15c7e1bbd5ull, 0x4d7dff856b67d9c7ull } },
    { OS_GAME_SCREAMER2, "s2-italy", "Italy", "Screamer 2 (Italy)", "it", OS_S2_PROGRAM_A, 0xf4deace5506db19eull,
      { 0x5e499823d01e8e30ull, 0xe3fb81f71cacf4dcull, 0x43d753aeb393885bull, 0x2f549476b2c5f757ull, 0x25177d0954f206e5ull } },
    { OS_GAME_SCREAMER2, "s2-europe-rerelease", "Europe (Rerelease)", "Screamer 2 (Europe) (Rerelease); Screamer 2 (Europe) (Sold Out Software)", "en", OS_S2_PROGRAM_B, 0x181e7dfbf49c3583ull,
      { 0x28c673a3cbf14aa4ull, 0xd2e4e41ba53f6af7ull, 0xfa22ab662679d714ull, 0x667d9a15c7e1bbd5ull, 0x4d7dff856b67d9c7ull } },
    { OS_GAME_SCREAMER2, "s2-poland", "Poland", "Screamer 2 (Poland)", "pl", OS_S2_PROGRAM_B, 0xd876b949ca784dd3ull,
      { 0x28c673a3cbf14aa4ull, 0x797f7c9b798957ffull, 0xfa22ab662679d714ull, 0xfabc59e6c65d5d40ull, 0x4d8df91d548e02e4ull } },
    { OS_GAME_SCREAMER2, "s2-usa", "USA", "Screamer 2 (USA); Screamer 2 (Brazil) (Covermount)", "en", OS_S2_PROGRAM_B, 0xd56e9d115b71f0c3ull,
      { 0x6be8a923c4829a0eull, 0x44e80d2f38b4e331ull, 0xfa22ab662679d714ull, 0x667d9a15c7e1bbd5ull, 0x4d7dff856b67d9c7ull } },
    { OS_GAME_RALLY, "sr-europe", "Europe", "Screamer Rally (Europe)", "en", OS_PROGRAM_ONLY, 0x6045a48f8937d97dull,
      { 0x2045f59cc5e2cfbaull, 0x94f5dff2333aebd2ull, 0x27187a3cfe1de98dull, 0xa89e7aa6f6e07b76ull, 0x09d1c7eb0b6fcbbfull } },
    { OS_GAME_RALLY, "sr-italy", "Italy", "Screamer Rally (Italy) (Covermount)", "it", OS_PROGRAM_ONLY, 0x9632f0c7da1e8ca6ull,
      { 0x303f3d0ab862f1c9ull, 0xd4d2d6ffdb539889ull, 0xe43e459607c4511aull, 0x52cc3158423042b8ull, 0x3da9f1a240e1a248ull } },
#ifdef OS_RELEASES_TEST_ROWS
    OS_RELEASES_TEST_ROWS       /* (the discs a test makes: tests/pack.c takes this file in with its own rows after the table's) */
#endif
    { 0, NULL, NULL, NULL, NULL, 0, 0, { 0 } }
};

/*
 * The discs, each under the row of its files.  The sums are of the tracks' lengths as the
 * program reads them from an image (the same in every form of the same disc).
 *
 * WHICH DISCS SHARE A VERSION was measured on the samples of every track, each pair set side by
 * side at the shift that fits it best:
 *   Screamer (Europe) / (Europe) (Rerelease)       the same samples in all seven tracks; each
 *       track begins 0.010 to 0.022 s later on the second, which has two seconds more silence
 *       a track.  One version.
 *   Screamer 2 (USA) / (Brazil) (Covermount)       the same samples in all eight tracks, the
 *       whole disc 659 frames (0.015 s) later on the second; one sample of one track differs.
 *       Their tracks have the same lengths, so the two cannot be told apart, and need not be.
 *       One version.
 *   Screamer 2 (Europe) (Rerelease) / (Europe) (Sold Out Software)      the same recordings, not
 *       the same samples: in four tracks one to three places where 36 to 397 samples (1 to 9
 *       thousandths of a second) are missing or twice on one of the two, in the other four 50 to
 *       195 frames that differ.  Neither silence nor level: two versions.
 */
static const os_pressing pressings[] = {
    { "s1-europe",           0xf3ce553c9bf2d76aull, "s1-europe",           "Europe",                      "Screamer (Europe)" },
    { "s1-europe",           0xd2905836511d8bbeull, "s1-europe",           "Europe (Rerelease)",          "Screamer (Europe) (Rerelease)" },
    { "s1-europe-rev1",      0x0310595a332c4ad1ull, "s1-europe-rev1",      "Europe (Rev 1)",              "Screamer (Europe) (Rev 1)" },
    { "s1-italy",            0x604e70dd91c395cfull, "s1-italy",            "Italy",                       "Screamer (Italy)" },
    { "s1-usa",              0x7203c4f3913886e8ull, "s1-usa",              "USA",                         "Screamer (USA)" },
    { "s2-europe",           0x53fdc4db1cb48ffdull, "s2-europe",           "Europe",                      "Screamer 2 (Europe)" },
    { "s2-italy",            0x53fdc4db1cb48ffdull, "s2-italy",            "Italy",                       "Screamer 2 (Italy)" },
    { "s2-europe-rerelease", 0x74a7a006b4c9a566ull, "s2-europe-rerelease", "Europe (Rerelease)",          "Screamer 2 (Europe) (Rerelease)" },
    { "s2-europe-rerelease", 0x05730d37481cfcffull, "s2-europe-soldout",   "Europe (Sold Out Software)",  "Screamer 2 (Europe) (Sold Out Software)" },
    { "s2-poland",           0xff2e98f33455c81bull, "s2-poland",           "Poland",                      "Screamer 2 (Poland)" },
    { "s2-usa",              0xaa97e1abff37793cull, "s2-usa",              "USA",                         "Screamer 2 (USA); Screamer 2 (Brazil) (Covermount)" },
    { "sr-europe",           0x24dc2b34135dcf6bull, "sr-europe",           "Europe",                      "Screamer Rally (Europe)" },
    { "sr-italy",            0xa95ffbfd6c93d32dull, "sr-italy",            "Italy",                       "Screamer Rally (Italy) (Covermount)" },
#ifdef OS_PRESSINGS_TEST_ROWS
    OS_PRESSINGS_TEST_ROWS
#endif
    { NULL, 0, NULL, NULL, NULL }
};

const os_pressing *os_pressing_next(const os_release *release, const os_pressing *after)
{
    if (!release) return NULL;
    for (const os_pressing *p = after ? after + 1 : pressings; p->release; p++) if (!strcmp(p->release, release->id)) return p;
    return NULL;
}

const os_pressing *os_pressing_of(const os_release *release, uint64_t toc)
{
    for (const os_pressing *p = os_pressing_next(release, NULL); p; p = os_pressing_next(release, p)) if (p->toc == toc) return p;
    return NULL;
}

const char *const *os_release_telling(int game)
{
    return game == OS_GAME_SCREAMER ? telling_s1 : game == OS_GAME_SCREAMER2 ? telling_s2 : game == OS_GAME_RALLY ? telling_sr : NULL;
}

const os_release *os_release_next(int game, const os_release *after)
{
    for (const os_release *r = after ? after + 1 : releases; r->id; r++) if (r->game == game) return r;
    return NULL;
}

const os_release *os_release_of(int game, uint64_t content)
{
    for (const os_release *r = os_release_next(game, NULL); r; r = os_release_next(game, r)) if (r->content == content) return r;
    return NULL;
}

const os_release *os_release_nearest(int game, const uint64_t *telling, int *same, int *of)
{
    const char *const *names = os_release_telling(game);
    const os_release *best = NULL;
    int most = -1, count = 0;
    while (names && names[count]) count++;
    for (const os_release *r = os_release_next(game, NULL); r; r = os_release_next(game, r)) {
        int n = 0;
        for (int i = 0; i < count; i++) n += r->telling[i] == telling[i];
        if (n > most) { most = n; best = r; }
    }
    if (same) *same = best ? most : 0;
    if (of) *of = count;
    return best;
}
