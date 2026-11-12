/*
 * The debug menu of the field loop (game mode 8, GameModeDebugMenu of main/game.c): six
 * pages over the paused field, cycled with L1 and R1. Its text is drawn with
 * xglFontDebugPrintf, which shows only while the font's debug print is on.
 */
#include "common.h"
#include "shared.h"
#include "game_debug_menu.h"
#include "main/game_debug_menu.h"

#include "x1_original_defect.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"

char x1_hexIdFormat[];

/*
 * The visibility of each map unit as the flag page found it on its first call, one bit per
 * unit. The original kept these two words in the field loop record at +0x29F90, over the
 * first bytes of the encounter record (the monster set, the battle map and the side), so
 * that opening the flag page changed what the next battle of the debug menu's Run battle
 * row met. The port keeps them here: the encounter record is a record of its own with
 * named members, and the bit masks cannot be written over them.
 */
static unsigned int mapUnitFlag4Clear[MAP_UNIT_COUNT / 32];

static const char *tbl_0_00367A50[7] = {x1_cfCameraSwitchLabel,   x1_modelNumberTagLabel, x1_snapCreditLabel, x1_snapQualityLabel,
                                        x1_modelNumberCheckLabel, x1_alphaOnCaptureLabel, x1_discCheckLabel};

static const char *tbl_1_00367A70[10] = {
    x1_changeMapLabel, x1_changeLeaderLabel, x1_runBattleLabel, x1_snapLabel,     x1_modelFolderLabel,
    x1_mapFolderLabel, x1_sceneFolderLabel,  x1_runCfLabel,     x1_runEventLabel, x1_scanlineInterpolationLabel};

/*
 * Debug resource page: Cross dumps the resources, and the page shows the
 * work-area end and the in-use id of the first 16 actors.
 */
static void PauseMenuPage0(void) {
    int y;
    int i;

    if (x1_PadData[0].pressed & PAD_CROSS) {
        x1_GameResourceDump(0);
    }

    /* The end of the work area, as its reference in the game memory range (the original
     * printed its address). */
    x1_xglFontDebugPrintf(136, 52, "WrkEnd:%8x", (unsigned int)zref_from_ptr(x1_WorkEnd));

    y = 64;
    for (i = 0; i < 16; i++) {
        x1_xglFontDebugPrintf(8, y, x1_hexIdFormat, x1_actor[i].inUseId);
        y += 8;
    }

    x1_GameResourceDump(1);
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
/* JP: ディスクチェック
 * EN: Disc check */
const char x1_discCheckLabel[17] = "\245\307\245\243\245\271\245\257\245\301\245\247\245\303\245\257";

/* JP: キャプチャ時のα
 * EN: Alpha on capture */
const char x1_alphaOnCaptureLabel[17] = "\245\255\245\343\245\327\245\301\245\343\273\376\244\316\246\301";

/* JP: モデル番号チェック
 * EN: Model number check */
const char x1_modelNumberCheckLabel[19] = "\245\342\245\307\245\353\310\326\271\346\245\301\245\247\245\303\245\257";

/* JP: スナップ品質
 * EN: Snap quality */
const char x1_snapQualityLabel[13] = "\245\271\245\312\245\303\245\327\311\312\274\301";

/* JP: スナップクレジット
 * EN: Snap credit */
const char x1_snapCreditLabel[19] = "\245\271\245\312\245\303\245\327\245\257\245\354\245\270\245\303\245\310";

/* JP: モデル番号タグ
 * EN: Model number tag */
const char x1_modelNumberTagLabel[15] = "\245\342\245\307\245\353\310\326\271\346\245\277\245\260";

/* JP: ＣＦカメラ切り替え
 * EN: CF camera switch */
const char x1_cfCameraSwitchLabel[19] = "\243\303\243\306\245\253\245\341\245\351\300\332\244\352\302\330\244\250";

/* JP: ＝＝　デバッグフラグ　＝＝
 * EN: == Debug flags == */
const char x1_debugFlagsHeaderLabel[27] =
    "\241\341\241\341\241\241\245\307\245\320\245\303\245\260\245\325\245\351\245\260\241\241\241\341\241\341";

/*
 * Debug flag page. The first call sets each actor's and map unit's bit in the
 * saved masks to 1 when the unit is not hidden. Up and Down move the cursor,
 * and Left, Right or Circle toggles the highlighted flag.
 */
static void PauseMenuPage2(void) {
    int i;
    int y;
    int step;
    int stepMagnitude;
    int quality;
    unsigned int right;
    unsigned int left;
    unsigned int *word;
    unsigned int bit;

    if (x1_GameLoopState.debug_menu.fields.page_initialized == 0) {
        int slot;
        x1_GameLoopState.debug_menu.fields.page_initialized = 1;
        x1_GameLoopState.debug_work.menu.target.model_number_check = MODEL_CHECK_ACTOR;
        for (slot = 0; slot < ACTOR_COUNT; slot++) {
            word = &x1_GameLoopState.debug_work.menu.scratch.actor_flag8_clear[slot >> 5];
            bit = 1 << (slot & 0x1f);
            if (x1_actor[slot].flags & ACTOR_CHECK_HIDDEN) {
                *word &= ~bit;
            } else {
                *word |= bit;
            }
        }
        for (slot = 0; slot < MAP_UNIT_COUNT; slot++) {
            word = &mapUnitFlag4Clear[slot >> 5];
            bit = 1 << (slot & 0x1f);
            if (x1_MapUnit[slot].flags & MAP_UNIT_CHECK_HIDDEN) {
                *word &= ~bit;
            } else {
                *word |= bit;
            }
        }
    }

    /* Move the cursor, wrapping at both ends. */
    if (x1_PadData[0].repeated & PAD_UP) {
        x1_GameLoopState.debug_work.menu.cursor--;
    }
    if (x1_PadData[0].repeated & PAD_DOWN) {
        x1_GameLoopState.debug_work.menu.cursor++;
    }
    if (x1_GameLoopState.debug_work.menu.cursor < 0) {
        x1_GameLoopState.debug_work.menu.cursor = DEBUG_FLAG_COUNT - 1;
    }
    if (x1_GameLoopState.debug_work.menu.cursor >= DEBUG_FLAG_COUNT) {
        x1_GameLoopState.debug_work.menu.cursor = 0;
    }

    /* Apply the change to the highlighted row. */
    switch (x1_GameLoopState.debug_work.menu.cursor) {
    case DEBUG_FLAG_ROW_CF_CAMERA_SWITCH:
        if (x1_PadData[0].repeated & (PAD_LEFT | PAD_RIGHT | PAD_CIRCLE)) {
            x1_GameLoopState.camera_flags ^= CF_CAMERA_SWITCH;
        }
        break;
    case DEBUG_FLAG_ROW_MODEL_NUMBER_TAG:
        if (x1_PadData[0].repeated & (PAD_LEFT | PAD_RIGHT | PAD_CIRCLE)) {
            x1_GameLoopState.flags ^= RUNTIME_MODEL_NUMBER_TAG;
        }
        break;
    case DEBUG_FLAG_ROW_SNAP_CREDIT:
        if (x1_PadData[0].repeated & (PAD_LEFT | PAD_RIGHT | PAD_CIRCLE)) {
            x1_SnapDrawCreditFlag ^= 1;
        }
        break;
    case DEBUG_FLAG_ROW_SNAP_QUALITY: {
        int step;
        int quality;
        unsigned int right;
        unsigned int left;

        stepMagnitude = 1;
        right = x1_PadData[0].repeated & PAD_RIGHT;
        left = x1_PadData[0].repeated & PAD_LEFT;
        step = right != 0;
        if (left) {
            step = -stepMagnitude;
        }
        quality = step + x1_GameLoopState.snapshot_slot;
        if (quality < SNAP_QUALITY_MIN) {
            quality = SNAP_QUALITY_MIN;
        }
        if (quality > SNAP_QUALITY_MAX) {
            quality = SNAP_QUALITY_MAX;
        }
        x1_GameLoopState.snapshot_slot = quality;
        break;
    }
    case DEBUG_FLAG_ROW_MODEL_NUMBER_CHECK:
        right = x1_PadData[0].repeated & PAD_RIGHT;
        left = x1_PadData[0].repeated & PAD_LEFT;
        step = right != 0;
        if (left) {
            step = -1;
        }
        if (x1_PadData[0].pressed & PAD_CROSS) {
            x1_GameLoopState.debug_work.menu.target.model_number_check ^= MODEL_CHECK_KIND_FLIP;
        }
        x1_GameLoopState.debug_work.menu.target.model_number_check += step;
        /* Circle hides every actor and map unit, then shows only the target. */
        if (x1_PadData[0].buttons & PAD_CIRCLE) {
            int slot;
            unsigned int kind;

            for (slot = 0; slot < ACTOR_COUNT; slot++) {
                x1_actor[slot].flags |= ACTOR_CHECK_HIDDEN;
            }
            for (slot = 0; slot < MAP_UNIT_COUNT; slot++) {
                x1_MapUnit[slot].flags |= MAP_UNIT_CHECK_HIDDEN;
            }
            kind = x1_GameLoopState.debug_work.menu.target.model_number_check & MODEL_CHECK_KIND_MASK;
            slot = x1_GameLoopState.debug_work.menu.target.model_number_check & MODEL_CHECK_INDEX_MASK;
            /* The index goes to 255 and the tables have 64 entries. The original cleared the
             * flag of a record behind the table; a number past the table shows nothing here. */
            if ((kind == MODEL_CHECK_ACTOR && slot >= ACTOR_COUNT) ||
                (kind == MODEL_CHECK_MAP_UNIT && slot >= MAP_UNIT_COUNT)) {
                static int reported;

                if (!reported) {
                    reported = 1;
                    X1_ORIGINAL_DEFECT(
                        B13, "debug flag page, model number check: a number past the actor or map unit table");
                }
                kind = 0;
            }
            switch (kind) {
            case MODEL_CHECK_ACTOR: x1_actor[slot].flags &= ~ACTOR_CHECK_HIDDEN; break;
            case MODEL_CHECK_MAP_UNIT: x1_MapUnit[slot].flags &= ~MAP_UNIT_CHECK_HIDDEN; break;
            }
        }
        /* Releasing Circle restores each unit's visibility from the saved masks. */
        if (x1_PadData[0].released & PAD_CIRCLE) {
            int slot;
            unsigned int *saved;
            unsigned int (*actorSaved)[2];
            unsigned int clearMask;

            for (slot = 0; slot < ACTOR_COUNT; slot++) {
                unsigned int bit = 1 << (slot & 0x1f);
                clearMask = ~ACTOR_CHECK_HIDDEN;
                actorSaved = &x1_GameLoopState.debug_work.menu.scratch.actor_flag8_clear;
                if ((*actorSaved)[slot >> 5] & bit) {
                    x1_actor[slot].flags &= clearMask;
                } else {
                    x1_actor[slot].flags |= ACTOR_CHECK_HIDDEN;
                }
            }
            saved = mapUnitFlag4Clear;
            clearMask = ~MAP_UNIT_CHECK_HIDDEN;
            for (slot = 0; slot < MAP_UNIT_COUNT; slot++) {
                if (saved[slot >> 5] & (1 << (slot & 0x1f))) {
                    x1_MapUnit[slot].flags &= clearMask;
                } else {
                    x1_MapUnit[slot].flags |= MAP_UNIT_CHECK_HIDDEN;
                }
            }
        }
        break;
    case DEBUG_FLAG_ROW_ALPHA_ON_CAPTURE:
        if (x1_PadData[0].repeated & (PAD_LEFT | PAD_RIGHT | PAD_CIRCLE)) {
            x1_GameLoopState.flags ^= RUNTIME_CAPTURE_ALPHA;
        }
        break;
    case DEBUG_FLAG_ROW_DISC_CHECK:
        if (x1_PadData[0].repeated & (PAD_LEFT | PAD_RIGHT | PAD_CIRCLE)) {
            x1_GameDiskChangeT10K ^= 1;
        }
        break;
    }

    /* Draw the header, then one row per flag with the cursor on the selected row. */
    x1_xglFontDebugPrintf(8, 52, x1_debugFlagsHeaderLabel);
    y = 64;
    for (i = 0; i < DEBUG_FLAG_COUNT; i++) {
        if (i == x1_GameLoopState.debug_work.menu.cursor) {
            x1_xglFontDebugPrintf(16, y, x1_fullWidthCursorText);
        }
        x1_xglFontDebugPrintf(32, y, tbl_0_00367A50[i]);
        switch (i) {
        case DEBUG_FLAG_ROW_CF_CAMERA_SWITCH:
            x1_xglFontDebugPrintf(128, y + 3, x1_hexDigitFormat, (x1_GameLoopState.camera_flags >> 1) & 1);
            break;
        case DEBUG_FLAG_ROW_MODEL_NUMBER_TAG:
            x1_xglFontDebugPrintf(128, y + 3, x1_hexDigitFormat, (x1_GameLoopState.flags >> 2) & 1);
            break;
        case DEBUG_FLAG_ROW_SNAP_CREDIT: x1_xglFontDebugPrintf(128, y + 3, x1_hexDigitFormat, x1_SnapDrawCreditFlag); break;
        case DEBUG_FLAG_ROW_SNAP_QUALITY:
            x1_xglFontDebugPrintf(128, y + 3, x1_snapQualityFormat, x1_GameLoopState.snapshot_slot);
            break;
        case DEBUG_FLAG_ROW_MODEL_NUMBER_CHECK:
            x1_xglFontDebugPrintf(128, y + 3, x1_hexIdFormat, x1_GameLoopState.debug_work.menu.target.model_number_check);
            break;
        case DEBUG_FLAG_ROW_ALPHA_ON_CAPTURE:
            x1_xglFontDebugPrintf(128, y + 3, x1_hexDigitFormat, (x1_GameLoopState.flags >> 25) & 1);
            break;
        case DEBUG_FLAG_ROW_DISC_CHECK: x1_xglFontDebugPrintf(128, y + 3, x1_hexDigitFormat, x1_GameDiskChangeT10K); break;
        }
        y += 12;
    }
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
char x1_hexIdFormat[8] = "%4x";

/* JP: 走査線補完
 * EN: Scanline interpolation */
const char x1_scanlineInterpolationLabel[11] = "\301\366\272\272\300\376\312\344\264\260";

/* JP: イベント実行
 * EN: Run event */
const char x1_runEventLabel[13] = "\245\244\245\331\245\363\245\310\274\302\271\324";

/* JP: ＣＦ実行
 * EN: Run CF */
const char x1_runCfLabel[9] = "\243\303\243\306\274\302\271\324";

/* JP: シーンフォルダ
 * EN: Scene folder */
const char x1_sceneFolderLabel[15] = "\245\267\241\274\245\363\245\325\245\251\245\353\245\300";

/* JP: マップフォルダ
 * EN: Map folder */
const char x1_mapFolderLabel[15] = "\245\336\245\303\245\327\245\325\245\251\245\353\245\300";

/* JP: モデルフォルダ
 * EN: Model folder */
const char x1_modelFolderLabel[15] = "\245\342\245\307\245\353\245\325\245\251\245\353\245\300";

/* JP: スナップ
 * EN: Snap */
const char x1_snapLabel[9] = "\245\271\245\312\245\303\245\327";

/* JP: バトル実行
 * EN: Run battle */
const char x1_runBattleLabel[11] = "\245\320\245\310\245\353\274\302\271\324";

/* JP: リーダー変更
 * EN: Change leader */
const char x1_changeLeaderLabel[13] = "\245\352\241\274\245\300\241\274\312\321\271\271";

/* JP: マップ変更
 * EN: Change map */
const char x1_changeMapLabel[11] = "\245\336\245\303\245\327\312\321\271\271";

/* JP: ＝　デバッグメニュー　＝
 * EN: = Debug menu = */
const char x1_debugMenuHeaderLabel[25] =
    "\241\341\241\241\245\307\245\320\245\303\245\260\245\341\245\313\245\345\241\274\241\241\241\341";

const char x1_memoryUsedFormat[16] = "USED  :%9d";

const char x1_memoryRemainFormat[16] = "REMAIN:%9d";

const char x1_snapShotFileNameFormat[16] = "game%c000";

const char x1_dataDirectoryPath[16] = "data\\[path]";

const char x1_dataTestDirectoryPath[24] = "data\\test\\[path]";

/* JP: あり(DISP1)
 * EN: Yes (DISP1) */
const char x1_yesDisp1Text[12] = "\244\242\244\352(DISP1)";

/* JP: あり(SOFT)
 * EN: Yes (SOFT) */
const char x1_yesSoftText[11] = "\244\242\244\352(SOFT)";

/* JP: プレイヤー位置
 * EN: Player position */
const char x1_playerPositionLabel[15] = "\245\327\245\354\245\244\245\344\241\274\260\314\303\326";

/* JP: ＞
 * EN: > */
char x1_fullWidthCursorText[3] = "\241\344";

char x1_hexDigitFormat[4] = "%1x";

char x1_snapQualityFormat[4] = "%3d";

/* Text: {glyph 17} */
char x1_memoryUsedGlyph[3] = "\033\021";

char x1_debugCursorText[2] = ">";

char x1_mapChangeIdNameFormat[7] = "%4d.%s";

char x1_debugPathFormat[3] = "%s";

char x1_scriptJumpIdFormat[4] = "%4d";

/*
 * Debug menu page of actions and folders. Up and Down move the cursor, Left and
 * Right change the highlighted value (Cross multiplies the step), and Circle runs
 * the highlighted action. Each row shows its current value.
 */
static void PauseMenuPage3(void) {
    int i;
    int y;
    int dir;
    int number;
    int last;
    int used;
    int remain;
    unsigned int repeat;
    Actor *player;
    LayoutHeader *header;
    const char *text;

    if (x1_GameLoopState.debug_menu.fields.page_initialized == 0) {
        x1_GameLoopState.debug_menu.fields.page_initialized = 1;
        x1_GameLoopState.debug_work.menu.target.map_change_id = x1_GameLoopState.map_number;
        x1_GameLoopState.debug_work.menu.leader_battle_id = x1_PartyDataGet()->leader_battle_id;
        x1_GameLoopState.debug_work.menu.scratch.script_jump.cf_id = 0;
        x1_GameLoopState.debug_work.menu.scratch.script_jump.event_id = 0;
    }

    repeat = x1_PadData[0].repeated;
    if (repeat & PAD_UP) {
        x1_GameLoopState.debug_work.menu.cursor--;
    }
    if (repeat & PAD_DOWN) {
        x1_GameLoopState.debug_work.menu.cursor++;
    }
    if (x1_GameLoopState.debug_work.menu.cursor < 0) {
        x1_GameLoopState.debug_work.menu.cursor = DEBUG_ROW_COUNT - 1;
    }
    if (x1_GameLoopState.debug_work.menu.cursor >= DEBUG_ROW_COUNT) {
        x1_GameLoopState.debug_work.menu.cursor = 0;
    }

    dir = 0;
    if (repeat & PAD_LEFT) {
        dir = -1;
    }
    if (repeat & PAD_RIGHT) {
        dir = 1;
    }
    if (x1_PadData[0].buttons & PAD_CROSS) {
        dir *= DEBUG_FAST_STEP;
    }
    if (dir != 0) {
        switch (x1_GameLoopState.debug_work.menu.cursor) {
        case DEBUG_ROW_CHANGE_MAP:
            for (;;) {
                x1_GameLoopState.debug_work.menu.target.map_change_id += dir;
                if (x1_GameLoopState.debug_work.menu.target.map_change_id < 0) {
                    x1_GameLoopState.debug_work.menu.target.map_change_id = MAP_COUNT - 1;
                }
                if (x1_GameLoopState.debug_work.menu.target.map_change_id >= MAP_COUNT) {
                    x1_GameLoopState.debug_work.menu.target.map_change_id = 0;
                }
                if (x1_MapGetName(x1_GameLoopState.debug_work.menu.target.map_change_id) == 0) {
                    dir = dir > 0 ? 1 : -1;
                    continue;
                }
                break;
            }
            break;
        case DEBUG_ROW_CHANGE_LEADER: x1_GameLoopState.debug_work.menu.leader_battle_id += dir; break;
        case DEBUG_ROW_SNAP:
            number = x1_GameSnapShotNumber(-1) + dir;
            if (number < 0) {
                number = 0;
            }
            x1_GameSnapShotNumber(number < SNAPSHOT_NUMBER_COUNT ? number : SNAPSHOT_NUMBER_COUNT - 1);
            break;
        case DEBUG_ROW_MODEL_FOLDER: x1_ModelPath = (x1_ModelPath + dir) & 1; break;
        case DEBUG_ROW_MAP_FOLDER:
            x1_UseTestPath = (x1_UseTestPath + dir + DEBUG_MAP_PATH_COUNT) % DEBUG_MAP_PATH_COUNT;
            break;
        case DEBUG_ROW_SCENE_FOLDER:
            x1_ScenePath = (x1_ScenePath + dir + DEBUG_SCENE_PATH_COUNT) % DEBUG_SCENE_PATH_COUNT;
            break;
        case DEBUG_ROW_RUN_CF:
            x1_GameLoopState.debug_work.menu.scratch.script_jump.cf_id =
                (x1_GameLoopState.debug_work.menu.scratch.script_jump.cf_id + dir + SCRIPT_JUMP_ID_COUNT) % SCRIPT_JUMP_ID_COUNT;
            break;
        case DEBUG_ROW_RUN_EVENT:
            x1_GameLoopState.debug_work.menu.scratch.script_jump.event_id =
                (x1_GameLoopState.debug_work.menu.scratch.script_jump.event_id + dir + SCRIPT_JUMP_ID_COUNT) % SCRIPT_JUMP_ID_COUNT;
            break;
        case DEBUG_ROW_SCANLINE_INTERPOLATION:
            x1_ScanLineInterpolate = (x1_ScanLineInterpolate + dir + SCANLINE_MODE_COUNT) % SCANLINE_MODE_COUNT;
            break;
        }
    }

    /* Circle runs the action of the highlighted row. */
    if (x1_PadData[0].pressed & PAD_CIRCLE) {
        switch (x1_GameLoopState.debug_work.menu.cursor) {
        case DEBUG_ROW_CHANGE_MAP: {
            Actor *leader;

            x1_MapChange(x1_GameLoopState.debug_work.menu.target.map_change_id);
            leader = x1_GameLoopState.controlled_actor;
            leader->position.x = 0;
            leader->position.y = 0;
            leader->position.z = 0;
            leader->rotation.y = 0;
            header = x1_UnduDataGetHeader(513, 0x8000);
            if (header != 0) {
                leader->position.x = header->locator.x;
                leader->position.y = header->locator.y;
                leader->position.z = header->locator.z;
                leader->target_angle = leader->rotation.y = header->locator.w;
            }
            break;
        }
        case DEBUG_ROW_CHANGE_LEADER:
            /* The row has no bound. The original stored any number and loaded the leader's
             * resources with it, which indexes the table of the leaders' foot-step sound names
             * (RES_GetLeaderSeName, seven entries) and reads past it. A number without an
             * entry there names no leader: the row refuses it and keeps the leader. */
            if (x1_GameLoopState.debug_work.menu.leader_battle_id >= DEBUG_LEADER_ID_COUNT) {
                X1_ORIGINAL_DEFECT(B13, "debug menu, Change leader: a leader number past the leaders' tables");
                break;
            }
            x1_PartyDataGet()->leader_battle_id = x1_GameLoopState.debug_work.menu.leader_battle_id;
            x1_GameCfPlayerLoadResource(0);
            break;
        case DEBUG_ROW_RUN_BATTLE:
            x1_GameStateSave();
            x1_GameLoopState.kind = GAME_MODE_BATTLE;
            X1_OVERLAY_CALL(1, x1_battleProc)();
            x1_GameStateRestore();
            x1_GameLoopState.debug_menu.fields.page_initialized = 0;
            break;
        case DEBUG_ROW_RUN_CF: x1_Java_xeno_util_Runtime_jump_sub(x1_GameLoopState.debug_work.menu.scratch.script_jump.cf_id, -1); break;
        case DEBUG_ROW_RUN_EVENT:
            x1_Java_xeno_util_Runtime_jump_sub(SCRIPT_ID_EVENT_BASE + x1_GameLoopState.debug_work.menu.scratch.script_jump.event_id, -1);
            x1_GameLoopState.flags &= ~1;
            break;
        }
        x1_PadData[0].pressed = 0;
    }

    x1_xglFontDebugPrintf(8, 52, x1_debugMenuHeaderLabel);
    /* Memory line: remain is the size of the last allocated resource, used the sum of the entries before it. */
    last = GAME_RESOURCE_COUNT - 1;
    while (x1_GameResource[last].address == 0 && last != 0) {
        last--;
    }
    remain = x1_GameResource[last].size;
    used = 0;
    for (last--; last >= 0; last--) {
        used += x1_GameResource[last].size;
    }
    x1_xglFontDebugPrintf(136, 48, x1_memoryUsedFormat, used + x1_DebugMenuResourceSizeAdd);
    if (x1_DebugMenuResourceSizeAdd != 0) {
        x1_xglFontDebugPrintf(246, 48, x1_memoryUsedGlyph);
    }
    x1_xglFontDebugPrintf(136, 56, x1_memoryRemainFormat, remain);

    y = 64;
    for (i = 0; i < DEBUG_ROW_COUNT; i++) {
        if (i == x1_GameLoopState.debug_work.menu.cursor) {
            x1_xglFontDebugPrintf(8, y + 3, x1_debugCursorText);
        }
        x1_xglFontDebugPrintf(16, y, tbl_1_00367A70[i]);
        switch (i) {
        case DEBUG_ROW_CHANGE_MAP:
            x1_xglFontDebugPrintf(80, y + 3, x1_mapChangeIdNameFormat, x1_GameLoopState.debug_work.menu.target.map_change_id,
                               x1_MapGetName(x1_GameLoopState.debug_work.menu.target.map_change_id));
            break;
        case DEBUG_ROW_CHANGE_LEADER: x1_xglFontDebugPrintf(80, y + 3, x1_hexIdFormat, x1_GameLoopState.debug_work.menu.leader_battle_id); break;
        case DEBUG_ROW_SNAP: x1_xglFontDebugPrintf(72, y + 3, x1_snapShotFileNameFormat, x1_GameSnapShotNumber(-1) + '0'); break;
        case DEBUG_ROW_MODEL_FOLDER:
            if (x1_ModelPath == 0) {
                x1_xglFontDebugPrintf(92, y + 3, x1_dataDirectoryPath);
            } else {
                x1_xglFontDebugPrintf(92, y + 3, x1_dataTestDirectoryPath);
            }
            break;
        case DEBUG_ROW_MAP_FOLDER: x1_xglFontDebugPrintf(92, y + 3, x1_debugPathFormat, x1_MAP_getPath()); break;
        case DEBUG_ROW_SCENE_FOLDER: x1_xglFontDebugPrintf(92, y + 3, x1_debugPathFormat, x1_RES_getPath()); break;
        case DEBUG_ROW_RUN_CF:
            x1_xglFontDebugPrintf(88, y + 3, x1_scriptJumpIdFormat, x1_GameLoopState.debug_work.menu.scratch.script_jump.cf_id);
            break;
        case DEBUG_ROW_RUN_EVENT:
            x1_xglFontDebugPrintf(88, y + 3, x1_scriptJumpIdFormat, x1_GameLoopState.debug_work.menu.scratch.script_jump.event_id);
            {
                char fileName[7] = "cf0000";
                int scriptId = x1_GameLoopState.current_event_id;

                /* Two-letter prefix (cf below SCRIPT_ID_EVENT_BASE, ev above), then four decimal digits. */
                if (scriptId <= SCRIPT_ID_EVENT_BASE - 1) {
                    fileName[0] = 'c';
                    fileName[1] = 'f';
                } else {
                    fileName[0] = 'e';
                    fileName[1] = 'v';
                    scriptId &= 0xffff;
                }
                fileName[5] = scriptId % 10 + '0';
                scriptId /= 10;
                fileName[4] = scriptId % 10 + '0';
                scriptId /= 10;
                fileName[3] = scriptId % 10 + '0';
                scriptId /= 10;
                fileName[2] = scriptId % 10 + '0';
                x1_xglFontDebugPrintf(120, y - 3, fileName);
            }
            break;
        case DEBUG_ROW_SCANLINE_INTERPOLATION:
            switch (x1_ScanLineInterpolate) {
            case 0:
            default: text = x1_noText; break;
            case 1: text = x1_yesDisp1Text; break;
            case 2: text = x1_yesSoftText; break;
            }
            x1_xglFontDebugPrintf(80, y, text);
            break;
        }
        y += 12;
    }

    player = x1_GameLoopState.controlled_actor;
    x1_xglFontDebugPrintf(176, 160, x1_playerPositionLabel);
    x1_xglFontDebugPrintf(176, 172, "%f\n%f\n%f", (double)player->position.x, (double)player->position.y, (double)player->position.z);
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
/* JP: なし
 * EN: No */
char x1_noText[5] = "\244\312\244\267";

int x1_DebugMenuResourceSizeAdd = 0;

/* Per-frame entry point of the debug menu: L1 and R1 change the page, then the current page runs. */
void x1_GameDebugMenu(void) {
    int pageStep;

    pageStep = 0;
    if (x1_PadData[0].pressed & PAD_L1) {
        pageStep--;
    }
    if (x1_PadData[0].pressed & PAD_R1) {
        pageStep = 1;
    }
    if (pageStep) {
        unsigned int nextPage = (x1_GameLoopState.debug_menu.fields.page + pageStep + DEBUG_PAGE_COUNT) % DEBUG_PAGE_COUNT;
        x1_GameLoopState.debug_menu.fields.page_initialized = 0;
        x1_GameLoopState.debug_menu.fields.page = nextPage;
    }
    switch (x1_GameLoopState.debug_menu.fields.page) {
    case DEBUG_PAGE_MENU: PauseMenuPage3(); return;
    case DEBUG_PAGE_RESOURCES: PauseMenuPage0(); return;
    case DEBUG_PAGE_FLAGS: PauseMenuPage2(); return;
    case DEBUG_PAGE_UWAMONO: x1_PauseMenuPageUwamono(); return;
    case DEBUG_PAGE_ENEMY: x1_PauseMenuPageEnemy(); return;
    case DEBUG_PAGE_PARTY: x1_PauseMenuPagePartyDebug(); break;
    }
}

/* ---- The way into the debug menus in the port ----
 *
 * The retail build reached neither game mode 8 nor the script debug menu: nothing sets mode 8,
 * and SCRIPT_debugMenu (main/script.c), whose Tool item enters game mode 7 (the event tools,
 * EvtTools) and whose Light and Wind items run the light and wind editors, has no caller.
 * With the port's debug option (x1_debug_tools.h) the field opens them, under the same
 * conditions under which START opens the pause screen (no window, no script, no scene change,
 * no talk, the player in control):
 *
 * - SELECT tapped alone opens the debug menu (mode 8), the way START opens the pause screen.
 *   GameModeDebugMenu leaves it on the next release of SELECT, back to the field.
 * - R3 (the right stick pressed) starts the script debug menu as a task of the field loop, as
 *   SCRIPT_debugMenu's own items create their tasks. The modes its items enter return to the
 *   field mode.
 *
 * Without the debug option nothing changes. */

extern int x1_SCRIPT_sceneChangeTimeGet(void);
extern int x1_SCRIPT_talkIgnoreGet(void);
extern int x1_WIN_checkActiveWindow(void);
extern void x1_SCRIPT_debugMenu(ScriptMenuTask *task);

static int ScriptDebugMenuTask(XglTaskPrefix *task) {
    x1_SCRIPT_debugMenu((ScriptMenuTask *)task);
    return 0;
}

int x1_GameDebugEntry(void) {
    XglPadRecord *pad = &x1_PadData[0];
    XglTaskScheduler *scheduler;
    ScriptMenuTask *menu;

    if (!x1_debug_tools_enabled()) {
        return 0;
    }
    if (!(pad->released & PAD_SELECT) && !(pad->pressed & PAD_R3)) {
        return 0;
    }
    if ((x1_GameLoopState.flags & GAME_FLAG_ENTERED_SCRIPT) || x1_GameLoopState.controlled_actor == 0 ||
        x1_GameLoopState.status != 0 || x1_WIN_checkActiveWindow() != 0 || x1_SCRIPT_sceneChangeTimeGet() != 0 ||
        x1_SCRIPT_talkIgnoreGet() != 0) {
        return 0;
    }
    if ((pad->released & PAD_SELECT) && pad->buttons == 0) {
        x1_GameLoopState.status = GAME_STATUS_LOCK_SHORT;
        x1_GameLoopState.saved_kind = x1_GameLoopState.kind;
        x1_GameLoopState.flags |= GAME_FLAG_PAUSE;
        x1_GameLoopState.kind = GAME_MODE_DEBUG_MENU;
        x1_GameLoopState.debug_menu.storage = 0;
        return 1;
    }
    if (pad->pressed & PAD_R3) {
        scheduler = x1_GameLoopState.scheduler;
        if (scheduler == 0) {
            return 0;
        }
        menu = (ScriptMenuTask *)x1_xglTaskEntryNext(scheduler, ScriptDebugMenuTask, scheduler->active_tail);
        if (menu == 0) {
            return 0;
        }
        menu->state_flags = 0;
        menu->window = 0;
        menu->owner = &x1_GameLoopState;
        x1_GameLoopState.status = GAME_STATUS_LOCK_SHORT;
        x1_GameLoopState.saved_kind = x1_GameLoopState.kind;
        return 1;
    }
    return 0;
}
