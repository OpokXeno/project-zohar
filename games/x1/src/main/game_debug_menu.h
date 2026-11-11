/*
 * TU-local declarations of main/tu126 (src/main/game_debug_menu.c).
 */

#ifndef SRC_MAIN_GAME_DEBUG_MENU_H
#define SRC_MAIN_GAME_DEBUG_MENU_H

#include "shared.h"
#include "main/act_1.h"
#include "main/exm_2.h"
#include "main/Undulate.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/party.h"
#include "main/xgl_pad.h"
#include "main/xgl_task.h"
#include "script.h"
#include "x1_debug_tools.h"
#include "main/game_debug_menu.h"
#include "main/game_disk_change.h"
#include "main/game_snap_shot.h"
#include "main/look_at_player.h"
#include "main/map_1.h"
#include "main/res_get_path.h"
#include "main/runtime.h"
#include "main/xgl_font.h"
#include "main/xgl_render.h"

/* GameDebugMenu pages (GameLoopState.debugPage), cycled with L1/R1. */
enum DebugMenuPage {
    DEBUG_PAGE_MENU,
    DEBUG_PAGE_RESOURCES,
    DEBUG_PAGE_FLAGS,
    DEBUG_PAGE_UWAMONO,
    DEBUG_PAGE_ENEMY,
    DEBUG_PAGE_PARTY,
    DEBUG_PAGE_COUNT
};

/* Rows of the menu page (tbl_1_00367A70). */
enum DebugMenuRow {
    DEBUG_ROW_CHANGE_MAP,
    DEBUG_ROW_CHANGE_LEADER,
    DEBUG_ROW_RUN_BATTLE,
    DEBUG_ROW_SNAP,
    DEBUG_ROW_MODEL_FOLDER,
    DEBUG_ROW_MAP_FOLDER,
    DEBUG_ROW_SCENE_FOLDER,
    DEBUG_ROW_RUN_CF,
    DEBUG_ROW_RUN_EVENT,
    DEBUG_ROW_SCANLINE_INTERPOLATION,
    DEBUG_ROW_COUNT
};

/* Rows of the debug-flags page (tbl_0_00367A50). */
enum DebugFlagRow {
    DEBUG_FLAG_ROW_CF_CAMERA_SWITCH,
    DEBUG_FLAG_ROW_MODEL_NUMBER_TAG,
    DEBUG_FLAG_ROW_SNAP_CREDIT,
    DEBUG_FLAG_ROW_SNAP_QUALITY,
    DEBUG_FLAG_ROW_MODEL_NUMBER_CHECK,
    DEBUG_FLAG_ROW_ALPHA_ON_CAPTURE,
    DEBUG_FLAG_ROW_DISC_CHECK
};

/* Left/right step of the menu page, multiplied while the cross button is held. */
#define DEBUG_FAST_STEP 100
#define SNAP_QUALITY_MIN (-5)
#define SNAP_QUALITY_MAX 100
/* Snapshot file names are "game<digit>000". */
#define SNAPSHOT_NUMBER_COUNT 10
/* Leader numbers with an entry in the leaders' tables (RES_GetLeaderSeName). */
#define DEBUG_LEADER_ID_COUNT 7
/* Selectable variants: debug map path sets, scene paths, scanline modes. */
#define DEBUG_MAP_PATH_COUNT 3
#define DEBUG_SCENE_PATH_COUNT 20
#define SCANLINE_MODE_COUNT 3
/* Script ids of the run-CF and run-event rows wrap at this value. */
#define SCRIPT_JUMP_ID_COUNT 10000

#define MAP_COUNT 2000
#define SCRIPT_ID_EVENT_BASE 0x10000000


#define CF_CAMERA_SWITCH 0x02
#define RUNTIME_MODEL_NUMBER_TAG 0x4
#define RUNTIME_CAPTURE_ALPHA 0x02000000
#define ACTOR_CHECK_HIDDEN 0x8
#define MAP_UNIT_CHECK_HIDDEN 0x4
#define MODEL_CHECK_ACTOR 0x200
#define MODEL_CHECK_MAP_UNIT 0x300
/* modelNumberCheck = kind (high byte) | slot index (low byte). */
#define MODEL_CHECK_KIND_MASK 0xff00
#define MODEL_CHECK_INDEX_MASK 0xff
/* Cross flips the kind between actor (0x200) and map unit (0x300). */
#define MODEL_CHECK_KIND_FLIP 0x100
#define DEBUG_FLAG_COUNT 7

/* The pad records of main/xgl_pad.c. The pages read the held, pressed, repeated and
 * released button words of the first pad. */
extern XglPadRecord x1_PadData[2];
extern Actor x1_actor[ACTOR_COUNT];
static const char *tbl_1_00367A70[];
extern const char x1_debugMenuHeaderLabel[];
extern char x1_memoryUsedGlyph[];
extern char x1_debugCursorText[];
extern const char x1_yesDisp1Text[];
extern const char x1_yesSoftText[];
extern char x1_noText[];
extern const char x1_playerPositionLabel[];
extern char x1_mapChangeIdNameFormat[];
extern char x1_debugPathFormat[];
extern char x1_scriptJumpIdFormat[];
extern GameResourceEntry x1_GameResource[GAME_RESOURCE_COUNT];
extern unsigned char x1_ScenePath;
extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];
extern const char x1_debugFlagsHeaderLabel[];
extern char x1_fullWidthCursorText[];
extern char x1_hexDigitFormat[];
extern char x1_snapQualityFormat[];
static const char *tbl_0_00367A50[];
extern const char x1_discCheckLabel[17];
extern const char x1_alphaOnCaptureLabel[17];
extern const char x1_modelNumberCheckLabel[19];
extern const char x1_snapQualityLabel[13];
extern const char x1_snapCreditLabel[19];
extern const char x1_modelNumberTagLabel[15];
extern const char x1_cfCameraSwitchLabel[19];
extern const char x1_scanlineInterpolationLabel[11];
extern const char x1_runEventLabel[13];
extern const char x1_runCfLabel[9];
extern const char x1_sceneFolderLabel[15];
extern const char x1_mapFolderLabel[15];
extern const char x1_modelFolderLabel[15];
extern const char x1_snapLabel[9];
extern const char x1_runBattleLabel[11];
extern const char x1_changeLeaderLabel[13];
extern const char x1_changeMapLabel[11];
extern const char x1_memoryUsedFormat[16];
extern const char x1_memoryRemainFormat[16];
extern const char x1_snapShotFileNameFormat[16];
extern const char x1_dataDirectoryPath[16];
extern const char x1_dataTestDirectoryPath[24];

void x1_GameResourceDump(int dump);
extern void x1_battleProc(void);
extern char *x1_RES_getPath(void);
static void PauseMenuPage2(void);
static void PauseMenuPage3(void);
extern void x1_PauseMenuPageUwamono(void);
extern void x1_PauseMenuPageEnemy(void);
extern void x1_PauseMenuPagePartyDebug(void);

#endif /* SRC_MAIN_GAME_DEBUG_MENU_H */
