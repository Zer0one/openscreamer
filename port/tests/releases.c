/*
 * releases.c - a check of the table of releases (engine/releases.c) without a game: every row
 * can be found by its files and by nothing else, its folder's name is its own and says the game,
 * no two rows of a game have all their telling containers the same, and files of no row get the
 * nearest one.  And the Libretro core's Version options, which are written out in its table of
 * options, name the table's versions and no others, in the table's order.  No game data.
 */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "engine/content_profile.h"
#include "engine/releases.h"
#include "host/libretro/libretro_core_options.h"

int main(void)
{
    static const char *const letters[] = { "", "s1-", "s2-", "sr-" };
    int rows = 0, discs = 0;
    for (int game = OS_GAME_SCREAMER; game <= OS_GAME_RALLY; game++) {
        const char *const *names = os_release_telling(game);
        int count = 0, of = 0, same = 0;
        while (names[count]) count++;
        assert(count >= 1 && count <= OS_RELEASE_TELLING);
        assert(os_release_next(game, NULL));                    /* (a game has a release) */
        for (const os_release *r = os_release_next(game, NULL); r; r = os_release_next(game, r), rows++) {
            assert(r->game == game && r->content);
            assert(!strncmp(r->id, letters[game], 3) && strlen(r->id) < 40 && !strstr(r->id, "unknown"));
            assert(r->name[0] && r->discs[0] && strlen(r->language) == 2);
            assert((game == OS_GAME_SCREAMER2) == (r->program != OS_PROGRAM_ONLY));
            assert(os_release_of(game, r->content) == r);
            for (int other = OS_GAME_SCREAMER; other <= OS_GAME_RALLY; other++)
                assert(other == game || !os_release_of(other, r->content));
            assert(os_release_nearest(game, r->telling, &same, &of) == r && same == count && of == count);
            for (const os_release *o = os_release_next(game, r); o; o = os_release_next(game, o)) {
                assert(strcmp(o->id, r->id) && strcmp(o->name, r->name) && o->content != r->content);
                assert(memcmp(o->telling, r->telling, (size_t)count * sizeof r->telling[0]));
            }
            /* its discs: at least one, each found by its tracks under this release -- and by the file that tells it from
               another with the same tracks -- and no two alike; the first has the release's own version (what a folder
               of its files, which has no tracks, goes by) */
            const os_pressing *first = os_pressing_next(r, NULL);
            assert(first && !strcmp(first->version, r->id) && !os_pressing_of(r, 0, 0) && !os_pressing_of(r, 12345, 0) && !os_pressing_of(r, 0, 12345));
            for (const os_pressing *p = first; p; p = os_pressing_next(r, p), discs++) {
                char name[200];
                assert(!strcmp(p->release, r->id) && p->toc && os_pressing_of(r, p->toc, p->file_sum) == p);
                assert((p->file != NULL) == (p->file_sum != 0) && os_pressing_file(r, p->toc) == p->file);
                assert(!p->file || (!os_pressing_of(r, p->toc, 0) && !os_pressing_of(r, p->toc, p->file_sum ^ 1) && os_pressing_of(r, 0, p->file_sum) == p));
                assert(!strncmp(p->version, letters[game], 3) && p->name[0] && strstr(r->discs, p->discs) != NULL && !strchr(p->discs, ';'));
                assert(os_pressing_version(r, p->version) && os_version_name(r, p->version, name, sizeof name) && strstr(name, p->name));
                assert(strstr(r->name, p->name) != NULL);              /* (the row's name says all its discs': a folder is called by it) */
                for (const os_pressing *o = os_pressing_next(r, p); o; o = os_pressing_next(r, o)) {
                    assert(strcmp(o->discs, p->discs) && strcmp(o->name, p->name));
                    assert(o->toc != p->toc || (o->file && p->file && !strcmp(o->file, p->file) && o->file_sum != p->file_sum && strcmp(o->version, p->version)));
                }
            }
            assert(!os_pressing_version(r, "none") && !os_version_name(r, "none", (char[8]){ 0 }, 8));
            /* one container of another release: still this one's neighbour, and said so */
            uint64_t mixed[OS_RELEASE_TELLING];
            memcpy(mixed, r->telling, sizeof mixed);
            mixed[0] ^= 1;
            const os_release *near = os_release_nearest(game, mixed, &same, &of);
            assert(near && same == count - 1 && of == count && !os_release_of(game, r->content ^ 1));
        }
    }
    /* the core's Version option of each game: every version of the table, once, as the table has them; the first is the default */
    static const char *const option[] = { "", "openscreamer_version_screamer", "openscreamer_version_screamer2", "openscreamer_version_rally" };
    int choices = 0;
    for (int game = OS_GAME_SCREAMER; game <= OS_GAME_RALLY; game++) {
        const struct retro_core_option_v2_definition *def = option_defs_us;
        while (def->key && strcmp(def->key, option[game])) def++;
        assert(def->key && !strcmp(def->default_value, def->values[0].value));
        int at = 0;
        for (const os_release *r = os_release_next(game, NULL); r; r = os_release_next(game, r))
            for (const os_pressing *p = os_pressing_next(r, NULL); p; p = os_pressing_next(r, p)) {
                int before = 0;
                for (int k = 0; k < at; k++) before |= !strcmp(def->values[k].value, p->version);
                if (before) continue;                           /* (two discs, one version) */
                char name[200];
                os_version_name(r, p->version, name, sizeof name);
                if (!def->values[at].value || strcmp(def->values[at].value, p->version) || strcmp(def->values[at].label, name))
                    printf("%s: choice %d should be { \"%s\", \"%s\" }\n", option[game], at, p->version, name);
                assert(def->values[at].value && !strcmp(def->values[at].value, p->version) && !strcmp(def->values[at].label, name));
                at++; choices++;
            }
        assert(!def->values[at].value);
        /* the order: English first, Europe at its head, then the other languages; and where a version stands in it */
        assert(!strcmp(os_release_next(game, NULL)->language, "en") && !strcmp(os_pressing_next(os_release_next(game, NULL), NULL)->name, "Europe"));
        for (const os_release *r = os_release_next(game, NULL), *o; r && (o = os_release_next(game, r)) != NULL; r = o)
            assert(!strcmp(r->language, "en") || strcmp(o->language, "en"));
        for (int k = 1; k < at; k++) assert(os_version_rank(game, def->values[k - 1].value) < os_version_rank(game, def->values[k].value));
        assert(!os_version_rank(game, def->values[0].value) && os_version_rank(game, "") > os_version_rank(game, def->values[at - 1].value));
    }
    assert(!os_release_telling(0) && !os_release_next(0, NULL) && !os_release_of(4, 1));
    assert(!os_pressing_next(NULL, NULL));
    printf("releases: %d rows, all found by their files; %d discs, all found by their tracks; %d versions, all in the core's options\n", rows, discs, choices);
    return 0;
}
