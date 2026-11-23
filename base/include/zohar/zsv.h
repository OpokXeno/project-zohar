/* Saves: numbered slots, one file per slot, in a folder of the user's data.
 *
 * A slot file wraps the game's own save block, unchanged, in a small container with a
 * content hash, and may carry sections after it: data of the program's own beside the block
 * (a sharper picture of the save, for one), each with a tag and a hash of its own. A write goes
 * to a new file first and keeps the previous slot file as a backup, so a failed write loses
 * nothing. Calls are for one thread at a time. */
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

/* Sections. A section is data of the program's own kept in the slot file after the save block, never
 * inside it, so the block stays the game's bytes and goes to and from the console's formats alone. Its
 * tag is four characters, the first in the lowest byte (ZSV_TAG). The block's own hash alone decides
 * whether a slot is valid: a damaged section is left out, with a warning on the save channel, and the
 * slot still loads. A reader skips the sections it does not know.
 *
 * Who a section belongs to is in its tag, so that a program that does not know a section still keeps
 * the rule. A tag whose last character is a capital letter belongs to the save block it was written
 * with (the picture of that save): a write of a new block drops it unless the write gives it again. A
 * tag whose last character is a small letter belongs to the slot: every write keeps it, unless the
 * write gives a section of the same tag, also when the program that writes does not know it. */
#define ZSV_TAG(a, b, c, d)                                                                                            \
    ((uint32_t)(uint8_t)(a) | ((uint32_t)(uint8_t)(b) << 8) | ((uint32_t)(uint8_t)(c) << 16) |                         \
     ((uint32_t)(uint8_t)(d) << 24))
#define ZSV_SECTION_KEPT(tag) (((tag) >> 24) >= 'a' && ((tag) >> 24) <= 'z')
/* The picture of the save (zsv_picture.h). */
#define ZSV_SECTION_PICTURE ZSV_TAG('P', 'I', 'C', 'T')
/* At most this many sections in a slot file, each of at most 16 MiB. */
enum { ZSV_SECTIONS_MAX = 32 };

typedef struct ZsvSection {
    uint32_t tag; /* not 0 */
    const void *data;
    uint32_t size;
} ZsvSection;

/* zsv_slot_write with sections: the block and the given sections, and the sections of the slot that
 * the rule above keeps, taken from the file a read of the slot reads. No two sections may share a
 * tag. zsv_slot_write is this with none. */
int zsv_slot_write_sections(ZsvStore *s, int slot, const void *block, uint32_t size, const ZsvSection *sections,
                            int count);
/* Reads the section of a tag from the file a read of the slot reads (a damaged slot file falls back to
 * its backup), without handing out the block. *size gets its size; with data null nothing more is
 * read. Z_ERROR_NOT_FOUND for no such section (or a damaged one, or no slot), Z_ERROR_RANGE when
 * capacity is smaller than the section, and the errors of zsv_slot_read. */
int zsv_slot_section(ZsvStore *s, int slot, uint32_t tag, void *data, uint32_t capacity, uint32_t *size);

ZOHAR_EXTERN_C_END

#endif
