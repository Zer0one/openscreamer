/* message.c - what the program prints, on its way to the host: see message.h */

#define OS_MESSAGE_IMPL
#include <errno.h>
#include <string.h>

#include "host/message.h"

static void say(int error, const char *format, ...)
{
    va_list values;
    va_start(values, format);
    host_message(error, format, values);
    va_end(values);
}

int os_printf(const char *format, ...)
{
    va_list values;
    va_start(values, format);
    host_message(0, format, values);
    va_end(values);
    return 0;
}

int os_fprintf(FILE *to, const char *format, ...)
{
    int n = 0;
    va_list values;
    va_start(values, format);
    if (to == stdout || to == stderr) host_message(to == stderr, format, values);
    else n = vfprintf(to, format, values);
    va_end(values);
    return n;
}

int os_fputs(const char *text, FILE *to)
{
    if (to != stdout && to != stderr) return fputs(text, to);
    say(to == stderr, "%s", text);
    return 0;
}

int os_putchar(int c)
{
    say(0, "%c", c);
    return c;
}

void os_perror(const char *what)
{
    say(1, "%s: %s\n", what, strerror(errno));
}
