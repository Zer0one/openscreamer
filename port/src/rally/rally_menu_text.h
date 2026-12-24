#ifndef OS_RALLY_LOCAL_TEXT_H
#define OS_RALLY_LOCAL_TEXT_H

#include <stdio.h>

/* STARTL 0x29d00 uses a 256-byte line buffer. In a packed text member
 * 0x4224a commits a line at LF, discards CR and preserves tabs and spaces. */
typedef char rally_text_line[256];

static inline int rally_read_local_lines(FILE *stream, rally_text_line *lines, int capacity)
{
    int count = 0;
    while (count < capacity) {
        rally_text_line line;
        size_t used = 0;
        int byte;
        while ((byte = fgetc(stream)) != EOF && byte != '\n') {
            if (byte != '\r' && used < sizeof line - 1)
                line[used++] = (char)byte;
        }
        if (byte == EOF)
            break;
        if (used && line[0] == '*')
            continue;
        line[used] = '\0';
        for (size_t i = 0; i <= used; ++i)
            lines[count][i] = line[i];
        ++count;
    }
    return count;
}

#endif
