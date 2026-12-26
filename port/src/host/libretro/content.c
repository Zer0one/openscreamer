/*
 * content.c - the Libretro core: what the frontend loaded, turned into a game to start.
 *
 * THIS IS THE ONE PLACE THAT DECIDES WHAT CONTENT IS.  Whatever it is, the rest of the adapter
 * gets the same three things from core_content: which game, the folder its files are in, and the
 * folder the program writes in.  Another kind of content -- a text file that names the folder,
 * a chooser when nothing is loaded -- is another body for this file and nothing else.
 *
 * CONTENT IS A PLACEHOLDER: an empty file in the installed game's folder, beside its DATA and GFX,
 * with the extension .openscreamer and whatever name its owner gives the game ("Screamer 2.
 * openscreamer", "Screamer Rally (1997).openscreamer").  It is how cores for games that are folders
 * are given their content (Cannonball's .game, EasyRPG's .easyrpg): a frontend names what belongs
 * to a content -- its line in a playlist, its save states, its own options and remaps -- after
 * the file, and no file of the three games has a name of its own that says which game it is.
 * The core reads neither the name nor what is in the file: the folder the file is in is the game's,
 * and the game is known by its files, as the program knows it (host/port.c, which_game), so the
 * folder may be called anything too.  Which of a game's forms are there -- 640 x 400, 65K
 * colours -- is found the same way and chosen by the Core Options, never by the content.
 * No other file of the installed game is content.
 *
 * OR AN IMAGE OF THE GAME'S DISC (host/source.h: a .cue file with its .bin files, or a .chd): the
 * game is read from it as it is, nothing is unpacked, and the disc's audio tracks are its music.
 * The image is told by what is in it, the game by its files, as in a folder.
 *
 * NOTHING LOADED: the game is looked for in the frontend's System directory, as
 * openscreamer/screamer, openscreamer/screamer2 or openscreamer/screamerrally.  With one of them
 * there it is started; with more than one the core cannot know which is meant, and says so.
 *
 * WHAT THE PROGRAM WRITES goes to openscreamer/<game> in the frontend's Save directory, a folder
 * for each game.  Nothing is written where the game is.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "core.h"
#include "engine/content_profile.h"
#include "host/port.h"
#include "host/session.h"
#include "host/source.h"

#define EXT "." CORE_CONTENT_EXTENSION
#define HOW "an empty file with the game's name and the extension " EXT ", made in the installed game's folder"

static int is_folder(const char *path)
{
    struct stat st;
    return !stat(path, &st) && S_ISDIR(st.st_mode);
}

static char *last_slash(char *path)
{
    char *a = strrchr(path, '/'), *b = strrchr(path, '\\');
    return a > b ? a : b;
}

/* the folder the placeholder `path` is in, into `dir`; what it holds into `found` */
static int folder_of(const char *path, char *dir, size_t n, os_found *found)
{
    snprintf(dir, n, "%s", path);
    char *slash = last_slash(dir);
    if (!slash || slash == dir) return 0;
    *slash = 0;
    return is_folder(dir) ? session_look(dir, 0, found) : 0;
}

/* nothing was loaded: the one game of the System directory */
static int from_system(core *c, char *dir, size_t n, os_found *found)
{
    const char *system = NULL;
    c->env(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &system);
    if (!system || !*system) {
        core_notice(RETRO_LOG_ERROR, "No game: load the game's " EXT " file (" HOW ").");
        return 0;
    }
    int games = 0, game = 0;
    for (int g = OS_GAME_SCREAMER; g <= OS_GAME_RALLY; g++) {
        char path[768];
        os_found here;
        snprintf(path, sizeof path, "%s/openscreamer/%s", system, os_content_slug(g));
        if (!is_folder(path) || session_look(path, 0, &here) != g) continue;
        games++;
        if (game) continue;
        game = g; *found = here;
        snprintf(dir, n, "%s", path);
    }
    if (games == 1) return game;
    if (!games) core_notice(RETRO_LOG_ERROR, "No game: load the game's " EXT " file (" HOW "), "
                            "or put the game in the System directory as openscreamer/screamer, openscreamer/screamer2 or openscreamer/screamerrally.");
    else core_notice(RETRO_LOG_ERROR, "More than one game is in the System directory's openscreamer folder: "
                     "load the " EXT " file of the game to play (" HOW ").");
    return 0;
}

static int ends_with(const char *path, const char *end)
{
    const size_t n = strlen(path), e = strlen(end);
    return n >= e && !strcasecmp(path + n - e, end);
}

static void lines(enum retro_log_level level, const char *text)
{
    while (*text) {
        const int n = (int)strcspn(text, "\n");
        if (n) core_log(level, "%.*s\n", n, text);
        text += n + (text[n] == '\n');
    }
}

static int unusable(const os_found *found, const char *dir)
{
    core_notice(RETRO_LOG_ERROR, "%s cannot be played: %d of its files %s missing or damaged (the log names %s).",
                os_content_name(found->game), found->bad, found->bad == 1 ? "is" : "are", found->bad == 1 ? "it" : "them");
    core_log(RETRO_LOG_ERROR, "%s in \"%s\", files that cannot be used:\n", os_content_name(found->game), dir);
    lines(RETRO_LOG_ERROR, found->list);
    return 0;
}

int core_content(core *c, const char *path)
{
    char dir[768] = "";
    os_found found;
    memset(&found, 0, sizeof found);

    if (!path || !*path) {
        if (!from_system(c, dir, sizeof dir, &found)) return 0;
    } else if (!ends_with(path, EXT)) {
        /* an image of the game's disc: the game is in it, or the image says what is wrong with it */
        char why[500] = "";
        os_source *image = is_folder(path) ? NULL : os_source_open(path, why, sizeof why);
        if (image) os_source_close(image);
        if (image && session_look(path, 0, &found)) snprintf(dir, sizeof dir, "%s", path);
        else {
            if (image) core_notice(RETRO_LOG_ERROR, "This disc holds none of the three games: Screamer, Screamer 2 and Screamer Rally are known by the DATA and GFX folders on their discs.");
            else core_notice(RETRO_LOG_ERROR, "This is neither a game's " EXT " file nor an image of its disc that can be read (a .cue file with its .bin files, or a .chd).");
            core_log(RETRO_LOG_ERROR, "content \"%s\": %s\n", path, image ? "a disc without a game's DATA and GFX folders" : why[0] ? why : "not a disc image");
            return 0;
        }
    } else if (!folder_of(path, dir, sizeof dir, &found)) {
        core_notice(RETRO_LOG_ERROR, "This " EXT " file is not in a folder of Screamer, Screamer 2 or Screamer Rally: "
                    "keep it in the installed game's folder, beside DATA and GFX.");
        core_log(RETRO_LOG_ERROR, "content \"%s\": none of the three games in the folder it is in\n", path);
        return 0;
    }

    /* (the files were only looked for: the program's start reads them all through, once, and
       core_content_refused tells what it found) */
    if (found.bad) {
        session_look(dir, 1, &found);       /* (read through after all: the list then has the damaged ones too) */
        return unusable(&found, dir);
    }

    const char *save = NULL;
    c->env(RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY, &save);
    if (!save || !*save) {
        core_notice(RETRO_LOG_ERROR, "The frontend names no Save directory: %s has nowhere to keep its files.", os_content_name(found.game));
        return 0;
    }
    c->game = found.game;
    c->number[0] = (char)('0' + found.game);
    c->has.high = found.high;
    c->has.colors65 = found.game != OS_GAME_SCREAMER && found.colors65;
    c->has.high65 = c->has.colors65 && found.high65;
    snprintf(c->data, sizeof c->data, "%s", dir);
    snprintf(c->home, sizeof c->home, "%s/openscreamer/%s", save, os_content_slug(found.game));
    if (found.list65[0]) {             /* (why the 65K-colour form is not offered: for the log alone) */
        int n = 0;
        for (const char *p = found.list65; *p; p++) n += *p == '\n';
        core_log(RETRO_LOG_INFO, "%s: no 65K colors, %d of their files are not in the game's folder\n", os_content_name(found.game), n);
    }
    return 1;
}

/* THE PROGRAM'S START REFUSED (session_open): it read every file through and one is not whole, or
   something else stood in the way.  The files are looked at once more, read through this time, to
   tell which; what the program said itself goes to the log when it was something else. */
void core_content_refused(core *c)
{
    os_found found;
    session_look(c->data, 1, &found);
    if (found.bad) unusable(&found, c->data);
    else if (c->running.colors65 && found.list65[0]) {
        core_notice(RETRO_LOG_ERROR, "%s cannot be played in 65K colors: some of those files are damaged (the log names them).", os_content_name(c->game));
        lines(RETRO_LOG_ERROR, found.list65);
    } else {
        core_notice(RETRO_LOG_ERROR, "%s could not be started (the log says why).", os_content_name(c->game));
        lines(RETRO_LOG_ERROR, c->refused);
    }
}
