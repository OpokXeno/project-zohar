/* Saves: numbered slots, one file per slot, in a folder of the user's data.
 *
 * A slot file wraps the game's own save block, unchanged, in a small container with a
 * content hash. A write goes to a new file first and keeps the previous slot file as a
 * backup, so a failed write loses nothing. Calls are for one thread at a time. */
#ifndef ZOHAR_ZSV_H
#define ZOHAR_ZSV_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

typedef struct ZsvStore ZsvStore;

/* ZSV_SLOT_OTHER_DATA_SET: a whole slot file of the same game written for another data set
 * (another disc release, whose save block may differ). It is not read. A write to the slot keeps
 * it as the slot's backup. */
enum { ZSV_SLOT_ABSENT = 0, ZSV_SLOT_VALID = 1, ZSV_SLOT_CORRUPT = 2, ZSV_SLOT_OTHER_DATA_SET = 3 };

/* The automatic save's slot: one more slot of every store, beside the numbered ones, in the file
 * autosave.zsav. It is not counted by zsv_slot_count. The slot functions take it as a slot number. */
enum { ZSV_SLOT_AUTOSAVE = -1 };

typedef struct ZsvSlotInfo {
    int state;           /* ZSV_SLOT_ */
    uint32_t size;       /* payload bytes */
    uint64_t write_time; /* seconds since 1970 UTC */
    bool from_backup;    /* the slot file was damaged and the backup is what will be read */
} ZsvSlotInfo;

/* Opens the store in a folder, which is created. game_id has at most 8 characters and
 * data_set_id at most 16. Both are written into every slot file, and a slot file is read only
 * when both match the store's. */
ZsvStore *zsv_store_open(const char *folder, const char *game_id, const char *data_set_id, int slot_count);
void zsv_store_close(ZsvStore *s);
int zsv_slot_count(const ZsvStore *s);
int zsv_slot_info(ZsvStore *s, int slot, ZsvSlotInfo *out);
/* Reads the payload. size must be the payload's size. A damaged slot file falls back to its backup.
 * Z_ERROR_UNSUPPORTED for a slot of another data set. */
int zsv_slot_read(ZsvStore *s, int slot, void *block, uint32_t size);
int zsv_slot_write(ZsvStore *s, int slot, const void *block, uint32_t size);
int zsv_slot_delete(ZsvStore *s, int slot);

ZOHAR_EXTERN_C_END

#endif
