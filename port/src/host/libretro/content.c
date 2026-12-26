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
 * A GAME'S VERSIONS ARE FOUND AS THE PROGRAM'S LAUNCHER FINDS THEM, by the same code and in the
 * same order (host/port.h: os_game_places, os_versions_from).  A game is a folder of its files,
 * which is one version, or an archive of its versions (host/source.h; made by openscreamer-pack),
 * a zip or the folder it was unpacked into -- the same thing in three forms.  In a folder they
 * are looked for as "screamer2", then "Screamer 2", then "Screamer 2.zip"; what is found makes
 * one list, and a version that is in two places counts once, the first's.
 *
 * THE PLACEHOLDER LEADS TO A PLACE, the folder it is in.  That folder may be the game itself --
 * its files, or an archive unpacked -- and may hold the game by the three names above; and where
 * the folder is itself "screamer2" or "Screamer 2", what lies beside it by those names belongs to
 * the list too, as it does in the launcher.  Which game: the one that is there.  With more
 * games than one in the place the placeholder's name picks ("Screamer 2.openscreamer"); the
 * core does not guess, and says so.  The log says what was found and what was taken.
 *
 * OR AN IMAGE OF THE GAME'S DISC (host/source.h: a .cue file with its .bin files, or a .chd): the
 * game is read from it as it is, nothing is unpacked, and the disc's audio tracks are its music.
 * The image is told by what is in it, the game by its files, as in a folder.  It is one version
 * and nothing is looked for beside it.
 *
 * OR AN ARCHIVE ITSELF, a zip: by the game's name ("Screamer 2.zip") it is the game of its
 * folder, found as above; by any other name it is its own versions and no more.
 *
 * ONE VERSION IS PLAYED: the one the game's Version option names if it was found; with Auto, or
 * a version that was not found (which is said), the version in the frontend's language, else the
 * first -- they stand in the order they were found in, an archive's in the table's order
 * (engine/releases.c).  The log says which and why.  The program is told with -data and -version.
 *
 * NOTHING LOADED: the game is looked for in the frontend's System directory's openscreamer
 * folder, by the three names above.  With one game there it is started; with more than one the
 * core cannot know which is meant, and says so.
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
#include "engine/releases.h"
#include "host/content_look.h"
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

static int ends_with(const char *path, const char *end)
{
    const size_t n = strlen(path), e = strlen(end);
    return n >= e && !strcasecmp(path + n - e, end);
}

enum { VERSIONS = 24 };                 /* of one game, found */

/* THE VERSIONS OF `game` IN THE PLACE `dir`, as the launcher finds them (the head of this file) */
static int versions_in(int game, const char *dir, os_version_found *list, int *n)
{
    char at[OS_GAME_PLACES][800], above[800];
    int places = 0;
    snprintf(above, sizeof above, "%s", dir);
    char *slash = last_slash(above);
    const char *name = slash ? slash + 1 : "";
    if (slash && slash != above && (!strcasecmp(name, os_content_slug(game)) || !strcasecmp(name, os_content_name(game)))) {
        /* the folder is itself the game by one of its names: with what lies beside it by the others */
        *slash = 0;
        os_game_places(game, above, at);
        for (int i = 0; i < OS_GAME_PLACES; i++) places |= at[i][0] && os_same_place(at[i], dir);
        for (int i = 0; places && i < OS_GAME_PLACES; i++) if (at[i][0]) os_versions_from(game, at[i], list, n, VERSIONS);
        if (*n) return 1;
        *n = 0;
    }
    places = os_versions_from(game, dir, list, n, VERSIONS);            /* the folder itself: the game's files, or an archive unpacked */
    os_game_places(game, dir, at);
    for (int i = 0; i < OS_GAME_PLACES; i++) if (at[i][0]) places += os_versions_from(game, at[i], list, n, VERSIONS);
    return places > 0;
}

/* WHAT THE PLACEHOLDER `path` STANDS FOR: the game, and its versions into `list`.  0: none, and the player was told */
static int from_placeholder(const char *path, os_version_found *list, int *n)
{
    static os_version_found other[VERSIONS];
    char dir[800], name[800];
    int games = 0, game = 0, named = 0;
    snprintf(dir, sizeof dir, "%s", path);
    char *slash = last_slash(dir);
    if (slash && slash != dir) {
        *slash = 0;
        snprintf(name, sizeof name, "%s", slash + 1);
        name[strlen(name) - strlen(EXT)] = 0;                       /* (the placeholder's name without its ending) */
        for (int g = OS_GAME_SCREAMER; is_folder(dir) && g <= OS_GAME_RALLY; g++) {
            int m = 0;
            const int it = !strcasecmp(name, os_content_name(g)) || !strcasecmp(name, os_content_slug(g));
            if (!versions_in(g, dir, game && !it ? other : list, &m)) continue;
            games++;
            if (game && !it) continue;
            game = g; *n = m; named |= it;
        }
    }
    if (games > 1 && !named) {
        core_notice(RETRO_LOG_ERROR, "%d games are where this " EXT " file is: give the file the name of the game to play "
                    "(\"Screamer 2" EXT "\").", games);
        core_log(RETRO_LOG_ERROR, "content \"%s\": %d games in its folder, and the file has the name of none\n", path, games);
        return 0;
    }
    if (!game) {
        core_notice(RETRO_LOG_ERROR, "This " EXT " file is not in a folder of Screamer, Screamer 2 or Screamer Rally: "
                    "keep it in the installed game's folder, beside DATA and GFX, or beside the archive of the game's versions.");
        core_log(RETRO_LOG_ERROR, "content \"%s\": none of the three games in the folder it is in, as files or as an archive\n", path);
        return 0;
    }
    if (games > 1) {            /* (the list was written over by a game looked at after the named one: once more) */
        *n = 0;
        versions_in(game, dir, list, n);
    }
    return game;
}

/* nothing was loaded: the one game of the System directory */
static int from_system(core *c, os_version_found *list, int *n)
{
    static os_version_found other[VERSIONS];
    const char *system = NULL;
    c->env(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &system);
    if (!system || !*system) {
        core_notice(RETRO_LOG_ERROR, "No game: load the game's " EXT " file (" HOW ").");
        return 0;
    }
    int games = 0, game = 0;
    for (int g = OS_GAME_SCREAMER; g <= OS_GAME_RALLY; g++) {
        char dir[768], at[OS_GAME_PLACES][800];
        int m = 0;
        snprintf(dir, sizeof dir, "%s/openscreamer", system);
        os_game_places(g, dir, at);
        for (int i = 0; i < OS_GAME_PLACES; i++) if (at[i][0]) os_versions_from(g, at[i], game ? other : list, &m, VERSIONS);
        if (!m) continue;
        games++;
        if (!game) { game = g; *n = m; }
    }
    if (games == 1) return game;
    if (!games) core_notice(RETRO_LOG_ERROR, "No game: load the game's " EXT " file (" HOW "), "
                            "or put the game in the System directory as openscreamer/screamer, openscreamer/screamer2 or openscreamer/screamerrally.");
    else core_notice(RETRO_LOG_ERROR, "More than one game is in the System directory's openscreamer folder: "
                     "load the " EXT " file of the game to play (" HOW ").");
    return 0;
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

/* the frontend's language as the table of releases writes one ("it"); "": none the table could have */
static const char *front_language(core *c)
{
    unsigned language = RETRO_LANGUAGE_ENGLISH;
    if (!c->env(RETRO_ENVIRONMENT_GET_LANGUAGE, &language)) return "";
    switch (language) {
    case RETRO_LANGUAGE_ENGLISH: case RETRO_LANGUAGE_BRITISH_ENGLISH: return "en";
    case RETRO_LANGUAGE_ITALIAN:    return "it";
    case RETRO_LANGUAGE_POLISH:     return "pl";
    case RETRO_LANGUAGE_FRENCH:     return "fr";
    case RETRO_LANGUAGE_GERMAN:     return "de";
    case RETRO_LANGUAGE_SPANISH:    return "es";
    case RETRO_LANGUAGE_PORTUGUESE_BRAZIL: case RETRO_LANGUAGE_PORTUGUESE_PORTUGAL: return "pt";
    case RETRO_LANGUAGE_JAPANESE:   return "ja";
    default: return "";
    }
}

/* the release the version `id` is of; NULL: none the table has */
static const os_release *release_of(int game, const char *id)
{
    for (const os_release *r = os_release_next(game, NULL); r; r = os_release_next(game, r)) if (os_pressing_version(r, id)) return r;
    return NULL;
}

/* a version by its name, for a notice */
static void version_called(int game, const char *id, char *name, size_t size)
{
    const os_release *of = release_of(game, id);
    if (!of || !os_version_name(of, id, name, size)) snprintf(name, size, "%s", id);
}

/* a version found, as the option's value: the version it is known by; files of no known version are "unknown" */
static const char *value_of(const os_version_found *v) { return v->id[0] ? v->id : "unknown"; }

/* WHICH OF THE VERSIONS FOUND IS PLAYED: said in the log, and on the screen when the option
   names one that was not found.  The game's Version option then lists what was found (options.c). */
static const os_version_found *version_choose(core *c, int game, os_version_found *list, int n)
{
    const char *language = front_language(c), *how = NULL, *want = core_options_version(c, game);
    const char *ids[VERSIONS], *names[VERSIONS];
    char has[900] = "", asked[48] = "";
    int take = -1;
    if (want) { snprintf(asked, sizeof asked, "%s", want); want = asked; }     /* (the frontend's text does not outlive the options' declaring) */
    for (int i = 0, at = 0; i < n; i++) {
        os_version_known(game, &list[i]);
        ids[i] = value_of(&list[i]); names[i] = list[i].name;
        if (at < (int)sizeof has - 130) at += snprintf(has + at, sizeof has - (size_t)at, "%s%s", i ? ", " : "", list[i].name);
        if (want && take < 0 && !strcmp(ids[i], want)) { take = i; how = "the Version option's"; }
    }
    const int missing = want && take < 0;
    for (int i = 0; i < n && take < 0 && language[0]; i++) {
        const os_release *r = release_of(game, list[i].id);
        if (r && !strcmp(r->language, language)) { take = i; how = "Auto: the one in the frontend's language"; }
    }
    if (take < 0) { take = 0; how = n == 1 ? "the one that was found" : "Auto: none in the frontend's language, the first"; }
    if (missing) {
        char name[160];
        version_called(game, want, name, sizeof name);
        core_notice(RETRO_LOG_WARN, "%s: the version chosen, %s, was not found here (found: %s). %s%s.", os_content_name(game), name, has,
                    n > 1 ? "Auto: " : "Playing ", list[take].name);
    }
    core_options_versions(c->env, game, ids, names, n, want, 0);
    c->declared = 1;
    core_log(RETRO_LOG_INFO, "%s: version %s (%s) from \"%s\", %s; found: %s\n", os_content_name(game), ids[take], list[take].name, list[take].path, how, has);
    return &list[take];
}

int core_content(core *c, const char *path)
{
    static os_version_found list[VERSIONS];
    char dir[800] = "";
    os_found found;
    int n = 0, game = 0, image = 0;
    memset(&found, 0, sizeof found);
    memset(list, 0, sizeof list);
    c->version[0] = 0;
    c->declared = 0;
    session_contents();

    if (!path || !*path) game = from_system(c, list, &n);
    else if (ends_with(path, EXT)) game = from_placeholder(path, list, &n);
    else if (is_folder(path)) core_notice(RETRO_LOG_ERROR, "A folder is not content: load the game's " EXT " file (" HOW "), an image of its disc or an archive of its versions.");
    else {
        /* an image of the game's disc or an archive of its versions: the game is in it, or it says what is wrong with it */
        char why[500] = "";
        os_source *file = os_source_open(path, why, sizeof why);
        const int kind = file ? os_source_kind(file) : 0;
        game = file ? os_content_game(file) : 0;
        if (file) os_source_close(file);
        if (!game) {
            if (!file && ends_with(path, "." OS_ARCHIVE_EXTENSION))
                core_notice(RETRO_LOG_ERROR, "This ." OS_ARCHIVE_EXTENSION " file is no archive of a game's versions made by openscreamer-pack. "
                            "A disc image is loaded as a .cue file with its .bin files or as a .chd: unpack it, or make a .chd of it.");
            else if (file) core_notice(RETRO_LOG_ERROR, "This disc holds none of the three games: Screamer, Screamer 2 and Screamer Rally are known by the DATA and GFX folders on their discs.");
            else core_notice(RETRO_LOG_ERROR, "This is neither a game's " EXT " file, nor an image of its disc that can be read (a .cue file with its .bin files, or a .chd), "
                             "nor an archive of its versions made by openscreamer-pack.");
            core_log(RETRO_LOG_ERROR, "content \"%s\": %s\n", path, file ? "a disc without a game's DATA and GFX folders" : why[0] ? why : "not a disc image");
        } else if (kind == OS_SOURCE_ARCHIVE) {
            char at[OS_GAME_PLACES][800];
            snprintf(dir, sizeof dir, "%s", path);
            char *slash = last_slash(dir);
            if (slash && slash != dir) {
                *slash = 0;
                os_game_places(game, dir, at);
                if (at[OS_GAME_PLACES - 1][0] && os_same_place(at[OS_GAME_PLACES - 1], path))      /* (the archive by the game's name: the game of its folder) */
                    for (int i = 0; i < OS_GAME_PLACES; i++) if (at[i][0]) os_versions_from(game, at[i], list, &n, VERSIONS);
            }
            if (!n) os_versions_from(game, path, list, &n, VERSIONS);
        } else {
            image = 1;
            snprintf(list[0].path, sizeof list[0].path, "%s", path);
            n = 1;
        }
    }
    if (!game || !n) return 0;

    /* one folder of files is not read through to know its version before the program does that itself:
       its Version option is said when it has (core_content_started); so is a disc image's */
    const int later = image || (n == 1 && !list[0].named);
    const os_version_found *take = later ? &list[0] : version_choose(c, game, list, n);
    snprintf(dir, sizeof dir, "%s", take->path);
    snprintf(c->version, sizeof c->version, "%s", take->version);
    if (later) core_log(RETRO_LOG_INFO, "%s from \"%s\", %s\n", os_content_name(game), dir, image ? "a disc image" : "the one place it was found in, a folder of its files");
    if (session_look_at(dir, c->version[0] ? c->version : NULL, 0, &found) != game) {
        core_notice(RETRO_LOG_ERROR, "%s could not be read (the log says from where).", os_content_name(game));
        core_log(RETRO_LOG_ERROR, "content \"%s\": the game's files were not found in \"%s\"\n", path ? path : "", dir);
        return 0;
    }

    /* (the files were only looked for: the program's start reads them all through, once, and
       core_content_refused tells what it found) */
    if (found.bad) {
        session_look_at(dir, c->version[0] ? c->version : NULL, 1, &found);     /* (read through after all: the list then has the damaged ones too) */
        return unusable(&found, dir);
    }

    const char *save = NULL;
    c->env(RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY, &save);
    if (!save || !*save) {
        core_notice(RETRO_LOG_ERROR, "The frontend names no Save directory: %s has nowhere to keep its files.", os_content_name(found.game));
        return 0;
    }
    if (!c->declared) core_options_versions(c->env, found.game, NULL, NULL, 0, NULL, 0);
    c->folder = !image;
    c->game = found.game;
    c->number[0] = (char)('0' + found.game);
    c->has.high = found.high;
    c->has.colors65 = found.game != OS_GAME_SCREAMER && found.colors65;
    c->has.high65 = c->has.colors65 && found.high65;
    snprintf(c->data, sizeof c->data, "%s", dir);
    snprintf(c->home, sizeof c->home, "%s/openscreamer/%s", save, os_content_slug(found.game));
    if (found.list65[0]) {             /* (why the 65K-colour form is not offered: for the log alone) */
        int n65 = 0;
        for (const char *p = found.list65; *p; p++) n65 += *p == '\n';
        core_log(RETRO_LOG_INFO, "%s: no 65K colors, %d of their files are not in the game's folder\n", os_content_name(found.game), n65);
    }
    return 1;
}

/* THE PROGRAM STARTED from the one folder of the game's files that was found, or from a disc
   image: it has read every file and knows which version it is, and the game's Version option
   says so (options.c).
   - A folder of files is one version: a choice kept for another is said in a notice, as
     wherever the version chosen was not found, and stays kept.
   - A disc image is what was loaded and nothing is chosen for it: the option shows its version
     and no more, as the name of whatever choice is kept -- which so stays what it was. */
void core_content_started(core *c)
{
    int known = 0;
    const os_release *release = os_release_now(&known);
    const os_pressing *disc = os_pressing_now();
    char asked[48] = "", name[160] = "Unknown version";
    const char *kept = core_options_version(c, c->game);
    if (c->declared) return;                                /* (said when the version was chosen) */
    if (kept) { snprintf(asked, sizeof asked, "%s", kept); kept = asked; }     /* (the frontend's text does not outlive the options' declaring) */
    if (release && known) snprintf(name, sizeof name, "%s", disc ? disc->name : release->name);
    const int own = kept && release && known && os_pressing_version(release, kept) && (!disc || !strcmp(disc->version, kept));
    const char *id = own ? kept : "", *called = name;
    if (c->folder && kept && !own) {
        char chosen[160];
        version_called(c->game, kept, chosen, sizeof chosen);
        core_notice(RETRO_LOG_WARN, "%s: the version chosen, %s, was not found here (found: %s). Playing %s.", os_content_name(c->game), chosen, name, name);
    }
    core_options_versions(c->env, c->game, &id, &called, 1, kept, !c->folder);
    c->declared = 1;
}

/* THE PROGRAM'S START REFUSED (session_open): it read every file through and one is not whole, or
   something else stood in the way.  The files are looked at once more, read through this time, to
   tell which; what the program said itself goes to the log when it was something else. */
void core_content_refused(core *c)
{
    os_found found;
    session_look_at(c->data, c->version[0] ? c->version : NULL, 1, &found);
    if (found.bad) unusable(&found, c->data);
    else if (c->running.colors65 && found.list65[0]) {
        core_notice(RETRO_LOG_ERROR, "%s cannot be played in 65K colors: some of those files are damaged (the log names them).", os_content_name(c->game));
        lines(RETRO_LOG_ERROR, found.list65);
    } else {
        core_notice(RETRO_LOG_ERROR, "%s could not be started (the log says why).", os_content_name(c->game));
        lines(RETRO_LOG_ERROR, c->refused);
    }
}
