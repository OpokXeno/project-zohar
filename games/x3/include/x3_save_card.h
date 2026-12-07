/* The game's saves on the console's memory cards, for the program's Saves page.
 *
 * The game keeps each save in a folder of the card named BASLUS-21389Xeno3 and the two digits of
 * its number, 00 to 49 (the save screen shows them as 1 to 50). The folder holds the save image under the
 * folder's own name (main/mcSaveImage.h, 0x130B0 bytes), the browser's description icon.sys,
 * the three icons system.ico, copy.ico and delete.ico, and dummy.bin, which fills the folder to
 * a fixed size. The icon files come from the disc file mnu\us\icon.bin, which the save screen loads
 * whole; the number of the save is written into icon.sys as the game writes
 * them (main/xgl_mc_request.c, xglMcSetIconTitle). The image is checked as the save screen
 * checks it before a save loads: its size, the mark 1 and the checksum. */
#ifndef X3_SAVE_CARD_H
#define X3_SAVE_CARD_H

#include "zohar/zsv_transfer.h"

#ifdef __cplusplus
extern "C" {
#endif

#define X3_SAVE_CARD_FIRST 0
#define X3_SAVE_CARD_COUNT 50
#define X3_SAVE_IMAGE_SIZE 0x130B0

extern const ZsvTransfer x3_save_transfer;

/* The checksum the game stores in a save image (main/mcSaveImage.c, xglMcImageChecksum). */
int64_t x3_save_card_checksum(const void *image);
/* The save screen's check: Z_OK, Z_ERROR_FORMAT for a wrong size or mark, Z_ERROR_CORRUPT for a
 * wrong checksum. */
int x3_save_card_block_check(const void *image, size_t size);
/* The files of a save folder as the game writes them, from the bytes of mnu\us\icon.bin, for save
 * number slot and its image: see ZsvTransfer.folder_files. */
int x3_save_card_folder_files(const uint8_t *card_data, size_t card_size, int slot, const uint8_t *image,
                              uint32_t size, ZsvCardFile *files, int max, int *count);

#ifdef __cplusplus
}
#endif

#endif
