/*
 * main.c - OpenScreamer: the program with a window, the SDL host's own.  One start, then one
 * picture after another until the game is over: what a picture's worth is, and whose turn it is,
 * is every host's (host/session.h).
 *
 *   openscreamer [-d] [-data DIR] [-home DIR]            the game
 *   openscreamer [...] build/dec/MAPn n [--shot ...]     straight into a track (testing)
 */

#include <SDL_main.h>          /* on Windows the program starts in SDL, which calls main() */

#include "host/session.h"

int main(int argc, char **argv)
{
    if (!session_open(argc, argv) || !session_start()) return 1;
    while (session_frame(0)) { }           /* (the time is the clock's here: nothing is told) */
    const int code = session_code();
    session_stop();
    return code;
}
