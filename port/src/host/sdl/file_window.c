/*
 * file_window.c - the system's own window for picking a file (host/host.h: host_file_window,
 * host_file_pick), for the program with a window.
 *
 * macOS has it (file_window_macos.m).  Windows and Linux do not yet: there the launcher does not
 * offer the line that needs it, and a disc image is opened with -data.
 *
 * A test has no window to click in: OS_FILE_PICK=<path> is the answer the window would have given
 * (empty: the player closed it), and no window is opened.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/host.h"
#include "host/port.h"

#ifdef __APPLE__
int os_macos_file_pick(const char *title, const char *const *endings, const char *folder, char *out, size_t size);
#endif

int host_file_window(void)
{
#ifdef __APPLE__
    return 1;
#else
    return getenv("OS_FILE_PICK") != NULL;
#endif
}

int host_file_pick(const char *title, const char *const *endings, const char *folder, char *out, size_t size)
{
    const char *test = getenv("OS_FILE_PICK");
    if (test) {
        if (!test[0] || strlen(test) >= size) return 0;
        snprintf(out, size, "%s", test);
        return 1;
    }
#ifdef __APPLE__
    if (host_no_screen()) return 0;                 /* (a run without a screen has nobody to pick) */
    return os_macos_file_pick(title, endings, folder, out, size);
#else
    (void)title; (void)endings; (void)folder; (void)out; (void)size;
    return -1;
#endif
}
