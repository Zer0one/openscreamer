/*
 * content_look.h - a look at a game's files, wherever they are: which game a source holds,
 * whether its files are all there and whole, and the sums its release is known by
 * (engine/releases.h).  Asked of a source (host/source.h): a folder, a disc's image, an archive.
 */
#ifndef OS_HOST_CONTENT_LOOK_H
#define OS_HOST_CONTENT_LOOK_H

#include <stddef.h>
#include <stdint.h>

#include "engine/contents.h"
#include "engine/releases.h"
#include "host/source.h"

/* Which game a source holds, by its files: Screamer 2's tracks are MAP1L01 (track, resolution,
   look, colours), Screamer's MAP1L.  OS_GAME_*, or 0: none of the three. */
int os_content_game(os_source *s);

/* Where a game is looked for: its source, the path that was named for it (files a tool unpacked
   lie there as folders), which game, and whether the source is the game itself -- its DATA and
   GFX folders, whatever their letters' case -- with its ANIMS folder or without. */
typedef struct { os_source *src; const char *data; int game, packed, has_anims; } os_content_where;
void os_content_where_of(os_content_where *w, os_source *src, const char *data, int game);

/* What a look at a game's files found: how many cannot be used and which (a line each, as the
   player is told them), whether the high-resolution ones are all there, and what was counted;
   the sum over the containers of DATA and GFX (the game's identity) and those of the telling
   containers alone.  Begun with .hi = 1. */
typedef struct { char bad[2400]; int nbad, hi, packs, files; uint64_t sum, telling[OS_RELEASE_TELLING]; } os_content_state;

/* One pass over a game's lists: as they are (`second` 0), or, for the 65K-colour form, every
   name of the four lists after `data` that ends in 1 with a 2 in its place (`second` 1).
   `whole_too` 0: a container is only looked for, not read through. */
void os_content_scan(const os_content_where *where, const os_content *content, int second, int whole_too, os_content_state *s);

/* A sum over a file's bytes, taken on with the sum so far: what a game's identity is made of.
   Whole words of 8, the last one filled with zeros. */
uint64_t os_content_sum(uint64_t h, const unsigned char *b, size_t n);

/* the games' own LZW: `n` packed bytes into `want`; how many came out, -1: not sound */
long os_lzw_decode(const unsigned char *src, long n, unsigned char *out, long want);

#endif
