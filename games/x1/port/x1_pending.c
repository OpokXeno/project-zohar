/* Stand-ins for game functions and data whose files are not ported yet.
 *
 * Each one is a weak definition: the real function replaces it at link time when its file
 * joins the build, and the stand-in is then deleted from this file. A stand-in does nothing
 * except, for drawing, sound and whole game modes, note once that it was reached. Data
 * stand-ins have the type and the initial contents of the original definition. The list is
 * the map of what the running session still lacks, grouped by the file that will replace it.
 *
 * A prototype comes from the game's public header where that header can be included here.
 * Where the original type is private to an unported file, the pointer is untyped. */
#include "x1_frame.h"
#include "x1_port.h"

#include "main/act_1.h"
#include "main/db_light_write.h"
#include "main/enemy_1.h"
#include "main/enemy_2.h"
#include "main/exm_2.h"
#include "main/game_debug_menu.h"
#include "main/game_over.h"
#include "main/game_pause_disp.h"
#include "main/game_snap_shot.h"
#include "main/init_drill.h"
#include "main/init_uwamono_sys.h"
#include "main/m_ef_obj.h"
#include "main/menu_shop.h"
#include "main/play.h"
#include "main/sdv.h"
#include "main/stage_2.h"
#include "main/tya.h"
#include "main/tya_display_setting.h"
#include "main/xgl_light.h"

#include "zohar/zlog.h"
#include "zohar/zrt.h"

#define X1_PENDING __attribute__((weak))

static void note_once(int *noted, const char *what) {
    if (!*noted) {
        *noted = 1;
        zlog_write(zlog_channel("x1"), ZLOG_INFO, "not ported yet: %s", what);
    }
}

#define NOTE(what)                                                                                                     \
    do {                                                                                                               \
        static int noted;                                                                                              \
        note_once(&noted, what);                                                                                       \
    } while (0)

/* ---- The packet list of the original renderer (main/xgl_packet.c) ---- */

/* Callers that still ask for packet memory get none. */
X1_PENDING XglPacket *x1_xglPacketGetCurrent(void) {
    return 0;
}
X1_PENDING void x1_xglPacketInterpolate(void) {}

/* ---- Effect scheduler: ambient effects, alters, specials, cameras (main/sdv.c) ---- */

X1_PENDING const Vector4 x1_McMathUnitVector = {0.0f, 0.0f, 0.0f, 1.0f};
X1_PENDING const float x1_McMathUnitMatrix[4][4] = {
    {1.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f, 0.0f},
    {0.0f, 0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
};
X1_PENDING MEfObjCamParams x1_mefCamParams;
X1_PENDING GamePlayerRecord x1_plChaData[16];
X1_PENDING unsigned char x1_orgData[33][0x180];
X1_PENDING void x1_sdvExecAlters(void) {}
X1_PENDING void x1_sdvDrawAlters(int category) {
    (void)category;
    NOTE("the effect scheduler's alters (sdvDrawAlters)");
}
X1_PENDING void x1_sdvDestroyAlters(void) {}
X1_PENDING void x1_sdvSetAmbState(int state, int effect_no) {
    (void)state;
    (void)effect_no;
}
X1_PENDING void x1_sdvSetAmbState2(int state, int effect_no) {
    (void)state;
    (void)effect_no;
}
X1_PENDING void x1_sdvInitAmbient(void) {}
X1_PENDING void x1_sdvExecAmbient(void) {}
X1_PENDING void x1_sdvClearSpecialWork(void) {}
X1_PENDING void x1_sdvExecSpecial(void *special) {
    (void)special;
}
X1_PENDING void x1_sdvDrawSpecial(void *special) {
    (void)special;
    NOTE("the effect scheduler's specials (sdvDrawSpecial)");
}
X1_PENDING int x1_sdvSelectCamera(void *choice, int script_base, unsigned short *table) {
    (void)choice;
    (void)script_base;
    (void)table;
    return 0;
}
X1_PENDING void x1_sdvScheduleSound(void *sequence) {
    (void)sequence;
    NOTE("the effect scheduler's sounds (sdvScheduleSound)");
}
X1_PENDING void x1_sdvScheduleCamera(void *task) {
    (void)task;
}
X1_PENDING void x1_sdvScheduleAlter(void *sequence, void *request) {
    (void)sequence;
    (void)request;
}

/* ---- Enemies on the field (main/enemy_1.c, main/enemy_2.c) ---- */

X1_PENDING EnemyWorkEntry x1_enepc[16];
X1_PENDING DoublewordVector4 x1_EnemyTarget;
/* An EnemyPreset pointer: the type is private to main/enemy_1.c. */
X1_PENDING void *x1_AdrsEnemy;
X1_PENDING void *x1_AdrsEnemyPreset;
X1_PENDING void *x1_AdrsEnemySphere;
X1_PENDING void *x1_AdrsEnemySquare;
X1_PENDING void *x1_AdrsEnemySpline;
X1_PENDING void *x1_AdrsEnemyQuestion;
X1_PENDING void *x1_AdrsEnemyExclamation;
X1_PENDING void x1_ACT_updateEnemy(Actor *self) {
    (void)self;
}
X1_PENDING int x1_Get_EffectCode(int attr) {
    (void)attr;
    return 0;
}
X1_PENDING int x1_Get_ActorNumber(int target) {
    (void)target;
    return 0;
}
X1_PENDING int x1_Enemy_Command_LookAt(Actor *enemy_actor, int target) {
    (void)enemy_actor;
    (void)target;
    return 0;
}
X1_PENDING void x1_Enemy_Command_Freeze(Actor *actor, int command) {
    (void)actor;
    (void)command;
}

/* ---- The drill and tester (main/init_drill.c) ---- */

X1_PENDING short x1_Times;
X1_PENDING short x1_NowTester;

/* ---- Map units that can be shot or broken (main/init_uwamono_sys.c) ---- */

X1_PENDING void x1_InitUwamonoSys(void) {}
X1_PENDING void x1_ResetShootSys(void) {}
X1_PENDING void x1_ShootMapUnit(void) {}
X1_PENDING void x1_UnlockMapUnit(void) {}
X1_PENDING void x1_GameStateRestoreKoware(void) {}
X1_PENDING void x1_UwamonoBgmFadeOut(void) {
    NOTE("the fade out of the shooting units' music (UwamonoBgmFadeOut)");
}
X1_PENDING void x1_ClearUwamonoEffect(void *unit) {
    (void)unit;
}
X1_PENDING MapUnitRecord *x1_Unit_CreateUwamono(int index, int resourceId) {
    (void)index;
    (void)resourceId;
    return 0;
}
X1_PENDING int x1_HitCheckMapUnit(void *x1_actor) {
    (void)x1_actor;
    return 0;
}
X1_PENDING int x1_HitCheckMapUnitPos(const Vector4 *position) {
    (void)position;
    return 0;
}
X1_PENDING int x1_HitCheckMapUnitPosSize(const Vector4 *position, float radius) {
    (void)position;
    (void)radius;
    return 0;
}
X1_PENDING int x1_HitCheckMapUnitWithNyuru(void *x1_actor) {
    (void)x1_actor;
    return 0;
}
X1_PENDING int x1_CrossPointUwamono(const Vector4 *position, const Vector4 *previous, float radius, Vector4 *result) {
    (void)position;
    (void)previous;
    (void)radius;
    (void)result;
    return 0;
}

/* ---- Actor shadows (main/act_3.c) ---- */

X1_PENDING void x1_ACT_DrawShadowBegin(void) {}
X1_PENDING void x1_ACT_DrawShadow(void *x1_actor) {
    (void)x1_actor;
    NOTE("the actors' shadows (ACT_DrawShadow)");
}
X1_PENDING void x1_ACT_DrawShadowEnd(void) {}

/* ---- The model library's filters (main/nml_filter_set.c) ---- */

X1_PENDING void x1_nmlFilterStealthMake(int partIndex, StudioCamera *camera, void *model, float widthScale) {
    (void)partIndex;
    (void)camera;
    (void)model;
    (void)widthScale;
    NOTE("the stealth filter (nmlFilterStealthMake)");
}

/* ---- Screen effects of the field (main/game_defocus.c, main/game_bg_draw_type.c) ---- */

/* One layer: type, state, index, one byte, sixteen settings. */
typedef struct PendingDefocusLayer {
    unsigned char type;
    unsigned char state;
    unsigned char index;
    unsigned char unmodeled_03;
    int parameters[16];
} PendingDefocusLayer;
X1_PENDING PendingDefocusLayer x1_GameDefocusParam[16];
X1_PENDING void x1_GameDefocusSet(int index, int type, const int *settings) {
    (void)index;
    (void)type;
    (void)settings;
}
X1_PENDING void x1_GameDefocusQuickSet(int group_index, int preset, int color, int intensity) {
    (void)group_index;
    (void)preset;
    (void)color;
    (void)intensity;
}
X1_PENDING void x1_GameDefocusCheck(void) {}
X1_PENDING StudioLight x1_GameIdLight[16];
X1_PENDING void x1_GameBgDrawType0(void) {}
X1_PENDING void x1_GameBgDrawType1Entry(void) {
    NOTE("the particle background (GameBgDrawType1Entry)");
}
X1_PENDING void x1_GameBgDrawType2Entry(int parameter, struct StageBackground *background) {
    (void)parameter;
    (void)background;
    NOTE("the background of type 2 (GameBgDrawType2Entry)");
}

/* ---- Snapshots and movie fades of the field (main/game_snap_shot.c) ---- */

X1_PENDING char x1_GameMovieTransparent;
X1_PENDING char x1_GameMovieAlpha;
X1_PENDING short x1_GameMovieFrame;
X1_PENDING void x1_GameSnapShotCheck(void) {}

/* ---- Pause screen (main/game_pause_disp.c) ---- */

X1_PENDING void x1_PauseMenu(void) {
    NOTE("the pause menu (PauseMenu)");
}
X1_PENDING void x1_GamePauseDispBG(void) {
    NOTE("the pause background (GamePauseDispBG)");
}
X1_PENDING void x1_GamePauseDispEvent(void) {
    NOTE("the event pause screen (GamePauseDispEvent)");
}

/* ---- Radar (main/game_radar.c) ---- */

X1_PENDING void x1_GameRadarInit(void) {}
X1_PENDING void x1_GameRadarDraw(void *origin) {
    (void)origin;
    NOTE("the radar (GameRadarDraw)");
}
X1_PENDING int x1_CheckActorExist(Actor *x1_actor) {
    (void)x1_actor;
    return 0;
}

/* ---- Game over and the chapter intermission (main/game_over.c) ---- */

X1_PENDING void x1_GameOver(void) {
    NOTE("the game over screen (GameOver)");
}
X1_PENDING void x1_Intermission(int chapter) {
    (void)chapter;
    NOTE("the chapter intermission (Intermission)");
}

/* ---- Disc change (main/game_disk_change.c) ---- */

X1_PENDING int x1_GameDiskChange(int disk_number) {
    (void)disk_number;
    return 0;
}

/* ---- Debug menu and event tools (main/game_debug_menu.c, main/db_light_write.c) ---- */

X1_PENDING int x1_DebugMenuResourceSizeAdd;
X1_PENDING void x1_GameDebugMenu(void) {
    NOTE("the debug menu (GameDebugMenu)");
}
X1_PENDING void x1_EvtTools(void) {
    NOTE("the event tools (EvtTools)");
}

/* ---- Screen captures and display settings (main/tya.c, main/tya_display_setting.c) ---- */

X1_PENDING void x1_tyaCaptureStart(const char *name, int mode) {
    (void)name;
    (void)mode;
    NOTE("the screen capture (tyaCaptureStart)");
}
X1_PENDING void x1_tyaCaptureEnd(void) {}
X1_PENDING void x1_tyaDisplaySetting(u8 *framebuffer_or_mode) {
    (void)framebuffer_or_mode;
    NOTE("the display settings (tyaDisplaySetting)");
}

/* ---- Time charts (main/tch.c) ---- */

X1_PENDING int x1_TCH_getInfoID(void *chart, const char *name, int length) {
    (void)chart;
    (void)name;
    (void)length;
    return 0;
}
X1_PENDING PlayTCHCurveSet *x1_TCH_getInfo(void *timeChart, int index) {
    (void)timeChart;
    (void)index;
    return 0;
}

/* ---- The unit of map 6003 (main/unit6003.c) ---- */

X1_PENDING void x1_unit6003_update(MapUnitRecord *unit) {
    (void)unit;
}

/* ---- Item pick-ups (main/create_evt_item_get_task.c) ---- */

X1_PENDING const char *x1_GetItemName(int category, int item) {
    (void)category;
    (void)item;
    return "";
}
X1_PENDING int x1_CreateEvtItemGetTask(int item, int count) {
    (void)item;
    (void)count;
    NOTE("the item pick-up window (CreateEvtItemGetTask)");
    return 0;
}

/* ---- Main menu, mail, recoveries (main/window_tex_load.c) ---- */

X1_PENDING int x1_MenuDrillCall;
X1_PENDING void x1_MainMenu(void) {
    NOTE("the main menu (MainMenu)");
}
X1_PENDING void x1_UmnMailMain(int menuId) {
    (void)menuId;
    NOTE("the mail screen (UmnMailMain)");
}
X1_PENDING void x1_CharactorAllRecovery(int unused, int continueFlag) {
    (void)unused;
    (void)continueFlag;
}
X1_PENDING void x1_AgwsAllRecovery(int unused, int continueFlag) {
    (void)unused;
    (void)continueFlag;
}

/* ---- Shops (main/menu_shop.c) ---- */

X1_PENDING void x1_MenuShopMain(int shopType) {
    (void)shopType;
    NOTE("the shop (MenuShopMain)");
}

/* ---- Battle and its data (overlay 1: entry_first_init.c, battle_init.c, data_unit_org_get.c) ---- */

X1_PENDING void x1_entryFirstInit(void) {}
X1_PENDING void x1_battleProc(void) {
    NOTE("the battle (battleProc)");
}
X1_PENDING int x1_battleRetCodeGet(void) {
    return 0;
}
X1_PENDING int x1_nusumeGet(void) {
    return 0;
}
X1_PENDING void x1_monsSetNoSet(int monsSetNo) {
    (void)monsSetNo;
}
X1_PENDING void x1_mapNoSet(int mapNo) {
    (void)mapNo;
}
X1_PENDING int x1_dataThinkNameGet(char *name, int thinkNo) {
    (void)thinkNo;
    if (name)
        name[0] = 0;
    return 0;
}
X1_PENDING int x1_dataThinkDataSet(int thinkNo, const void *data) {
    (void)thinkNo;
    (void)data;
    return 0;
}
X1_PENDING void x1_dataEtherTecSet(int selector) {
    (void)selector;
}

/* ---- Battle movies, cameras, effects and map display (overlay 1: m_mv.c, m_cam.c, m_ef_create.c,
 * map_disp.c) ---- */

X1_PENDING int x1_MMvPlay(const char *filename) {
    (void)filename;
    NOTE("the battle movie player (MMvPlay)");
    return 0;
}
X1_PENDING int x1_MMvIsPlaying(void) {
    return 0;
}
X1_PENDING void x1_MCamSet(unsigned int point, void *params) {
    (void)point;
    (void)params;
}
X1_PENDING Vector4 *x1_MCamGetCurrentCoord(Vector4 *coord, int point) {
    (void)point;
    return coord;
}
X1_PENDING int x1_MEfCreate(void *param) {
    (void)param;
    return 0;
}
X1_PENDING void x1_mapDispOn(int mapId) {
    (void)mapId;
}
X1_PENDING void x1_mapDispOff(int mapId) {
    (void)mapId;
}

/* ---- Minigames (overlay 10: calc_vert_out_vec_edge.c, overlay 11: tanaka_test.c, overlay 12: rg_main.c) ---- */

X1_PENDING void x1_CardGameRoot(void) {
    NOTE("the card game (CardGameRoot)");
}
X1_PENDING void x1_TanakaTest(void) {
    NOTE("the test overlay 11 (TanakaTest)");
}
X1_PENDING void x1_RobotGameMain(void) {
    NOTE("the robot minigame (RobotGameMain)");
}
