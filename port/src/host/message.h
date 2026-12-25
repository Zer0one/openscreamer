/*
 * message.h - what the program prints: one way out, the host's.  No SDL here.
 *
 * The code prints as it always has, with printf, fprintf, fputs and perror; in the program and
 * in the core (OS_HOST_MESSAGES, port/CMakeLists.txt) those names mean the ones below, and what
 * went to the terminal goes to the host instead: host/sdl puts it on the terminal, on the stream
 * it was written for; host/libretro into the frontend's log.  A file written to is none of this
 * and is the C library's, as before.  A part of the program built into a check by itself prints
 * with the C library and needs no host.
 *
 * What a player must be told -- why something cannot be -- is host_error (host/host.h).
 */
#ifndef OPENSCREAMER_HOST_MESSAGE_H
#define OPENSCREAMER_HOST_MESSAGE_H

#include <stdarg.h>
#include <stdio.h>

/* the host's: text as printf takes it, not always a whole line; `error`: it was for the error stream */
void host_message(int error, const char *format, va_list values);

#ifdef __GNUC__
#define OS_LIKE_PRINTF(text, values) __attribute__((format(__printf__, text, values)))
#else
#define OS_LIKE_PRINTF(text, values)
#endif
int  os_printf(const char *format, ...) OS_LIKE_PRINTF(1, 2);
int  os_fprintf(FILE *to, const char *format, ...) OS_LIKE_PRINTF(2, 3);
int  os_fputs(const char *text, FILE *to);
int  os_putchar(int c);
void os_perror(const char *what);

#if defined(OS_HOST_MESSAGES) && !defined(OS_MESSAGE_IMPL)
#undef printf
#undef fprintf
#undef fputs
#undef putchar
#undef perror
#define printf(...)       os_printf(__VA_ARGS__)
#define fprintf(to, ...)  os_fprintf(to, __VA_ARGS__)
#define fputs(text, to)   os_fputs(text, to)
#define putchar(c)        os_putchar(c)
#define perror(what)      os_perror(what)
#endif

#endif
