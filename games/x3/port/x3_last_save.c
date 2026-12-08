/* The disc of the newest save, for the title screen's disc picture (x3_last_save.h). */
#include "x3_last_save.h"

#include "main/mcSaveImage.h"
#include "x3_saves.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* The story progress from which the session's start asks for the second disc (synopsisShow). */
#define LAST_SAVE_DISC2_PROGRESS 0xF0
/* Where the story progress word lies in the save block: the story tables at 0x1838, the word at 0x14. */
#define LAST_SAVE_PROGRESS_OFFSET (offsetof(SaveImage, savedState) + offsetof(StateSaveImage, storyProgress))
_Static_assert(offsetof(SaveImage, savedState) == 0x1838, "the story tables of the save image lie at 0x1838");
_Static_assert(offsetof(StateSaveImage, storyProgress) == 0x14, "the story progress word lies at 0x14");

int x3_last_save_disc(void) {
    ZsvStore *store = x3_saves_store();
    ZsvSlotInfo info;
    uint64_t newest_time = 0;
    uint32_t newest_size = 0;
    int newest = 0;
    int found = 0;
    int count;
    int slot;
    unsigned char *block;
    int32_t progress;
    int disc = 1;

    if (store == 0)
        return 1;
    count = zsv_slot_count(store);
    /* The automatic save's slot first, then the numbered ones: a numbered slot written in the same
     * second as the automatic one is taken. */
    for (slot = ZSV_SLOT_AUTOSAVE; slot < count; slot++) {
        if (zsv_slot_info(store, slot, &info) != Z_OK || info.state != ZSV_SLOT_VALID)
            continue;
        if (info.size < LAST_SAVE_PROGRESS_OFFSET + sizeof(progress))
            continue;
        if (!found || info.write_time >= newest_time) {
            found = 1;
            newest = slot;
            newest_time = info.write_time;
            newest_size = info.size;
        }
    }
    if (!found)
        return 1;
    block = malloc(newest_size);
    if (block == 0)
        return 1;
    if (zsv_slot_read(store, newest, block, newest_size) == Z_OK) {
        memcpy(&progress, block + LAST_SAVE_PROGRESS_OFFSET, sizeof(progress));
        /* A negative word never comes from a save the game wrote: the start of a session asks for no disc then,
         * and the title keeps disc 1. */
        if (progress >= LAST_SAVE_DISC2_PROGRESS)
            disc = 2;
    }
    free(block);
    return disc;
}
