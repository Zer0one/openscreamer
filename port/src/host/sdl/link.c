/*
 * link.c - the way to the other players' machines (host/link.h): the program with a window has
 * none yet, and its games say what the originals say without a network.
 */
#include "host/link.h"

int      link_open(void)  { return 0; }
void     link_close(void) { }
int      link_here(void)  { return 0; }
unsigned link_me(void)    { return 0; }
int      link_wait(void)  { return 0; }
void     link_send(unsigned to, const void *bytes, size_t size) { (void)to; (void)bytes; (void)size; }
size_t   link_receive(unsigned *from, void *bytes, size_t room) { (void)from; (void)bytes; (void)room; return 0; }
