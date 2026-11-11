/* Saves of the original game on the console's memory cards, and the port's save slots.
 *
 * The game keeps each save in a folder of the card named BASLUS-20469Xeno and the two digits of
 * its slot (00 to 98). The folder holds three files: the save block itself under the folder's
 * own name, the browser description icon.sys and the browser's 3D icon. The save block is the
 * game's 0x163B0-byte record (main/save_block.h) and is the same bytes as the payload of the
 * port's slot of that number (x1_saves.h).
 *
 * Import reads any source zsv_card.h reads (card images, folder cards, .psu and .max files),
 * takes every folder of this game and checks its block as the save screen does before it lets a
 * save load: the size, the version 3 and the checksum. Export writes one slot as a .psu file or
 * into a card image. The two icon files come from the template data\carddata.new of the user's
 * converted disc data, with the slot's number written into the title as the game writes it. */
#ifndef X1_SAVE_CARD_H
#define X1_SAVE_CARD_H

#include "zohar/zsv.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define X1_SAVE_CARD_SLOTS 99
#define X1_SAVE_CARD_ICON_SYS_SIZE 964
#define X1_SAVE_CARD_ICON_MAX 0x20000

enum { X1_SAVE_CARD_PSU = 1, X1_SAVE_CARD_IMAGE = 2 };

/* The two icon files of a save folder, as the template holds them. */
typedef struct X1SaveIcons {
    uint8_t icon_sys[X1_SAVE_CARD_ICON_SYS_SIZE];
    uint32_t icon_size;
    uint8_t icon[X1_SAVE_CARD_ICON_MAX];
} X1SaveIcons;

/* What happened to one folder of the game in an import. */
typedef struct X1SaveImportEntry {
    char folder[33];
    int slot;
    int result; /* Z_OK imported, Z_ERROR_BUSY the slot holds a save and overwrite was off,
                 * Z_ERROR_FORMAT no block or a block of another size or version,
                 * Z_ERROR_CORRUPT a wrong checksum or damage the card's code could not repair,
                 * Z_ERROR_IO the slot could not be written */
} X1SaveImportEntry;

typedef struct X1SaveImportReport {
    int format;        /* ZSV_CARD_ */
    int folders_other; /* folders of other games, left alone */
    int imported;
    int entry_count;
    X1SaveImportEntry entries[X1_SAVE_CARD_SLOTS];
    uint32_t pages_corrected, pages_unreadable;
    int checksum;      /* a .max file: 1 when its CRC-32 matches, -1 when it does not (its saves are
                        * imported anyway, each block passes its own check first), else 0 */
    char message[160]; /* why the source could not be read, or a note of the reader about it */
} X1SaveImportReport;

/* The slot of a save folder name of this game, or -1. */
int x1_save_card_slot_of(const char *folder_name);
/* Writes the folder name of a slot into name (at least 19 bytes). */
void x1_save_card_folder_name(int slot, char *name);
/* The name of the 3D icon file. */
const char *x1_save_card_icon_name(void);
/* Checks a save block as the save screen does: Z_OK, Z_ERROR_FORMAT for a wrong size or version,
 * Z_ERROR_CORRUPT for a wrong checksum. */
int x1_save_card_block_check(const void *block, size_t size);
/* The checksum the game stores in a block of 0x163B0 bytes (main/file.c, FileCheckSumGet). */
int64_t x1_save_card_checksum(const void *block);

/* Takes the icon files out of the bytes of data\carddata.new. */
int x1_save_icons_from_template(const void *data, size_t size, X1SaveIcons *out);
/* Reads data\carddata.new from a main pack of the converted disc data. */
int x1_save_icons_load(const char *pack_path, X1SaveIcons *out);

/* Opens the store the game uses, in x1/saves of the user's data folder (zp_path). The caller
 * closes it. */
ZsvStore *x1_save_card_store_open(void);
/* Imports every save of the game in a card image, a folder card, a .psu or a .max file into the
 * slot of the same number. A slot that holds a valid save is only replaced when overwrite is set. The
 * result is Z_OK when the source was read, whatever each folder's result. */
int x1_save_card_import(ZsvStore *store, const char *source, int overwrite, X1SaveImportReport *report);
/* Writes a slot as a .psu file (X1_SAVE_CARD_PSU) or into a card image (X1_SAVE_CARD_IMAGE, a
 * new 8 MB card when target does not exist). The slot must hold a block that passes
 * x1_save_card_block_check. */
int x1_save_card_export(ZsvStore *store, int slot, const char *target, int format, const X1SaveIcons *icons);

#ifdef __cplusplus
}
#endif

#endif
