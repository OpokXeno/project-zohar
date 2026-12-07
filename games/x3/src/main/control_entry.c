/*
 * The start of the game: the system set up, the first frame by hand, the logos, then the title screen and the screen
 * it chooses, again and again.
 */
#include "common.h"
#include "shared.h"
#include "main/assert_fail.h"
#include "main/control_entry.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "ov01/boot_display.h"
#include "ov01/logo.h"
#include "ov01/title.h"
#include "x3_boot.h"
#include "x3_memory.h"
#include "x3_sound_probe.h"

void x3_xglStudioUpdate(void);
void x3_soundDriverSetup(void);
void x3_xglPadInitial(void);
void x3_xglMcInitial(void);
void x3_xglGeometryInit(void);
void x3_moviePlayerSetSize(void);
void x3_systemStateInit(void);
void x3_xglStudioInit(void);
void x3_seLoadMasterBank(void);
void x3_dataModeRun(void);

/* The overlay of the play session and the data mode. OVERLAY_TITLE is main/xgl_cd.h's. */
#define OVERLAY_SESSION OVERLAY_BATTLE

/*
 * Initialises every module of the system library: the fixed memory of the game, the disc, the sound driver, the pads,
 * the memory cards, the geometry, the render step, the font, the movie size and the system state.
 *
 * The original first restarted the console's second processor and loaded its program modules (the serial ports, the
 * memory cards, the pads, the sound library and the two sound drivers, the stream reader and the helper service
 * that keeps the stores of iopSub), then set up the transfer channels, the interrupt handlers, the helper service's
 * connection and the two packet buffers. The port has none of them.
 */
void x3_InitializeSystem(void) {
    x3_memInit();
    x3_xglCdInitial();
    x3_soundDriverSetup();
    x3_xglPadInitial();
    x3_xglMcInitial();
    x3_xglGeometryInit();
    x3_xglRenderInit();
    x3_xglFontInitial();
    x3_moviePlayerSetSize();
    x3_systemStateInit();
}

/*
 * Program entry: stores argc and argv, boots the display and the system, runs one frame by hand with the cameras set
 * up between its steps, loads the master sound bank, shows the logos and then runs the title screen again and again.
 * What the title returns says where to go (TITLE_SELECT_ in main/control_entry.h): into the play session or into
 * the data mode, both in the session's overlay. Never returns.
 *
 * The original title returned the address of the chosen screen in the low 24 bits of a word and its overlay in the
 * top byte. The loop ran the title again on a result of 0, on the title's own entry and on any entry in the title's
 * overlay: the logo slides, which the title cannot choose, were never shown from it.
 */
int x3_gameBootAndScreenLoop(int argc, char **argv) {
    int selection;

    x3_mainParamArgc = argc;
    x3_mainParamArgv = argv;
    x3_BootDisplay();
    x3_InitializeSystem();
    x3_xglCdOpenDevice();
    x3_xglRenderScaledBegin();
    x3_xglRenderFrame();
    x3_xglCdControlThread();
    x3_xglStudioInit();
    x3_xglStudioUpdate();
    x3_seLoadMasterBank();
    x3_xglCdLoadOverlay(OVERLAY_TITLE);
    /* PORT: the game argument sound= plays one sound in place of the logos and the title (it holds the frame loop). */
    x3_sound_probe_run();
    /* PORT: the game argument scene= starts the play session in a chosen place instead of the logos and the title. */
    if (!x3_boot_run_start_scene()) {
        x3_LogoFirst();
    }
    /* PORT: the game argument test= runs one of the developers' test programs before the first title screen. */
    x3_boot_run_test();

    for (;;) {
        x3_xglCdLoadOverlay(OVERLAY_TITLE);
        selection = x3_Title();
        switch (selection) {
        case TITLE_SELECT_GAME:
            x3_xglCdLoadOverlay(OVERLAY_SESSION);
            /* PORT: runs Game and counts the session for the run report. */
            x3_boot_run_game();
            break;
        case TITLE_SELECT_DATA_MODE:
            x3_xglCdLoadOverlay(OVERLAY_SESSION);
            x3_dataModeRun();
            break;
        default: break;
        }
    }
}

int x3_mainParamArgc = 0;
char **x3_mainParamArgv = 0;
