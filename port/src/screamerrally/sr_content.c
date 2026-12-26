/* sr_content.c - Screamer Rally's files: the containers its engine reads (engine/contents.h).  Data
   alone, so that a game's files can be looked at without its engine. */
#include <stddef.h>

#include "engine/contents.h"

/* CONTENT.  DATA's containers have Screamer 2's names; GFX's are listed in both colour sets,
   since a race in either can be chosen from the menu. */
static const char *const content_data[] = { "GEN", "GAME", "LOCAL", "SOUND", "MAP1", "MAP2", "MAP3", "MAP4", "MAP5", "MAP6", "MAP7", NULL };
static const char *const content_gfx[] = {
    "CARS101", "CARS102", "CARS111", "CARS112", "ENVM11", "ENVM12",
    "ENVP101", "ENVP102", "ENVP111", "ENVP112", "ENVP201", "ENVP202",
    "ENVP211", "ENVP212", "ENVP301", "ENVP302", "ENVP311", "ENVP312",
    "ENVP401", "ENVP402", "ENVP411", "ENVP412", "ENVP501", "ENVP502",
    "ENVP511", "ENVP512", "ENVP601", "ENVP602", "ENVP611", "ENVP612",
    "ENVP701", "ENVP702", "ENVP711", "ENVP712", "GAME1", "GAME2",
    "GRAF2", "LOGO1", "LOGO2", "MAP11", "MAP12", "MAP21",
    "MAP22", "MAP31", "MAP32", "MAP41", "MAP42", "MAP51",
    "MAP52", "MAP61", "MAP62", "MAP71", "MAP72", "MAPS1",
    "MAPS2", "MENU11", "MENU12",
    NULL };
const os_content sr_content = { content_data, content_gfx, NULL, NULL, NULL, 0 };
