/* The automatic save of Episode III (x3_autosave.h). */
#include "x3_autosave.h"

#include "x3_boot.h"
#include "x3_module.h"
#include "x3_overlay.h"
#include "x3_save_picture.h"
#include "x3_saves.h"
#include "x3_text.h"
#include "main/gameLoop.h"
#include "main/gameScene.h"
#include "main/mcSaveImage.h"
#include "main/xgl_cd.h"
#include "main/xgl_render.h"

#include "zohar/zlog.h"
#include "zohar/zsv.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

/* The step stack's top routine (main/gameRoutineStack.c). The stack keeps its top index private, and the entries above
 * the top stay set after a pop, so the port needs this one accessor from the game code. Weak: without it the wait
 * reason rests on the flags alone, which is a little less strict (see plan/_work/x3/reports/runglue.md). */
__attribute__((weak)) GameRoutine x3_gameRoutineCurrent(void);

/* Frames left of the cross fade or wipe (fixed slot 1) and of the global fade (fixed slot 2) of the filters
 * (main/filter.c). */
int x3_slotTransitionFramesLeft(void);
int x3_slotGlobalFadeFramesLeft(void);
/* The save screen's thumbnail encoder (main/saveScreen.c): encodes the 128 x 112 picture of the last finished frame. */
int x3_saveThumbnailEncode(int quality, unsigned char *jpegBuffer);

/* The loop flags (main/gameLoop.h and the steps of main/gameScene.c) under which the field step does not offer its
 * main menu or a save terminal its screen: 1 a place is loading, 8 the party switch, 0x800 the player is turned toward
 * a unit by a script, 0x4000 the start menu, 0x10000 a scripted battle is requested. LOOP_FLAG_ABORT and
 * LOOP_FLAG_BUSY (a battle or a place change has started), the pending place change and the temporary scene (the
 * save image would hold a way back) complete the list. */
#define CONTROL_LOADING 0x1
#define CONTROL_PARTY_SWITCH 0x8
#define CONTROL_BATTLE_REQUEST 0x10000
#define CONTROL_NO_MENU (LOOP_FLAG_START_MENU_OPEN | 0x800)
#define CONTROL_LEAVING (LOOP_FLAG_BUSY | LOOP_FLAG_ABORT | LOOP_FLAG_SLOT_CHANGE_PENDING)
/* The player unit's model flag that the field step and the save terminal test: the player takes the pad. */
#define MODEL_PLAYER_CONTROLLED 0x400000

const char *x3_autosave_wait_reason(void) {
    const unsigned int flags = (unsigned int)GAME_LOOP_BLOCK->loopFlags;
    const RgDispModel *player;
    GameRoutine routine;

    if (!x3_boot_in_game() || !(flags & LOOP_FLAG_SCENE_ENABLED))
        return "x3.autosave.wait.not_field";
    if (x3_overlay_current() == OVERLAY_MINIGAME)
        return "x3.autosave.wait.minigame";
    if (flags & (CONTROL_LEAVING | CONTROL_BATTLE_REQUEST))
        return "x3.autosave.wait.leaving";
    routine = x3_gameRoutineCurrent ? x3_gameRoutineCurrent() : x3_gameMainPlayStep;
    if (routine == x3_gameRequestContactBattle || routine == x3_gameRequestScriptedBattle ||
        routine == x3_gameRunBattle || routine == x3_gameSuspendPlaceScript)
        return "x3.autosave.wait.battle";
    if (routine != x3_gameMainPlayStep)
        return "x3.autosave.wait.loading";
    if (flags & (CONTROL_LOADING | CONTROL_PARTY_SWITCH | LOOP_FLAG_SCENE_RETURN))
        return "x3.autosave.wait.loading";
    if (flags & CONTROL_NO_MENU)
        return "x3.autosave.wait.menu";
    if (x3_slotTransitionFramesLeft() != 0 || x3_slotGlobalFadeFramesLeft() != 0 ||
        x3_xglRenderGlobalFadeValueGet() < 0)
        return "x3.autosave.wait.loading";
    player = x3_RgDispModelFindByKey(0);
    if (player == 0)
        return "x3.autosave.wait.no_player";
    if (!(player->modelFlags & MODEL_PLAYER_CONTROLLED) || player->block.player.mode != 0)
        return "x3.autosave.wait.script";
    return 0;
}

/* The bytes of the thumbnail in the image, and the buffer the encoder writes to (the save screen takes 0xE000 bytes). */
#define THUMBNAIL_BYTES 0x1000
#define THUMBNAIL_BUFFER_BYTES 0xE000

/* The image the save screen would write here, the game's state left as it was: the screen's own steps (the
 * thumbnail encoded at quality 75 and lowered by 25 until it fits, the sharper picture taken beside it, then
 * x3_xglMcImagePack) run on the live image, which is put back afterwards. */
static void build_image(unsigned char *image) {
    static SaveImage live;
    static unsigned char thumbnail[THUMBNAIL_BUFFER_BYTES];
    int quality = 75;

    memcpy(&live, &x3_gSaveImage, sizeof(live));
    memset(thumbnail, 0, sizeof(thumbnail));
    /* The encoder takes quality 10 from 0 down, so the last pass is the one at 0. */
    while (x3_saveThumbnailEncode(quality, thumbnail) > THUMBNAIL_BYTES && quality > 0)
        quality -= 25;
    zgs_save_picture_take(x3_save_picture_game(), thumbnail);
    memcpy(x3_gSaveThumbnailEncoded, thumbnail, THUMBNAIL_BYTES);
    x3_xglMcImagePack();
    memcpy(image, &x3_gSaveImage, sizeof(live));
    memcpy(&x3_gSaveImage, &live, sizeof(live));
}

int x3_autosave_write(void) {
    static unsigned char image[sizeof(SaveImage)];
    ZsvStore *store = x3_saves_store();
    ZsvSection sections[1];
    int result;
    int count;

    if (!store)
        return Z_ERROR_NOT_FOUND;
    build_image(image);
    /* The sharper picture taken with the image's thumbnail (x3_save_picture.h), then forgotten. */
    count = zgs_save_picture_sections(x3_save_picture_game(), image, sizeof(image), sections, 1);
    result = zsv_slot_write_sections(store, ZSV_SLOT_AUTOSAVE, image, sizeof(image), sections, count);
    zgs_save_picture_release(x3_save_picture_game());
    if (result != Z_OK)
        zlog_write(zlog_channel("x3"), ZLOG_ERROR, "autosave: the save cannot be written (%d)", result);
    return result;
}

int x3_autosave_slot_state(uint64_t *write_time) {
    ZsvStore *store = x3_saves_store();
    ZsvSlotInfo info;

    if (write_time)
        *write_time = 0;
    if (!store || zsv_slot_info(store, ZSV_SLOT_AUTOSAVE, &info) != Z_OK)
        return ZSV_SLOT_ABSENT;
    if (write_time)
        *write_time = info.write_time;
    return info.state;
}

int x3_autosave_entry_shown(void) {
    const ZGameRunArgs *session = x3_session();

    if (x3_autosave_slot_state(0) != ZSV_SLOT_ABSENT)
        return 1;
    return session && session->autosave_on && session->autosave_on(session->service_user);
}

int x3_save_anywhere_on(void) {
    const ZGameRunArgs *session = x3_session();

    return session && session->save_anywhere_on && session->save_anywhere_on(session->service_user);
}

int x3_save_anywhere_field_ready(void) {
    const unsigned int flags = (unsigned int)GAME_LOOP_BLOCK->loopFlags;
    const RgDispModel *player;
    GameRoutine routine;

    if (!x3_boot_in_game() || !(flags & LOOP_FLAG_SCENE_ENABLED))
        return 0;
    if (x3_overlay_current() == OVERLAY_MINIGAME)
        return 0;
    if (flags & (CONTROL_LEAVING | CONTROL_BATTLE_REQUEST | CONTROL_LOADING | CONTROL_PARTY_SWITCH |
                 LOOP_FLAG_SCENE_RETURN | CONTROL_NO_MENU))
        return 0;
    routine = x3_gameRoutineCurrent ? x3_gameRoutineCurrent() : x3_gameMainPlayStep;
    if (routine != x3_gameMainPlayStep)
        return 0;
    player = x3_RgDispModelFindByKey(0);
    if (player == 0 || !(player->modelFlags & MODEL_PLAYER_CONTROLLED) || player->block.player.mode != 0)
        return 0;
    return 1;
}

const char *x3_save_anywhere_label(void) {
    return x3_text(X3_TEXT_MAIN_SAVE_ANYWHERE_MENU_LABEL);
}

const char *x3_save_anywhere_help(void) {
    return x3_text(X3_TEXT_MAIN_SAVE_ANYWHERE_MENU_HELP);
}

int x3_autosave_read(void *image, unsigned size) {
    ZsvStore *store = x3_saves_store();

    if (!store)
        return Z_ERROR_NOT_FOUND;
    return zsv_slot_read(store, ZSV_SLOT_AUTOSAVE, image, size);
}

int x3_autosave_newer_than(int save_number) {
    ZsvStore *store = x3_saves_store();
    ZsvSlotInfo info;
    uint64_t written;

    if (x3_autosave_slot_state(&written) != ZSV_SLOT_VALID)
        return 0;
    /* The card's save number n is the store's slot n (engine/support/zgs_card.c). */
    if (!store || zsv_slot_info(store, save_number, &info) != Z_OK || info.state != ZSV_SLOT_VALID)
        return 1;
    return written >= info.write_time;
}

/* The texts drawn inside the game are the game's own, from its text tables (games/x3/text), not the program's
 * interface strings: they do not follow the interface language. */
void x3_autosave_entry_texts(unsigned char *label, unsigned char *empty, unsigned char *locked, int size) {
    snprintf((char *)label, (size_t)size, "%s", x3_text(X3_TEXT_MAIN_AUTOSAVE_SLOT_LABEL));
    snprintf((char *)empty, (size_t)size, "%s", x3_text(X3_TEXT_MAIN_AUTOSAVE_SLOT_EMPTY));
    snprintf((char *)locked, (size_t)size, "%s", x3_text(X3_TEXT_MAIN_AUTOSAVE_SLOT_LOCKED));
}

void x3_autosave_age_text(unsigned char *out, int size) {
    char *text = (char *)out;
    uint64_t written;
    uint64_t now = (uint64_t)time(0);
    uint64_t age;

    out[0] = 0;
    if (size < 2 || x3_autosave_slot_state(&written) != ZSV_SLOT_VALID)
        return;
    age = now > written ? now - written : 0;
    if (age < 60)
        snprintf(text, (size_t)size, "%s", x3_text(X3_TEXT_MAIN_AUTOSAVE_AGE_NOW));
    else if (age < 3600)
        snprintf(text, (size_t)size, x3_text(X3_TEXT_MAIN_AUTOSAVE_AGE_MINUTES), (int)(age / 60));
    else if (age < 86400)
        snprintf(text, (size_t)size, x3_text(X3_TEXT_MAIN_AUTOSAVE_AGE_HOURS), (int)(age / 3600));
    else
        snprintf(text, (size_t)size, x3_text(X3_TEXT_MAIN_AUTOSAVE_AGE_DAYS), (int)(age / 86400));
}
