/*
 * flac_write.h - sound written as FLAC, a form that loses nothing: what is read back from it is
 * the samples that went in, to the last bit.  For the music of a disc kept in an archive
 * (host/source_archive.c); the files are read with dr_flac.  No host, no game.
 */
#ifndef OS_COMMON_FLAC_WRITE_H
#define OS_COMMON_FLAC_WRITE_H

#include <stddef.h>
#include <stdint.h>

/* `frames` frames of 16-bit sound, `channels` (1 or 2) samples a frame in turn, `rate` a second:
   the whole FLAC file, to be freed by the caller, its length in *size.  NULL: no memory, or a
   form this does not write. */
unsigned char *os_flac_encode(const int16_t *samples, long frames, int channels, int rate, size_t *size);

#endif
