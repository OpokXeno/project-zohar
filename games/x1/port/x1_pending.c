/* Stand-ins for game functions and data whose files are not ported yet.
 *
 * Each one is a weak definition: the real function replaces it at link time when its file
 * joins the build, and the stand-in is then deleted from this file. A stand-in does nothing
 * except, for drawing, sound and whole game modes, note once that it was reached. Data
 * stand-ins have the type and the initial contents of the original definition. The list is
 * the map of what the running session still lacks, grouped by the file that will replace it.
 *
 * A prototype comes from the game's public header where that header can be included here.
 * Where the original type is private to an unported file, the pointer is untyped.
 *
 * Every function stand-in starts with X1_PENDING_CALLED, which counts its calls for the report
 * of an automated run (x1_run_report.h) and changes nothing else. */
#include "x1_frame.h"
#include "x1_port.h"
#include "x1_run_report.h"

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
    X1_PENDING_CALLED();
    return 0;
}
X1_PENDING void x1_xglPacketInterpolate(void) {
    X1_PENDING_CALLED();
}

/* ---- The drill and tester (main/init_drill.c) ---- */

X1_PENDING short x1_Times;
X1_PENDING short x1_NowTester;

/* ---- Map units that can be shot or broken (main/init_uwamono_sys.c) ---- */

X1_PENDING void x1_InitUwamonoSys(void) {
    X1_PENDING_CALLED();
}
X1_PENDING void x1_ResetShootSys(void) {
    X1_PENDING_CALLED();
}
X1_PENDING void x1_ShootMapUnit(void) {
    X1_PENDING_CALLED();
}
X1_PENDING void x1_UnlockMapUnit(void) {
    X1_PENDING_CALLED();
}
X1_PENDING void x1_GameStateRestoreKoware(void) {
    X1_PENDING_CALLED();
}
X1_PENDING void x1_UwamonoBgmFadeOut(void) {
    X1_PENDING_CALLED();
    NOTE("the fade out of the shooting units' music (UwamonoBgmFadeOut)");
}
X1_PENDING void x1_ClearUwamonoEffect(void *unit) {
    X1_PENDING_CALLED();
    (void)unit;
}
X1_PENDING MapUnitRecord *x1_Unit_CreateUwamono(int index, int resourceId) {
    X1_PENDING_CALLED();
    (void)index;
    (void)resourceId;
    return 0;
}
/* -1 is the answer of the hit tests for "no unit is hit": 0 would name unit 0 and block every
 * move. */
X1_PENDING int x1_HitCheckMapUnit(void *x1_actor) {
    X1_PENDING_CALLED();
    (void)x1_actor;
    return -1;
}
X1_PENDING int x1_HitCheckMapUnitPos(const Vector4 *position) {
    X1_PENDING_CALLED();
    (void)position;
    return -1;
}
X1_PENDING int x1_HitCheckMapUnitPosSize(const Vector4 *position, float radius) {
    X1_PENDING_CALLED();
    (void)position;
    (void)radius;
    return -1;
}
X1_PENDING int x1_CrossCheckMapUnit(Vector4 *from, Vector4 *to) {
    X1_PENDING_CALLED();
    (void)from;
    (void)to;
    return -1;
}
X1_PENDING int x1_CheckBrokenMapUnit(MapUnitRecord *unit) {
    X1_PENDING_CALLED();
    (void)unit;
    return 0;
}
X1_PENDING void x1_SendBrokenSignal(MapUnitRecord *unit) {
    X1_PENDING_CALLED();
    (void)unit;
}
X1_PENDING int x1_HitCheckMapUnitWithNyuru(void *x1_actor) {
    X1_PENDING_CALLED();
    (void)x1_actor;
    return 0;
}
X1_PENDING int x1_CrossPointUwamono(const Vector4 *position, const Vector4 *previous, float radius, Vector4 *result) {
    X1_PENDING_CALLED();
    (void)position;
    (void)previous;
    (void)radius;
    (void)result;
    return 0;
}

/* ---- Debug menu and event tools (main/game_debug_menu.c, main/db_light_write.c) ---- */

X1_PENDING int x1_DebugMenuResourceSizeAdd;
X1_PENDING void x1_GameDebugMenu(void) {
    X1_PENDING_CALLED();
    NOTE("the debug menu (GameDebugMenu)");
}
X1_PENDING void x1_EvtTools(void) {
    X1_PENDING_CALLED();
    NOTE("the event tools (EvtTools)");
}

/* ---- Screen captures and display settings (main/tya.c, main/tya_display_setting.c) ---- */

X1_PENDING void x1_tyaCaptureStart(const char *name, int mode) {
    X1_PENDING_CALLED();
    (void)name;
    (void)mode;
    NOTE("the screen capture (tyaCaptureStart)");
}
X1_PENDING void x1_tyaCaptureEnd(void) {
    X1_PENDING_CALLED();
}
X1_PENDING void x1_tyaDisplaySetting(u8 *framebuffer_or_mode) {
    X1_PENDING_CALLED();
    (void)framebuffer_or_mode;
    NOTE("the display settings (tyaDisplaySetting)");
}

/* ---- Time charts (main/tch.c) ---- */

X1_PENDING int x1_TCH_getInfoID(void *chart, const char *name, int length) {
    X1_PENDING_CALLED();
    (void)chart;
    (void)name;
    (void)length;
    return 0;
}
X1_PENDING PlayTCHCurveSet *x1_TCH_getInfo(void *timeChart, int index) {
    X1_PENDING_CALLED();
    (void)timeChart;
    (void)index;
    return 0;
}

/* ---- The unit of map 6003 (main/unit6003.c) ---- */

X1_PENDING void x1_unit6003_update(MapUnitRecord *unit) {
    X1_PENDING_CALLED();
    (void)unit;
}

/* ---- Item pick-ups (main/create_evt_item_get_task.c) ---- */

X1_PENDING const char *x1_GetItemName(int category, int item) {
    X1_PENDING_CALLED();
    (void)category;
    (void)item;
    return "";
}
X1_PENDING char *x1_dataEvtItmNameGet(int item) {
    X1_PENDING_CALLED();
    (void)item;
    return "";
}
X1_PENDING int x1_CreateEvtItemGetTask(int item, int count) {
    X1_PENDING_CALLED();
    (void)item;
    (void)count;
    NOTE("the item pick-up window (CreateEvtItemGetTask)");
    return 0;
}

/* The menus of the field, reached from the main menu of main/window_tex_load.c and from
 * main/menu_item.c, main/menu_agws_para_set.c, main/e_battle_win_open.c, main/e_message.c and
 * main/open_close_main.c. Getters of records answer null, names are empty. */

/* ---- Menu lists, sorting and checks (main/menu_1.c) ---- */

X1_PENDING int x1_MenuAccessoryEquipCheck(int chrNo, int accessoryId, int slot) {
    X1_PENDING_CALLED();
    (void)chrNo;
    (void)accessoryId;
    (void)slot;
    return 0;
}
X1_PENDING int x1_MenuAgwsPilotCheck(int chrNo) {
    X1_PENDING_CALLED();
    (void)chrNo;
    return 0;
}
X1_PENDING int x1_MenuBoxChk(int index) {
    X1_PENDING_CALLED();
    (void)index;
    return 0;
}
X1_PENDING int x1_MenuBoxDec(int itemId) {
    X1_PENDING_CALLED();
    (void)itemId;
    return 0;
}
X1_PENDING int x1_MenuBulletCheck(int weaponId, int ammoId) {
    X1_PENDING_CALLED();
    (void)weaponId;
    (void)ammoId;
    return 0;
}
X1_PENDING int x1_MenuCharEpCheck(int character) {
    X1_PENDING_CALLED();
    (void)character;
    return 0;
}
X1_PENDING int x1_MenuCharHpCheck(int character) {
    X1_PENDING_CALLED();
    (void)character;
    return 0;
}
X1_PENDING const char *x1_MenuCharNameGet(int character) {
    X1_PENDING_CALLED();
    (void)character;
    return "";
}
X1_PENDING int x1_MenuCursorKeepCheck(void) {
    X1_PENDING_CALLED();
    return 0;
}
X1_PENDING int x1_MenuEquipStealMaskCheck(void) {
    X1_PENDING_CALLED();
    return 0;
}
X1_PENDING unsigned short x1_MenuFaceEpidGet(int charId, int smallPortrait) {
    X1_PENDING_CALLED();
    (void)charId;
    (void)smallPortrait;
    return 0;
}
X1_PENDING int x1_MenuIdChange(short id, int highPart) {
    X1_PENDING_CALLED();
    (void)id;
    (void)highPart;
    return 0;
}
X1_PENDING void *x1_MenuListGet(int list) {
    X1_PENDING_CALLED();
    (void)list;
    return 0;
}
X1_PENDING void x1_MenuListMake(int list, int mode) {
    X1_PENDING_CALLED();
    (void)list;
    (void)mode;
}
X1_PENDING int x1_MenuMainAgwsCheck(short id) {
    X1_PENDING_CALLED();
    (void)id;
    return 0;
}
X1_PENDING unsigned char *x1_MenuMapExTextLoad(unsigned char *buffer, int number) {
    X1_PENDING_CALLED();
    (void)buffer;
    (void)number;
    return 0;
}
X1_PENDING int x1_MenuRWeaponCheck(short weaponId, int mode) {
    X1_PENDING_CALLED();
    (void)weaponId;
    (void)mode;
    return 0;
}
X1_PENDING int x1_MenuRWeaponCheck2(int weaponId) {
    X1_PENDING_CALLED();
    (void)weaponId;
    return 0;
}
X1_PENDING unsigned char *x1_MenuSaveDataGet(void) {
    X1_PENDING_CALLED();
    return 0;
}
X1_PENDING int x1_MenuScenarioNoGet(void) {
    X1_PENDING_CALLED();
    return 0;
}
X1_PENDING const char *x1_MenuSegmentInfoTextGet(int segment) {
    X1_PENDING_CALLED();
    (void)segment;
    return "";
}
X1_PENDING const char *x1_MenuSegmentItemNameGet(int segment) {
    X1_PENDING_CALLED();
    (void)segment;
    return "";
}
X1_PENDING const char *x1_MenuSegmentMapNameGet(int segment) {
    X1_PENDING_CALLED();
    (void)segment;
    return "";
}
X1_PENDING int *x1_MenuSortAddrGet(int list) {
    X1_PENDING_CALLED();
    (void)list;
    return 0;
}
X1_PENDING void x1_MenuSortChange(int list, int index) {
    X1_PENDING_CALLED();
    (void)list;
    (void)index;
}
X1_PENDING int x1_MenuSortCheck(int list) {
    X1_PENDING_CALLED();
    (void)list;
    return 0;
}
X1_PENDING int x1_MenuSortGet(int list, int index) {
    X1_PENDING_CALLED();
    (void)list;
    (void)index;
    return 0;
}
X1_PENDING void x1_MenuSortSet(int listIndex, int type, int order) {
    X1_PENDING_CALLED();
    (void)listIndex;
    (void)type;
    (void)order;
}
X1_PENDING char *x1_MenuTagTextGet(int index) {
    X1_PENDING_CALLED();
    (void)index;
    return "";
}
/* An entry without text: the callers read the name of the entry they get. */
X1_PENDING void *x1_MenuTextGet(int index) {
    X1_PENDING_CALLED();
    static const char *const no_text[3] = {"", "", ""};

    (void)index;
    return (void *)no_text;
}
X1_PENDING int x1_MenuWeaponEquipPosCheck(int chrNo, int weaponId, int position, int hand) {
    X1_PENDING_CALLED();
    (void)chrNo;
    (void)weaponId;
    (void)position;
    (void)hand;
    return 0;
}
X1_PENDING int x1_OptMntToWpnPos(int mountCode) {
    X1_PENDING_CALLED();
    (void)mountCode;
    return 0;
}

/* ---- Character and AGWS menus: their texts and functions (main/menu_para_pt_rate_get.c) ---- */

X1_PENDING const char x1_MenuAgwsAccessoryAvailableText[31] = "";
X1_PENDING const char x1_MenuAgwsAccessoryCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsAltSlotChoicesText[16] = "";
X1_PENDING const char x1_MenuAgwsAmmoCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsAmmoRemoveBlockedText[30] = "";
X1_PENDING const char x1_MenuAgwsAndEquipAnotherText[27] = "";
X1_PENDING const char x1_MenuAgwsAndEquipOnText[15] = "";
X1_PENDING const char x1_MenuAgwsArmSlotChoicesText[16] = "";
X1_PENDING const char x1_MenuAgwsAsPilotOfThisText[31] = "";
X1_PENDING const char x1_MenuAgwsAssignCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsAssignHelpText[26] = "";
X1_PENDING const char x1_MenuAgwsAssignPilotCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsAssignRemoveCancelText[21] = "";
X1_PENDING const char x1_MenuAgwsConfirmPromptText[15] = "";
X1_PENDING const char x1_MenuAgwsEngineUnitCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsEquipCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsEquipHelpText[31] = "";
X1_PENDING const char x1_MenuAgwsEquipUnequipCancelText[21] = "";
X1_PENDING const char x1_MenuAgwsEquipUnequipPilotText[20] = "";
X1_PENDING const char x1_MenuAgwsEquipWeaponOnText[17] = "";
X1_PENDING const char x1_MenuAgwsGrayedSlotChoicesText[76] = "";
X1_PENDING const char x1_MenuAgwsIsAssignedToText[17] = "";
X1_PENDING const char x1_MenuAgwsLeftAltCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsLeftAltLabel[7] = "";
X1_PENDING const char x1_MenuAgwsLeftArmCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsLeftArmLabel[7] = "";
X1_PENDING const char x1_MenuAgwsLeftShoulderCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsLeftShoulderLabel[12] = "";
X1_PENDING const char x1_MenuAgwsLeftShoulderSlotText[13] = "";
X1_PENDING const char x1_MenuAgwsListCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsNameLabel[1] = "";
X1_PENDING const char x1_MenuAgwsNothingEquippedText[18] = "";
X1_PENDING const char x1_MenuAgwsPilotChoicesText[26] = "";
X1_PENDING const char x1_MenuAgwsPilotCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsRemoveCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsRemoveWeaponFromText[20] = "";
X1_PENDING const char x1_MenuAgwsRightAltCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsRightAltLabel[7] = "";
X1_PENDING const char x1_MenuAgwsRightArmCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsRightArmLabel[7] = "";
X1_PENDING const char x1_MenuAgwsRightShoulderCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsRightShoulderLabel[12] = "";
X1_PENDING const char x1_MenuAgwsRightShoulderSlotText[13] = "";
X1_PENDING const char x1_MenuAgwsSelectPromptText[19] = "";
X1_PENDING const char x1_MenuAgwsSeparatorText[3] = "";
X1_PENDING const char x1_MenuAgwsShoulderSlotChoicesText[24] = "";
X1_PENDING const char x1_MenuAgwsUnequipCommandLabel[1] = "";
X1_PENDING const char x1_MenuAgwsUnequipHelpText[41] = "";
X1_PENDING const char x1_MenuAgwsViewHelpText[42] = "";
X1_PENDING const char x1_MenuAgwsWeaponAvailableText[28] = "";
X1_PENDING void x1_MenuCharactor(int partyMode) {
    X1_PENDING_CALLED();
    (void)partyMode;
    NOTE("the character menu (MenuCharactor)");
}
X1_PENDING int x1_MenuPasLengthGet(const char *text) {
    X1_PENDING_CALLED();
    (void)text;
    return 0;
}

/* ---- Top menu and its windows (main/menu_top_command_check.c) ---- */

X1_PENDING unsigned char *x1_MenuBackModelSet(unsigned char *buffer) {
    X1_PENDING_CALLED();
    (void)buffer;
    return 0;
}
X1_PENDING int x1_MenuInfoWindow(void *window, void *arg) {
    X1_PENDING_CALLED();
    (void)window;
    (void)arg;
    return 0;
}
X1_PENDING void x1_MenuPasWindow(struct WindowDX *window, void *arg) {
    X1_PENDING_CALLED();
    (void)window;
    (void)arg;
}
X1_PENDING int x1_MenuSelectWindow(void *window, void *arg) {
    X1_PENDING_CALLED();
    (void)window;
    (void)arg;
    return 0;
}
X1_PENDING void x1_MenuStatusDisp(void *window, void *arg) {
    X1_PENDING_CALLED();
    (void)window;
    (void)arg;
    NOTE("the menu status window (MenuStatusDisp)");
}
X1_PENDING void x1_TopMenu(void) {
    X1_PENDING_CALLED();
    NOTE("the top menu (TopMenu)");
}

/* ---- Ether menu (main/menu_ether.c) ---- */

X1_PENDING void x1_MenuEther(void) {
    X1_PENDING_CALLED();
    NOTE("the ether menu (MenuEther)");
}

/* ---- Load screen texts and background (main/file.c) ---- */

X1_PENDING const char x1_MenuItemCancelText[1] = "";
X1_PENDING const char x1_MenuItemInfoLabelsText[1] = "";
X1_PENDING void x1_endBackTexDraw(unsigned char *color) {
    X1_PENDING_CALLED();
    (void)color;
    NOTE("the menu background (endBackTexDraw)");
}

/* ---- Models of the menus (main/menu_model.c) ---- */

X1_PENDING void x1_MenuModelAllBreak(void) {
    X1_PENDING_CALLED();
}
X1_PENDING void x1_MenuModelControl2(void *unit, int mode) {
    X1_PENDING_CALLED();
    (void)unit;
    (void)mode;
}
X1_PENDING void x1_MenuModelCreate(void **output, int character) {
    X1_PENDING_CALLED();
    (void)output;
    (void)character;
}
X1_PENDING void x1_MenuModelDirectSendZClear(void) {
    X1_PENDING_CALLED();
}
X1_PENDING void x1_MenuModelExtFuncSet(void *unit, void *extFunc1, void *extFunc2) {
    X1_PENDING_CALLED();
    (void)unit;
    (void)extFunc1;
    (void)extFunc2;
}
X1_PENDING void *x1_MenuModelInit(void *pool) {
    X1_PENDING_CALLED();
    (void)pool;
    return 0;
}
X1_PENDING void x1_MenuModelMain(void) {
    X1_PENDING_CALLED();
    NOTE("the menu models (MenuModelMain)");
}
X1_PENDING void x1_MenuModelMemoryInit(void *base, int size) {
    X1_PENDING_CALLED();
    (void)base;
    (void)size;
}
X1_PENDING void x1_MenuModelMemorySet(int mode) {
    X1_PENDING_CALLED();
    (void)mode;
}
X1_PENDING void x1_MenuModelMenuMotionLoad(void) {
    X1_PENDING_CALLED();
}
X1_PENDING void x1_MenuModelUnitBreak(void *unit) {
    X1_PENDING_CALLED();
    (void)unit;
}
X1_PENDING void x1_MenuModelUnitOpen(void *unit, int drawType) {
    X1_PENDING_CALLED();
    (void)unit;
    (void)drawType;
}
X1_PENDING int x1_MenuModelWeaponCreate(void *unit, int drawType, int weaponIndex) {
    X1_PENDING_CALLED();
    (void)unit;
    (void)drawType;
    (void)weaponIndex;
    return 0;
}

/* ---- Skill menu (main/menu_skill.c) ---- */

X1_PENDING void x1_MenuSkill(void) {
    X1_PENDING_CALLED();
    NOTE("the skill menu (MenuSkill)");
}

/* ---- System menu (main/menu_system.c) ---- */

X1_PENDING void x1_MenuSystem(void) {
    X1_PENDING_CALLED();
    NOTE("the system menu (MenuSystem)");
}

/* ---- Tech menu (main/menu_tec.c) ---- */

X1_PENDING void x1_MenuTec(void) {
    X1_PENDING_CALLED();
    NOTE("the tech menu (MenuTec)");
}

/* ---- Menu background task (main/tya_menu_bg_entry.c) ---- */

X1_PENDING void x1_tyaMenuBgEntry(void *scheduler, void *work) {
    X1_PENDING_CALLED();
    (void)scheduler;
    (void)work;
    NOTE("the menu background task (tyaMenuBgEntry)");
}

/* ---- Shops (main/menu_shop.c) ---- */

X1_PENDING void x1_MenuShopMain(int shopType) {
    X1_PENDING_CALLED();
    (void)shopType;
    NOTE("the shop (MenuShopMain)");
}

/* ---- Database menu (overlay 2: tsk_umn_object_task_main.c) ---- */

X1_PENDING void x1_UmnMain(void) {
    X1_PENDING_CALLED();
    NOTE("the database menu (UmnMain)");
}
X1_PENDING void x1_UmnMain2(int menuId) {
    X1_PENDING_CALLED();
    (void)menuId;
    NOTE("the database menu (UmnMain2)");
}

/* ---- Battle debug switches and traces (overlay 1: debug_entry.c) ---- */

X1_PENDING int x1_plMutekiGet(void) {
    X1_PENDING_CALLED();
    return 0;
}
X1_PENDING int x1_enMutekiGet(void) {
    X1_PENDING_CALLED();
    return 0;
}
X1_PENDING int x1_plIchigekiGet(void) {
    X1_PENDING_CALLED();
    return 0;
}
X1_PENDING void x1_debugCmdPrint(void *unit, int selector) {
    X1_PENDING_CALLED();
    (void)unit;
    (void)selector;
}
X1_PENDING void x1_debugThinkPrint(short cmd, short pc, short newPc) {
    X1_PENDING_CALLED();
    (void)cmd;
    (void)pc;
    (void)newPc;
}

/* ---- Minigames (overlay 10: calc_vert_out_vec_edge.c, overlay 11: tanaka_test.c, overlay 12: rg_main.c) ---- */

X1_PENDING void x1_CardGameRoot(void) {
    X1_PENDING_CALLED();
    NOTE("the card game (CardGameRoot)");
}
X1_PENDING void x1_TanakaTest(void) {
    X1_PENDING_CALLED();
    NOTE("the test overlay 11 (TanakaTest)");
}
X1_PENDING void x1_RobotGameMain(void) {
    X1_PENDING_CALLED();
    NOTE("the robot minigame (RobotGameMain)");
}
