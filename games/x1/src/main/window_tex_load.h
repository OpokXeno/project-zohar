/*
 * TU-local declarations of main/tu160 (src/main/window_tex_load.c).
 */

#ifndef SRC_MAIN_WINDOW_TEX_LOAD_H
#define SRC_MAIN_WINDOW_TEX_LOAD_H

#include "xgl_render.h"
#include "main/xgl_studio.h"
#include "main/xgl_pad.h"
#include "main/menu_1.h"
#include "main/end_print.h"
#include "main/game.h"
#include "main/game_snap_shot.h"
#include "main/look_at_player.h"
#include "main/menu_model.h"
#include "main/nml_model_set.h"
#include "main/res_get_path.h"
#include "main/window_tex_load.h"
#include "main/xgl_camera.h"
#include "main/xgl_font.h"
#include "main/xgl_sound.h"

/* SAVE_UMN_MAIL_DATA (main/party.h) addresses the UMN mail table. */
/* The saved mailbox table begins at the UMN database-state window. */
#define SAVE_UMN_MAIL_BOXES 0x1025c

#define MENU_BG_CAMERA_ROTATION_X (-0.42479878664016724f)
#define MENU_BG_CAMERA_ROTATION_Z (2.784193754196167f)
#define MENU_BG_CAMERA_POSITION_Z (7.0559511184692383f)

/* Only the menu's flags word is accessed here. The defining game TU models
 * the complete GameLoopState object. */
typedef struct GameLoopStateLayout {
    unsigned char unmodeled_00[0x10];
    int flags;
} GameLoopStateLayout;

typedef struct {
    u64 initial_word;
    u64 palette_packet;
    u64 color_packet;
    u64 trailing_word;
    u32 colors[512];
    int camera_id;
    u32 unmodeled_824;
    u32 tasks_finished;
    unsigned char initialization_values[4];
    float rotation_x;
    u32 reset_value;
    float rotation_z;
    float camera_position_z;
    StudioCamera saved_camera;
} MenuBgTaskParameters;

typedef struct {
    char path[26];
} MenuModelPath;

typedef struct {
    short menu_page[11];
} UmnTextPageMap;

/* The start of a batdat.bin unit record, as OV01's dataUnitInitGet returns it. */
typedef struct {
    unsigned short max_hp;
    unsigned char unmodeled_02[0x16];
    unsigned short weakness_flags;
} UmnUnitInitRecord;

/*
 * A batdat.bin gain record, as OV01's dataGainGet returns it: the rewards of
 * one enemy and its normal and rare drop items. Each item is a group (the
 * menu text page of its table) and an id within it.
 */
typedef struct {
    int experience;
    unsigned short money;
    unsigned char tech_points;
    unsigned char ether_points;
    unsigned char skill_points;
    unsigned char unmodeled_09[4];
    unsigned char item_group;
    unsigned char rare_item_group;
    unsigned char unmodeled_0f;
    unsigned char item_id;
    unsigned char rare_item_id;
} UmnGainRecord;

/*
 * One U.M.N. database record of an enemy, the data of its analysis window.
 * Both HP words hold the maximum HP, because the window shows current/max.
 */
typedef struct {
    char unit_name[0x20];
    short current_hp;
    short max_hp;
    short weakness_flags;
    unsigned char unmodeled_26[2];
    unsigned int tech_points;
    unsigned int ether_points;
    unsigned int skill_points;
    int experience;
    unsigned long long money;
    char item_name[0x12];
    char rare_item_name[0x16];
} UmnGunoRecord;

extern x1_UmnDataBase UmnDataBaseStateData[1];
extern int x1_MenuLoadCount;
extern unsigned char x1_MenuBibrationAct;
extern unsigned char x1_MenuBibrationCount;
extern unsigned char x1_MenuBibrationPad;
extern unsigned char x1_MenuBibrationSpeed;
extern short x1_UmnKosmosSpecialBox[4];
extern XglPadRecord x1_PadData[2];
extern GameLoopStateLayout x1_GameLoopState;
extern XglRenderFadeCallback x1_MenuCfTaiki[8];
extern const char *file_name_0[3];
extern unsigned char *x1_MenuWinAddr;
extern int original_font_no_1;
extern MenuBgTaskParameters *x1_MenuBgParam;
extern int x1_MenuBgCameraId;
extern StudioCamera *x1_MenuBgKeepCamera;
extern const MenuModelPath x1_tairetuTexturePath;
extern unsigned char *x1_MenuTairetuModelXtxAddr;
extern unsigned char *x1_MenuTairetuModelLexAddr;
extern unsigned char *x1_MenuTairetuModelPointerXtxAddr;
extern unsigned char *x1_MenuTairetuModelPointerLexAddr;
extern int x1_mini_game_no;
extern int x1_MenuDrillCall;
extern XglTaskScheduler *x1_MenuTask;
extern unsigned char *x1_MenuModelWorkTop;
extern int x1_UmnSimulationNo;
extern int x1_MenuScenarioNo;
extern UmnGunoRecord *x1_UmnGunoDataBaseTop;
extern XglTaskScheduler *x1_MenuTask_XMX;
extern unsigned char *x1_MainMenuWorkEnd;
extern void *x1_MenuModelOut[4];
extern const UmnTextPageMap x1_menuTextPageTable;
extern unsigned char x1_defaultCharacterBuffer[];

/*
 * The fourth argument of xglCdReadFile is the completion-callback slot that
 * xglCdReadFilePart stores at +0x0c of the read request (main:0x0021DFAC).
 * It selects a default callback for the small values it tests first - 0 takes
 * the global default, 1 takes xglCdDummyCallback (0x0021D698) and 2 takes
 * xglCdDefaultCallback (0x0021D690), main:0x0021DEFC..0x0021DF50 - and uses
 * any other value as the callback address itself.  The slot is an int, so a
 * caller that supplies its own callback passes its address as one.
 */
void x1_MenuLoadFile(const char *name, void *buffer);

static void menuCallback(int event);
void x1_UmnDataBaseMonsterSet(int monster_id);
int x1_UmnDataBaseMonsterCheck(int monster_id);
void x1_MenuLoadEnd(void);

/* Defined in main/xgl_cd.c (main:0x0021e330). */
extern void x1_xglCdReadCancel(void);

/*
 * The vibration request MenuBibrationMain replays: while count is non-zero it
 * decrements it and writes speed to actuator act of pad slot pad in PadData.
 * All four are unsigned bytes (MenuBibrationMain reads them with lbu, and
 * subMenuSystemMain passes speed 0x80).
 */
void x1_MenuBibrationSet(unsigned char pad, unsigned char act, unsigned char speed, unsigned char count);

void x1_MenuBibrationInit(void);
void x1_UmnkosmosSpecialInit(void);
extern int x1_xglFontLoad(int font, void (*callback)(int));
extern void *x1_xglTaskInitial(void *pool, int capacity, int flags);
extern StudioCamera *x1_xglStudioGetActiveCamera(void);
extern void x1_tyaMenuBgEntry(XglTaskScheduler *scheduler, MenuBgTaskParameters *work);

extern void x1_GameCFSoundMenuPurge(int);
extern void *x1_xglStudioGetLight2(void);
extern void x1_xglLightIntensityAmbient(void *, void *);
extern void x1_xglLightIntensityParallel(void *, int, void *);
extern void x1_xglLightDirection(void *, int, void *);
extern unsigned char *x1_MenuBackModelSet(unsigned char *);
extern unsigned char *x1_MenuMapExTextLoad(unsigned char *, int);
extern unsigned char *x1_MenuTairetuLoad(unsigned char *, int);
extern void x1_TopMenu(void);
extern int x1_MenuItem(void);
extern void x1_MenuEther(void);
extern void x1_MenuCharactor(int);
extern void x1_MenuTec(void);
extern void x1_MenuSkill(void);
extern void x1_MenuAgws(void);
extern void x1_UmnInterface(void);
extern void x1_MenuSystem(void);
extern void x1_xglFontDebugHex(int, int, int, int);
extern void x1_xglPadSetRepeat(int, unsigned short, int, int);
extern void x1_xglCullingIgnoreOff(void);
extern void x1_nmlModelSendMenuEnd(void);
extern void x1_GameStateRestoreCameraLight(void);
extern void x1_Game_Data_Push(void);
extern void x1_Game_Data_Pop(void);
extern void x1_ACT_init(void);
extern void x1_xglCdLoadOverlay(int);
extern void x1_RobotGameMain(void);
extern void x1_CardGameRoot(void);
extern void x1_TanakaTest(void);
extern void x1_xglRenderClearDepth(void);
extern void x1_nmlModelInit(void);
extern void x1_dataSpecLearnSet(int category, int item);
/* OV01's dataUnitInitGet and dataGainGet. */
extern UmnUnitInitRecord *x1_dataUnitInitGet(int unit_id);
extern UmnGainRecord *x1_dataGainGet(int unit_id);
extern const char *const *x1_dataEnemyNameGet(int unit_id);
extern char *strcpy(char *destination, const char *source);
extern void x1_UmnMain(void);

#endif /* SRC_MAIN_WINDOW_TEX_LOAD_H */
