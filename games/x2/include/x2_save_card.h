/* The game's saves on the console's memory cards, for the program's Saves page.
 *
 * The game keeps each save in a folder of the card named BASLUS-20892Xeno2 and the two digits of
 * its number, 01 to 20 as its save screen shows them. The folder holds the save image under the
 * folder's own name (main/xgl_mc_request.h, 0x5160 bytes), the browser's description icon.sys,
 * the three icons system.ico, copy.ico and delete.ico, and dummy.bin, which fills the folder to
 * a fixed size. The icon files come from the disc file carddata.bin, which the save screen loads
 * whole; the number of the save and its play time are written into icon.sys as the game writes
 * them (main/xgl_mc_request.c, xglMcSetEntryNumbers). The image is checked as the save screen
 * checks it before a save loads: its size, the marker 200 and the checksum. */
#ifndef X2_SAVE_CARD_H
#define X2_SAVE_CARD_H

#include "zohar/zsv_transfer.h"

#ifdef __cplusplus
extern "C" {
#endif

#define X2_SAVE_CARD_FIRST 1
#define X2_SAVE_CARD_COUNT 20
#define X2_SAVE_IMAGE_SIZE 0x5160

extern const ZsvTransfer x2_save_transfer;

/* The checksum the game stores in a save image (main/pt_member.c, saveChecksum). */
int64_t x2_save_card_checksum(const void *image);
/* The save screen's check: Z_OK, Z_ERROR_FORMAT for a wrong size or marker, Z_ERROR_CORRUPT for a
 * wrong checksum. */
int x2_save_card_block_check(const void *image, size_t size);
/* The files of a save folder as the game writes them, from the bytes of carddata.bin, for save
 * number slot and its image: see ZsvTransfer.folder_files. */
int x2_save_card_folder_files(const uint8_t *card_data, size_t card_size, int slot, const uint8_t *image,
                              uint32_t size, ZsvCardFile *files, int max, int *count);

#ifdef __cplusplus
}
#endif

#endif
