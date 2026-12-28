/*
 * link.c - the way to the other players' machines (host/link.h) by the frontend's network
 * session: RETRO_ENVIRONMENT_SET_NETPACKET_INTERFACE.  The frontend finds the players and carries
 * the packets, those of two guests through the host; the core opens no socket.
 *
 * WHO IS WHO.  A player's number is the frontend's: 0 for who hosts, the next ones as they come.
 * The games make the lowest their leader, as the originals make the lowest IPX address.
 *
 * NOBODY IS SENT AWAY HERE.  How many can play, and what one too many is told, is the game's
 * (each original's own lobby answers it); so is a player who is silent.
 *
 * WAITING.  A step of a linked race waits for everybody's packet.  It is waited for inside the
 * call of retro_run it is needed in, up to three quarters of a picture's time by the computer's
 * clock, and then at the next call: the same picture is shown meanwhile, and the frontend is never
 * held up.
 *
 * NO SAVE STATE while a game has the line (libretro.c): a state would take one machine to another
 * moment than the others'.
 */
#include <string.h>
#include <time.h>

#include "core.h"
#include "os_version.h"
#include "host/clock.h"
#include "host/link.h"

enum { WIRE = 1, HEAD = 12 };                    /* the header's version, and its length */

/* the program's version as four bytes (FNV-1a): two that differ would not drive the same race */
static uint32_t version_mark(void)
{
    uint32_t h = 2166136261u;
    for (const char *p = OS_VERSION " " OS_COMMIT; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
    return h;
}

static void head_make(const core *c, unsigned char head[HEAD])
{
    const uint32_t mark = version_mark();
    memcpy(head, "OSLK", 4);
    head[4] = WIRE;
    head[5] = (unsigned char)c->game;
    head[6] = head[7] = 0;
    for (int i = 0; i < 4; i++) head[8 + i] = (unsigned char)(mark >> 8 * i);
}

static void RETRO_CALLCONV net_start(uint16_t id, retro_netpacket_send_t send, retro_netpacket_poll_receive_t poll)
{
    core_link *l = &core_get()->link;
    memset(l, 0, sizeof *l);
    l->send = send;
    l->poll = poll;
    l->me = id;
    core_log(RETRO_LOG_INFO, "network session started, as %s (player %u)\n", id ? "a guest" : "its host", id);
}

static void RETRO_CALLCONV net_stop(void)
{
    core_link *l = &core_get()->link;
    core_log(RETRO_LOG_INFO, "network session ended: %llu packets sent, %llu received, %llu with no room\n",
             (unsigned long long)l->sent, (unsigned long long)l->received, (unsigned long long)l->lost);
    const int open = l->open;
    memset(l, 0, sizeof *l);
    l->open = open;                              /* (the game finds out by link_here, and closes it) */
}

static void RETRO_CALLCONV net_packet(const void *bytes, size_t size, uint16_t from)
{
    core *c = core_get();
    core_link *l = &c->link;
    unsigned char head[HEAD];
    if (!l->open || size <= HEAD || size > HEAD + LINK_PACKET) return;
    head_make(c, head);
    if (memcmp(bytes, head, HEAD)) {
        if (!l->strangers && !memcmp(bytes, head, 4)) core_notice(RETRO_LOG_WARN, "Another player has a different game or a different version of OpenScreamer.");
        l->strangers = 1;
        return;
    }
    if (l->count == CORE_PACKETS) { l->lost++; return; }        /* (the games send again what is missed) */
    core_packet *p = &l->queue[(l->first + l->count++) % CORE_PACKETS];
    p->from = from;
    p->size = size - HEAD;
    memcpy(p->bytes, (const unsigned char *)bytes + HEAD, p->size);
    l->received++;
}

static bool RETRO_CALLCONV net_connected(uint16_t id)    { core_log(RETRO_LOG_INFO, "player %u connected\n", id); return true; }
static void RETRO_CALLCONV net_disconnected(uint16_t id) { core_log(RETRO_LOG_INFO, "player %u disconnected\n", id); }

void core_link_declare(retro_environment_t env)
{
    static struct retro_netpacket_callback calls = {
        net_start, net_packet, net_stop, NULL, net_connected, net_disconnected, OS_VERSION
    };
    env(RETRO_ENVIRONMENT_SET_NETPACKET_INTERFACE, &calls);
}

void core_link_picture(core *c, uint64_t us)
{
    c->link.until = host_real_fine() + us * 3 / 4;
}

/* ---- what a game asks (host/link.h) ---- */

int link_open(void)
{
    core_link *l = &core_get()->link;
    l->first = l->count = l->strangers = 0;
    return l->open = l->send != NULL;
}

void link_close(void)
{
    core_link *l = &core_get()->link;
    l->open = l->first = l->count = 0;
}

int      link_here(void) { const core_link *l = &core_get()->link; return l->open && l->send; }
unsigned link_me(void)   { return core_get()->link.me; }

void link_send(unsigned to, const void *bytes, size_t size)
{
    core *c = core_get();
    unsigned char packet[HEAD + LINK_PACKET];
    if (!link_here() || size > LINK_PACKET) return;
    head_make(c, packet);
    memcpy(packet + HEAD, bytes, size);
    c->link.send(RETRO_NETPACKET_RELIABLE | RETRO_NETPACKET_FLUSH_HINT, packet, HEAD + size,
                 to == LINK_ALL ? RETRO_NETPACKET_BROADCAST : (uint16_t)to);
    c->link.sent++;
}

size_t link_receive(unsigned *from, void *bytes, size_t room)
{
    core_link *l = &core_get()->link;
    if (!l->count) return 0;
    const core_packet *p = &l->queue[l->first];
    const size_t size = p->size < room ? p->size : room;
    memcpy(bytes, p->bytes, size);
    *from = p->from;
    l->first = (l->first + 1) % CORE_PACKETS;
    l->count--;
    return size;
}

int link_wait(void)
{
    core_link *l = &core_get()->link;
    if (!link_here() || !l->poll) return 0;
    l->poll();                                   /* (it may end the session) */
    if (l->count) return 1;
    if (!link_here() || host_real_fine() >= l->until) return 0;
    struct timespec nap = { 0, 300000 };
    nanosleep(&nap, NULL);
    return 1;
}
