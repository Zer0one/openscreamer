/*
 * state.h - a game as it stands, written into a block and read back: the one form for the three
 * games (docs/ENGINE_ARCHITECTURE.md 3.9).
 *
 * WHAT IS STATE is said by the modules, each in one routine that lists its variables in a fixed
 * order.  The same routine serves for the size, for writing and for reading:
 *
 *     void s1_sim_player_state(os_state *io)
 *     {
 *         os_state_var(io, g_pc);
 *         os_state_var(io, g_susp);
 *     }
 *
 * A place that holds an address is not listed as it is: the routine writes what the address
 * means (a number in a table, an offset in a file) and makes the address again on reading
 * (os_state_reading).  A block never holds an address.
 *
 * AN ENGINE names its modules' routines in a table of pieces and answers save_size, save and
 * load (engine.h) with os_state_size, os_state_write and os_state_read.  The block:
 *
 *     the head       a mark, the form's version, the game, the edition, the content's identity,
 *                    the length, a sum over everything after the head
 *     a piece each   its name, its length, its bytes (lengths are whole words of 8)
 *
 * Its length is the same for every state of a game in a run -- a host that keeps many (rewind)
 * is told one number -- so a piece's length does not depend on where the game stands.
 *
 * READING REFUSES a block before anything of the game is touched: too short, another form's
 * version, another game, edition or content, a sum that does not fit, a piece of another name or
 * length.  os_state_refused says why, in words for the player.  What is read after that is
 * taken as written by this program: a block made up by hand to pass the sum is not guarded
 * against.
 *
 * Until the first release the version goes up with every change of a list and older states are
 * not read.
 */
#ifndef OPENSCREAMER_STATE_H
#define OPENSCREAMER_STATE_H

#include <stddef.h>
#include <stdint.h>

enum { OS_STATE_VERSION = 17 };
/* the edition of a state from before the game's first part, when colours and picture size are
   not chosen yet (engine/flow.c) */
#define OS_STATE_NO_EDITION 0xffffffffu

typedef struct os_state os_state;

/* ---- for a module's routine ---- */

void os_state_bytes(os_state *io, void *at, size_t bytes);
#define os_state_var(io, v) os_state_bytes((io), &(v), sizeof (v))
/* a whole number that is made for the block and has no place of its own: `*n` is written, or
   set from the block */
void os_state_number(os_state *io, int32_t *n);

/*
 * NO ADDRESS GOES INTO A STATE: a variable that holds one is listed with what the address names.
 *   os_state_row     an address of a row of a table: kept as the row's number
 *   os_state_place   an address inside a block of `size` bytes (a file held in memory, a
 *                    picture): kept as its distance from the block's start
 *   os_state_self    a record that names places inside itself (a chip's model): its bytes,
 *                    with the addresses found at the distances at[0 .. count-1] kept as distances
 *   os_state_outside a record that names things outside itself which the part's beginning
 *                    gives it (a table read from a file, a routine): its bytes, with zeros
 *                    where the addresses at the distances at[0 .. count-1] stand; on reading
 *                    those places keep what they hold
 *   os_state_block   the bytes a variable points at, `bytes` of them always (zeros while it
 *                    points at nothing)
 *   os_state_text    a text in its array, without what lies after its end
 * And one for size, not for addresses:
 *   os_state_planes  a block of `count` numbers of `wide` bytes each (zeros while it points at
 *                    nothing), written byte place by byte place: all the first bytes, then all
 *                    the second ones.  The same bytes in all; but where the numbers are small
 *                    and many change from one picture to the next -- the picture itself, 4
 *                    bytes a pixel of which a palette number fills one -- two states differ in
 *                    stretches instead of in every fourth byte, and a frontend's rewind
 *                    keeps less of each state (measured over a race: 130 KB a picture, then 49).
 * An address that names nothing in its table or block comes back as none.
 */
void os_state_row(os_state *io, void *pointer, const void *table, size_t each, size_t rows);
void os_state_place(os_state *io, void *pointer, const void *base, size_t size);
void os_state_self(os_state *io, void *record, size_t size, const size_t *at, size_t count);
void os_state_outside(os_state *io, void *record, size_t size, const size_t *at, size_t count);
void os_state_block(os_state *io, void *block, size_t bytes);
void os_state_planes(os_state *io, void *block, size_t count, size_t wide);
void os_state_text(os_state *io, char *text, size_t size);
/* bytes that are not a variable's: written from `from` (NULL: zeros), passed over on reading */
void os_state_pass(os_state *io, const void *from, size_t bytes);
int  os_state_reading(const os_state *io);      /* 1: the variables are being set from a block */
int  os_state_writing(const os_state *io);      /* 1: a block is being written (0 also while the size is taken) */
/* a list that cannot be written as the game stands (more than its declared room): no state is
   made, os_state_write answers 0 and os_state_refused says `why` */
void os_state_cannot(os_state *io, const char *why);

/* ---- for an engine ---- */

typedef void os_state_list(os_state *io);
typedef struct {
    const char    *name;                /* up to 23 letters; NULL ends the table */
    os_state_list *list;
} os_state_piece;

/* whose state a block is */
typedef struct {
    uint32_t game;                      /* OS_GAME_* */
    uint32_t edition;                   /* the engine's own number for colours, size and renderer */
    uint64_t content;                   /* os_content_identity (host/port.h) */
} os_state_whose;

size_t os_state_size(const os_state_piece *pieces);
/* 0: `size` is not os_state_size, or a list said os_state_cannot */
int    os_state_write(const os_state_piece *pieces, const os_state_whose *whose, void *block, size_t size);
/* 1: the block is this game's and whole; nothing is touched.  0: os_state_refused says why */
int    os_state_fits(const os_state_piece *pieces, const os_state_whose *whose, const void *block, size_t size);
/* os_state_fits, and then every piece read.  0: refused, nothing was touched */
int    os_state_read(const os_state_piece *pieces, const os_state_whose *whose, const void *block, size_t size);
size_t os_state_head_size(void);        /* where the first piece's bytes begin in a block */
const char *os_state_refused(void);     /* why the last block was refused; "" if it was not */

#endif
