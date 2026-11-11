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

/* ---- The field object test and its debug switches (main/karakama_test.c) ---- */

X1_PENDING signed char x1_printflg;
X1_PENDING signed char x1_collflg;
X1_PENDING signed char x1_dispflg;
X1_PENDING signed char x1_lineflg;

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

/* The entry of overlay 11, for programs that do not link the overlay (tests of the main unit).
 * The program links every library whole, so the overlay's own entry wins there. */
X1_PENDING void x1_TanakaTest(void) {
    X1_PENDING_CALLED();
    NOTE("the test overlay 11 (TanakaTest)");
}
/* The minigame of overlay 11 (ov11/mini_g.c). Main reports that the game has ended, so that
 * its caller's loop returns. */
X1_PENDING void x1_MiniG_Init(void) {
    X1_PENDING_CALLED();
    NOTE("the minigame of overlay 11 (MiniG_Init)");
}
X1_PENDING int x1_MiniG_Main(void) {
    X1_PENDING_CALLED();
    return 1;
}
