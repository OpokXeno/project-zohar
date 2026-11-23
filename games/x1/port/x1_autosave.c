/* The automatic save of Episode I (x1_autosave.h). */
#include "x1_autosave.h"

#include "x1_debug_actions.h"
#include "x1_module.h"
#include "x1_save_picture.h"
#include "x1_saves.h"
#include "x1_text.h"
#include "main/xgl_mc.h"

#include "zohar/zlog.h"
#include "zohar/zsv.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

const char *x1_autosave_wait_reason(void) {
    const char *reason = x1_debug_gate_wait_reason();

    if (reason != 0)
        return reason;
    switch (x1_GameAutosaveWait()) {
    case X1_AUTOSAVE_WAIT_SCRIPT: return "x1.debug.wait.script";
    case X1_AUTOSAVE_WAIT_BATTLE: return "x1.debug.wait.battle";
    case X1_AUTOSAVE_WAIT_DISC: return "x1.autosave.wait.disc";
    case X1_AUTOSAVE_WAIT_MENU: return "x1.debug.wait.menu";
    default: return 0;
    }
}

int x1_autosave_write(void) {
    static unsigned char block[MC_SAVE_DATA_SIZE];
    ZsvStore *store = x1_saves_store();
    ZsvSection sections[1];
    int result;
    int count;

    if (!store)
        return Z_ERROR_NOT_FOUND;
    x1_FileAutosaveBuild(block);
    /* The sharper picture taken with the block's thumbnail (x1_save_picture.h), then forgotten. */
    count = zgs_save_picture_sections(x1_save_picture_game(), block, MC_SAVE_DATA_SIZE, sections, 1);
    result = zsv_slot_write_sections(store, ZSV_SLOT_AUTOSAVE, block, MC_SAVE_DATA_SIZE, sections, count);
    zgs_save_picture_release(x1_save_picture_game());
    if (result != Z_OK)
        zlog_write(zlog_channel("x1"), ZLOG_ERROR, "autosave: the save cannot be written (%d)", result);
    return result;
}

int x1_autosave_slot_state(uint64_t *write_time) {
    ZsvStore *store = x1_saves_store();
    ZsvSlotInfo info;

    if (write_time)
        *write_time = 0;
    if (!store || zsv_slot_info(store, ZSV_SLOT_AUTOSAVE, &info) != Z_OK)
        return ZSV_SLOT_ABSENT;
    if (write_time)
        *write_time = info.write_time;
    return info.state;
}

int x1_autosave_entry_shown(void) {
    const ZGameRunArgs *session = x1_session();

    if (x1_autosave_slot_state(0) != ZSV_SLOT_ABSENT)
        return 1;
    return session && session->autosave_on && session->autosave_on(session->service_user);
}

int x1_save_anywhere_on(void) {
    const ZGameRunArgs *session = x1_session();

    return session && session->save_anywhere_on && session->save_anywhere_on(session->service_user);
}

int x1_autosave_read(void *block, unsigned size) {
    ZsvStore *store = x1_saves_store();

    if (!store)
        return Z_ERROR_NOT_FOUND;
    return zsv_slot_read(store, ZSV_SLOT_AUTOSAVE, block, size);
}

int x1_autosave_newer_than(int slot) {
    ZsvStore *store = x1_saves_store();
    ZsvSlotInfo info;
    uint64_t written;

    if (x1_autosave_slot_state(&written) != ZSV_SLOT_VALID)
        return 0;
    if (!store || zsv_slot_info(store, slot, &info) != Z_OK || info.state != ZSV_SLOT_VALID)
        return 1;
    return written >= info.write_time;
}

/* The texts drawn inside the game are the game's own, from its text tables (games/x1/text), not the program's
 * interface strings: they do not follow the interface language. */
void x1_autosave_entry_texts(char *label, char *empty, char *locked, int size) {
    snprintf(label, (size_t)size, "%s", x1_text(X1_TEXT_MAIN_AUTOSAVE_SLOT_LABEL));
    snprintf(empty, (size_t)size, "%s", x1_text(X1_TEXT_MAIN_AUTOSAVE_SLOT_EMPTY));
    snprintf(locked, (size_t)size, "%s", x1_text(X1_TEXT_MAIN_AUTOSAVE_SLOT_LOCKED));
}

void x1_autosave_age_text(char *out, int size) {
    uint64_t written;
    uint64_t now = (uint64_t)time(0);
    uint64_t age;

    out[0] = 0;
    if (size < 2 || x1_autosave_slot_state(&written) != ZSV_SLOT_VALID)
        return;
    age = now > written ? now - written : 0;
    if (age < 60)
        snprintf(out, (size_t)size, "%s", x1_text(X1_TEXT_MAIN_AUTOSAVE_AGE_NOW));
    else if (age < 3600)
        snprintf(out, (size_t)size, x1_text(X1_TEXT_MAIN_AUTOSAVE_AGE_MINUTES), (int)(age / 60));
    else if (age < 86400)
        snprintf(out, (size_t)size, x1_text(X1_TEXT_MAIN_AUTOSAVE_AGE_HOURS), (int)(age / 3600));
    else
        snprintf(out, (size_t)size, x1_text(X1_TEXT_MAIN_AUTOSAVE_AGE_DAYS), (int)(age / 86400));
}
