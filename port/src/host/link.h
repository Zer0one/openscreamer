/*
 * link.h - the way to the other players' machines: packets to one of them or to all, and what
 * has come from them.  It is what the originals ask of IPX, and no more: the games keep their own
 * rules -- who is found, whose keys count, what is sent again, who is dropped.
 *
 * The host answers it with what it has: a Libretro core with the frontend's netpacket session
 * (host/libretro/link.c); the program with a window has none yet (host/sdl/link.c).
 *
 * A packet arrives whole.  Another game, or another version of the program, is never heard.
 */
#ifndef OPENSCREAMER_LINK_H
#define OPENSCREAMER_LINK_H

#include <stddef.h>

enum { LINK_ALL = 0xffff };             /* to everybody else */
enum { LINK_PACKET = 512 };             /* the longest */

/* The line is taken: 1, and nothing that came before is on it.  0: there is no way to anybody. */
int      link_open(void);
void     link_close(void);              /* what comes from now on is nobody's */
int      link_here(void);               /* it is taken, and there still is a way */
/* This machine among the others: every one has another number, and the lowest is the one who opened
   the session. */
unsigned link_me(void);
void     link_send(unsigned to, const void *bytes, size_t size);
/* the oldest packet not read yet: how long it is, and who sent it; 0: there is none */
size_t   link_receive(unsigned *from, void *bytes, size_t room);
/* A game cannot go on without the others' packets: a short wait for one.  0: this picture has no
   more time for it -- the game shows the picture again and asks at the next one. */
int      link_wait(void);

#endif
