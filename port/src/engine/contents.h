/*
 * contents.h - the files a game needs, as data: what each of the three engines lists of itself.
 *
 * A list is an engine's own (<game>_content.c, beside the engine) and is told to whoever looks
 * at a game's files (host/content_look.h): the program at its start, and the tool that packs
 * discs into an archive, which knows the games by their lists and by nothing else of them.
 * No engine is needed to read one.
 */
#ifndef OS_ENGINE_CONTENTS_H
#define OS_ENGINE_CONTENTS_H

#include "engine/content_profile.h"

/*
 * CONTENT: the files a game needs, as data -- lists of container names, each ended by NULL
 * (NULL: an empty list).  A host looks for them where it keeps the game (host/content_look.c: every
 * container under its name with ".DAT" in the game's DATA, GFX and ANIMS folders, or as a
 * folder of files already unpacked) and can so tell which forms of a game are there without
 * starting anything.
 */
typedef struct os_content {
    const char *const *data;    /* in DATA; every file in them must unpack whole */
    const char *const *gfx;     /* in GFX; the same */
    const char *const *there;   /* in GFX; only looked for, not read through */
    const char *const *anims;   /* in ANIMS; only looked for */
    const char *const *high;    /* in GFX; the high-resolution picture's: without them the game runs in low resolution */
    /* 1: the 65K-colour form needs, beside every name of the four lists after `data` that ends
       in 1, the container whose name ends in 2 instead */
    int second_set;
} os_content;

/* the three games' lists (screamer/s1_content.c, screamer2/s2_content.c, screamerrally/sr_content.c) */
extern const os_content s1_content, s2_content, sr_content;

/* a game's list by its number (OS_GAME_*), or NULL */
static inline const os_content *os_content_of(int game)
{
    return game == OS_GAME_SCREAMER ? &s1_content : game == OS_GAME_SCREAMER2 ? &s2_content : game == OS_GAME_RALLY ? &sr_content : NULL;
}

#endif
