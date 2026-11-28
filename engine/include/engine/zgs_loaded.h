/* The game paths of the files the game read into its memory, shared by the games.
 *
 * Some twins are found by a key computed from the bytes the game holds (an effect file, a picture
 * set, a texture file met by its address), and the code that meets the bytes does not know which
 * file they came from. The game's file layer notes every whole file it reads, and the loaders of
 * archive members note each member, so that such code can ask for the game path of an address: the
 * path by which a mod replaces the twin's images (zr_image_update_twin in zohar/zr.h). */
#ifndef ZOHAR_ZGS_LOADED_H
#define ZOHAR_ZGS_LOADED_H

#include "zohar/zfs.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The longest game path kept, with its terminating zero. */
#define ZGS_LOADED_PATH_BYTES 160

/* Notes that the size bytes at data hold the file (or member) game_path, a pack key such as
 * data\scene\ST0210.a or data\scene\ST0210.a#2. A note forgets the older notes whose bytes it
 * overlaps, except those that hold it whole: a member read inside its archive's bytes keeps the
 * archive's note. The oldest note goes when the table is full. */
void zgs_loaded_note(const void *data, size_t size, const char *game_path);
/* Writes into out the game path of the bytes at address: the path of the newest note that holds
 * them, followed by @ and the address's offset in decimal when it is not the start of the note
 * (data\effect\common.esp@4096). The game may have put other bytes where a file was read without a
 * read (a copy, an expansion): with files, a note counts only when the length bytes at address are
 * those of the noted file at that offset, as the file system holds it (a note of a member, which no
 * mount holds as a file, counts as it is), and older notes that hold the address are tried after it.
 * length is the span the caller knows the game leaves as it read it, such as the part a twin's key
 * is computed over. Returns 0, or -1 with out empty when no note holds the address. */
int zgs_loaded_path(ZfsSystem *files, const void *address, size_t length, char *out, size_t size);
/* Notes that the game copied the bytes of the note that starts at from to to: to gets that note's
 * path and size. Nothing when no note starts at from. */
void zgs_loaded_note_copy(const void *from, const void *to);
/* Forgets every note: the game's memory is reset. */
void zgs_loaded_clear(void);

#ifdef __cplusplus
}
#endif

#endif
