/* s2_content.c - Screamer 2's files: the containers its engine reads (engine/contents.h).  Data
   alone, so that a game's files can be looked at without its engine. */
#include <stddef.h>

#include "engine/contents.h"

/* CONTENT.  Every container the port opens -- the 256-colour sets, the names ending in 1
   (s2_routines.h passes '1' wherever the game's names take the set); the 65K-colour ones end in
   2 and are asked for with that form alone.  A missing menu room or menu car was a black
   picture and no message.  Those of the menus and the second look are only looked for, not
   read: reading them all through too took another 2.6 s from an SD card (36 MB, 2026-10-18) */
static const char *const content_data[] = { "GEN", "GAME", "LOCAL", "SOUND", "MAP1", "MAP2", "MAP3", "MAP4", "MAP5", "MAP6", "MAP7", NULL };
static const char *const content_gfx[]  = { "GAME1", "GRAF1", "MAP1L01", "MAP2L01", "MAP3L01", "MAP4L01", "MAP5L01", "MAP6L01", "MAP7L01",
                                            "MAP1L11", "MAP2L11", "MAP3L11", "MAP4L11", "MAP6L11",
                                            "CARS101", "CARS201", "CARS301", "CARS401", NULL };
static const char *const content_there[] = { "CARS111", "CARS211", "CARS311", "CARS411",
                                             "MENU11", "MENU21", "MENU31", "MENU41", "ENVM11", "ENVM21", "ENVM31", "ENVM41",
                                             "ENVP101", "ENVP111", "ENVP201", "ENVP211", "ENVP301", "ENVP311", "ENVP401", "ENVP411",
                                             "ENVP501", "ENVP601", "ENVP611", "ENVP701", "LOGO1", "MAPS1", "PLATES1", NULL };
static const char *const content_anims[] = { "SCENE011", "SCENE021", "SCENE031", "SCENE041", "SCCAR11", "SCCAR21", "SCCAR31", "SCCAR41", NULL };
static const char *const content_high[] = { "MAP1H01", "MAP2H01", "MAP3H01", "MAP4H01", "MAP5H01", "MAP6H01", "MAP7H01", NULL };
const os_content s2_content = { content_data, content_gfx, content_there, content_anims, content_high, 1 };
