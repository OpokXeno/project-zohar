/* Stand-ins for the functions of the boot path whose files are not ported yet.
 *
 * Each is weak, so the real function takes its place the moment its file joins the build, and
 * each starts with ZDBG_STAND_IN, which counts its calls for the report of an automated run
 * (zohar/zdbg_stand_in.h). An integration that ports a file removes its group from here. */
#include "x2_port.h"

#include "main/xgl_thread.h"
#include "main/control_entry.h"
#include "main/xgl_font.h"
#include "main/game_data.h"
#include "main/menu_scene.h"
#include "main/nml_model_set.h"
#include "main/pxy_frame_alpha.h"
#include "main/pxy_profile.h"
#include "main/save_screen.h"
#include "main/sound_driver.h"
#include "main/act_3.h"
#include "main/face_point.h"
#include "main/TiDrawJoint.h"
#include "main/TiWater.h"
#include "main/undulate.h"
#include "main/xenoActor.h"
#include "x2_models.h"
#include "zohar/zlog.h"
#include "main/xgl_hdd.h"
#include "main/ysegf.h"
#include "ov02/title_hdd_install.h"
#include "main/xgl_mc_request.h"
#include "zohar/zdbg_stand_in.h"

#define X2_PENDING __attribute__((weak))


/* ---- main/sef.c, main/gifState.c: effects and screen effects ---- */

/* ---- main/xgl_menu.c ---- */

/* ---- main/movie_player.c ---- */

/* ---- main/sound_driver.c, main/se_bank_load.c ---- */

/* ---- sound effects ---- */

/* ---- main/game_data.c: the play session ---- */

/* ---- main/sound_driver.c: the music slots ---- */

/* ---- main/save_screen.c: the configuration screen and the load screen ---- */

/* ---- What the start of a play session resets (ov02/title_game_init.c) ---- */

/* ---- Objects of files that are not ported yet ---- */

/* ---- main/pxy_frame_alpha.c: fills of the picture's alpha between the passes ---- */

/* ---- main/act_3.c: the shadows of the actors ---- */

/* ---- main/undulate.c: the collision object of an actor ---- */

/* ---- The test windows and tools of the debug menus (main/test_128.c, main/test_129.c) ----
 * The window library of the development menus and the event tool are not ported. Their callers
 * stay in code no shipped path reaches: the other systems' linkers drop it unreferenced, the one
 * of Windows resolves every reference first. */

struct WindowCreateParam;
struct HeapWindowInfo;
struct HeapWindowRow;

X2_PENDING int x2_testWindowCreate(struct WindowCreateParam *pParam, int parentWindow) {
    ZDBG_STAND_IN();
    return -1;
}
X2_PENDING int x2_testWindowFindByName(int parentWindow, const char *pName) {
    ZDBG_STAND_IN();
    return -1;
}
X2_PENDING void x2_testWindowShow(int window) {
    ZDBG_STAND_IN();
}
X2_PENDING void *x2_testWindowGetUserData(int window) {
    ZDBG_STAND_IN();
    return 0;
}
X2_PENDING void x2_testWindowGetInfo(int window, struct HeapWindowInfo *pInfo) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_testWindowDrawLine(int window, int x0, int y0, int x1, int y1, u32 color) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_testWindowAddRow(int window, struct HeapWindowRow *pRow) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_testWindowClearRows(void) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_testWindowSetColumnTable(int window, void *table) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_testWindowSetRefreshCallback(int window, void (*pCallback)(int)) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_testWindowSetText(const char *pText, int window) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_testOverlayMenuOpen(int a, int b, int c, int d, int e) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_testCfEventToolRun(void) {
    ZDBG_STAND_IN();
    zlog_write(zlog_channel("x2"), ZLOG_WARN, "the event tool of the test menu is not present in this build");
}

/* The draw page of the render state for gsMakeFrame (main/gs_make_frame.c), until its member of
 * x2_sRender is named. */
X2_PENDING u16 x2_sRenderFlipBase;

/* ---- main/TiWater.c ---- */

/* ---- main/face_point.c: the culling volumes of a map. There are none until it is ported. ---- */

/* ---- main/TiDrawJoint.c: the debug drawing of an actor's joints ---- */
