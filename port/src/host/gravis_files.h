/*
 * gravis_files.h - the files of a Gravis UltraSound, wherever the player keeps them: the card's
 * own folder, a zip, or the disks and CDs the card came with, as MAME has them.
 *
 * Asked of the folder for such files (host_system_dir), names of any case, in this order:
 *     ULTRASND            the folder the card's installation makes
 *     ultrasnd.zip        that folder in a zip; or MAME's archive of the card's install disks
 *     ultrasnd_cd.chd     MAME's image of the card's CD, and of the one with
 *     ultraexp.chd        the UltraSound Experience on it
 * The files are found by their names alone, in whatever folder of it they lie.  Nothing is written.
 *
 * ON THE CARD'S DISKS the files are inside an archive cut in pieces, NAME.001 and on, one a disk.
 * The first piece ends with the list of the files, 59 bytes each:
 *     -5  where it begins on its disk (4 bytes)      0  its name (13)      14  its packed length (4)
 * one after the other in that order through all the pieces, each either as it is or packed with
 * PKWARE's library (third_party/blast).
 */
#ifndef OS_HOST_GRAVIS_FILES_H
#define OS_HOST_GRAVIS_FILES_H

#include <stddef.h>

typedef struct { const char *name; unsigned char *bytes; long size; } os_gravis_file;

/* Read the `n` files named ("DISTGTR.PAT"), all from the first place that has every one of them.  1:
   their bytes are there, to be given back with os_gravis_files_free, and `where` names the place;
   0: no place has them all. */
int  os_gravis_files_read(const char *dir, os_gravis_file *files, int n, char *where, size_t where_size);
void os_gravis_files_free(os_gravis_file *files, int n);

#endif
