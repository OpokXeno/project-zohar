/* Moving a game's saves between its save store (zohar/zsv.h) and the console's memory cards
 * (zohar/zsv_card.h).
 *
 * On a card, a game keeps each save in a folder named by the game's prefix and the two digits of
 * its number. Inside, the file named like the folder is the save block, the same bytes as the
 * payload of the store's slot of that number. The other files are the icons the console's
 * browser showed. A game describes this with a ZsvTransfer: the prefix, the slots it uses, the
 * check its save screen makes before a save loads, and the files of a folder it writes.
 *
 * Import reads any source zsv_card_read reads, takes each folder of the game, checks its block
 * and writes it into the slot of the same number. Export writes one slot as a .psu file or into a
 * card image, with the files the game itself writes beside the block. */
#ifndef ZOHAR_ZSV_TRANSFER_H
#define ZOHAR_ZSV_TRANSFER_H

#include "zohar/zbase.h"
#include "zohar/zsv.h"
#include "zohar/zsv_card.h"

ZOHAR_EXTERN_C_BEGIN

#define ZSV_TRANSFER_MAX_SLOTS 100
#define ZSV_TRANSFER_MAX_FILES 8

enum { ZSV_TRANSFER_PSU = 1, ZSV_TRANSFER_IMAGE = 2 };

typedef struct ZsvTransfer {
    const char *folder_prefix; /* "BASLUS-20469Xeno": a folder is this and two digits */
    int slot_first;            /* the slots the game's save screen uses: slot_first to */
    int slot_count;            /* slot_first + slot_count - 1, each its folder's number */
    /* The check of the game's save screen: Z_OK, Z_ERROR_FORMAT for a block of another size or
     * version, Z_ERROR_CORRUPT for a wrong checksum. */
    int (*block_check)(const void *block, size_t size);
    /* Opens the game's store for the saves of a program (the release's label, null for the one
     * the game's code follows). The caller closes it. Null when the store cannot be opened. */
    ZsvStore *(*store_open)(const char *program);
    /* Fills files with the files of the folder of slot for an export, in the order the game
     * writes them, the block (size bytes at block) among them, and sets *count. Names, modes
     * and times are set by the caller. main_pack is the converted data's main pack, which holds
     * the game's icon files. The data stay valid until the next call. Z_OK or the error. */
    int (*folder_files)(const char *main_pack, int slot, const uint8_t *block, uint32_t size, ZsvCardFile *files,
                        int max, int *count);
} ZsvTransfer;

/* What happened to one folder of the game in an import. */
typedef struct ZsvTransferEntry {
    char folder[33];
    int slot;
    int result; /* Z_OK imported, Z_ERROR_BUSY the slot holds a save and overwrite was off,
                 * Z_ERROR_FORMAT no block or a block of another size or version,
                 * Z_ERROR_CORRUPT a wrong checksum or damage the card's code could not repair,
                 * Z_ERROR_IO the slot could not be written */
} ZsvTransferEntry;

typedef struct ZsvTransferReport {
    int format;        /* ZSV_CARD_ */
    int folders_other; /* folders of other games, left alone */
    int imported;
    int entry_count;
    ZsvTransferEntry entries[ZSV_TRANSFER_MAX_SLOTS];
    uint32_t pages_corrected, pages_unreadable;
    int checksum;      /* a .max file: 1 when its CRC-32 matches, -1 when it does not, else 0 */
    char message[160]; /* why the source could not be read, or a note of the reader about it */
} ZsvTransferReport;

/* The slot of a folder name of the game, or -1. */
int zsv_transfer_slot_of(const ZsvTransfer *game, const char *folder_name);
/* Writes the folder name of a slot into name (at least 33 bytes). */
void zsv_transfer_folder_name(const ZsvTransfer *game, int slot, char *name);
/* Imports every save of the game in the source into the slot of its number. A slot that holds a
 * valid save is only replaced when overwrite is set. Z_OK when the source was read, whatever
 * each folder's result. */
int zsv_transfer_import(const ZsvTransfer *game, ZsvStore *store, const char *source, int overwrite,
                        ZsvTransferReport *report);
/* Writes a slot as a .psu file (ZSV_TRANSFER_PSU) or into a card image (ZSV_TRANSFER_IMAGE, a new
 * 8 MB card when target does not exist). The slot must hold a block that passes the game's check:
 * Z_ERROR_NOT_FOUND for an empty slot, Z_ERROR_CORRUPT for a damaged one. */
int zsv_transfer_export(const ZsvTransfer *game, ZsvStore *store, int slot, const char *target,
                        int format, const char *main_pack);

ZOHAR_EXTERN_C_END

#endif
