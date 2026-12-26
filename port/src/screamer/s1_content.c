/* s1_content.c - Screamer's files: the containers its engine reads (engine/contents.h).  Data
   alone, so that a game's files can be looked at without its engine. */
#include <stddef.h>

#include "engine/contents.h"

/* CONTENT.  Sixteen containers of DATA (the six tracks, and the six driven the other way) and
   nine of GFX; the six high-resolution ones are wanted too, but the game runs without them. */
static const char *const content_data[] = { "GEN", "LOCAL", "MUSIC", "SOUND", "MAP1", "MAP2", "MAP3", "MAP4", "MAP5", "MAP6",
                                            "MAP1I", "MAP2I", "MAP3I", "MAP4I", "MAP5I", "MAP6I", NULL };
static const char *const content_gfx[]  = { "GAME", "GRAF", "MENU", "MAP1L", "MAP2L", "MAP3L", "MAP4L", "MAP5L", "MAP6L", NULL };
static const char *const content_high[] = { "MAP1H", "MAP2H", "MAP3H", "MAP4H", "MAP5H", "MAP6H", NULL };
const os_content s1_content = { content_data, content_gfx, NULL, NULL, content_high, 0 };
