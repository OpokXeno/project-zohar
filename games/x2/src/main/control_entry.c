#include "common.h"
#include "main/xgl_mc.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "main/movie_player.h"
#include "main/se_bank_load.h"
#include "main/sound_driver.h"
#include "main/xgl_cd.h"
#include "main/xgl_menu.h"
#include "main/xgl_task.h"
#include "main/xgl_pad.h"
#include "main/control_entry.h"
#include "main/xgl_font.h"
#include "main/game_data.h"
#include "ov02/logo.h"
#include "ov02/boot_display.h"
#include "ov02/title.h"
#include "main/xgl_2.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "x2_boot.h"
#include "x2_sound_probe.h"

/* The work area that WorkEnd tracks. On the console it began at a fixed address and had
 * 1 MiB, up to the two packet buffers of 2 MiB each. A loader that wrote past its end wrote
 * into those buffers without harm, so the port's work area has that much room behind it. */
#define WORK_AREA_SIZE 0x100000
#define WORK_AREA_OVERRUN_SIZE 0x400000

/* The overlay of the play session: the battle program and the script machine. */
#define OVERLAY_SESSION 1

/* Sound bank slot and start address (in sound memory) of the system sound effects. */
#define SYSTEM_SE_SLOT 1
#define SYSTEM_SE_ADDRESS 0x5000

extern int x2_mainParamArgc;
extern char **x2_mainParamArgv;
extern const char x2_soundEffectBankName[];

/* The scope that owns the work area for the whole session. */
static ZmemScope *sWorkScope;
/* The end of the console's work area, where its packet buffers began. */
static u8 *sWorkLimit;

/* Bytes of the work area in use, counted from its start, for the port's debug panels. More
 * than WORK_AREA_SIZE means that the console would have written into its packet buffers. */
size_t x2_work_area_used(void) {
    if (sWorkLimit == 0 || x2_WorkEnd == 0)
        return 0;
    return (size_t)(x2_WorkEnd - (sWorkLimit - WORK_AREA_SIZE));
}

/*
 * Takes the work area and initialises every module of the system library. The original
 * first restarted the console's second processor and loaded its program modules (pads,
 * memory cards, disc streaming and the two sound drivers). The port has none of them.
 */
void x2_InitializeSystem(void) {
    if (sWorkScope == 0) {
        sWorkScope = zmem_scope_open(ZMEM_SESSION, "x2 work area");
        x2_WorkEnd = zmem_alloc(sWorkScope, WORK_AREA_SIZE + WORK_AREA_OVERRUN_SIZE, 64, "work area");
        if (x2_WorkEnd == 0) {
            zlog_write(zlog_channel("x2"), ZLOG_ERROR, "no memory for the work area of %d bytes",
                       WORK_AREA_SIZE + WORK_AREA_OVERRUN_SIZE);
        }
        sWorkLimit = x2_WorkEnd != 0 ? x2_WorkEnd + WORK_AREA_SIZE : 0;
    }
    x2_xglCdInitial();
    x2_soundDriverInit();
    x2_xglPadInitial();
    x2_xglMcInitial();
    x2_xglTaskInitial(0, 0, 0);
    x2_xglGeometryInit();
    x2_xglRenderInit();
    x2_xglFontInitial();
    x2_xglMovieInit();
    x2_xglMenuInitial();
}

/*
 * Entry point: stores argc and argv, initialises the system, runs one frame by hand with
 * the studio set up between its steps, loads the system sound effects, shows the logos and
 * then runs the title screen again and again. What the title returns says where to go
 * (TITLE_SELECT_ in main/control_entry.h): nowhere, to the logo slides or into the play
 * session, each in its overlay. Never returns.
 *
 * The original title returned the address of the chosen screen in the low 24 bits of a word
 * and its overlay in the top byte.
 */
int x2_main(int argc, char **argv) {
    unsigned int selection;

    x2_mainParamArgc = argc;
    x2_mainParamArgv = argv;
    x2_BootDisplay();
    x2_InitializeSystem();
    x2_xglCdOpenDevice();
    x2_xglRenderAndMovieInit();
    x2_xglRenderFrame();
    x2_xglCdControlThread();
    x2_xglStudioSetup();
    x2_xglStudioUpdate();
    x2_xglRenderDispOn();
    x2_seBankLoad(SYSTEM_SE_SLOT, x2_soundEffectBankName, SYSTEM_SE_ADDRESS);
    x2_xglCdLoadOverlay(OVERLAY_TITLE);
    /* PORT: the game argument sound= plays one sound in place of the logos and the title (it holds the frame loop). */
    x2_sound_probe_run();
    /* PORT: the game argument scene= starts the play session in a chosen place instead of the logos and the title. */
    if (!x2_boot_run_start_scene()) {
        x2_LogoFirst();
    }
    /* PORT: the game argument test= runs one of the developers' test programs before the first title screen. */
    x2_boot_run_test();

    for (;;) {
        x2_xglCdLoadOverlay(OVERLAY_TITLE);
        selection = x2_Title();
        switch (selection) {
        case TITLE_SELECT_LOGO_SLIDES:
            x2_xglCdLoadOverlay(OVERLAY_TITLE);
            x2_logoShowSlides();
            break;
        case TITLE_SELECT_GAME:
            x2_xglCdLoadOverlay(OVERLAY_SESSION);
            /* PORT: runs Game and counts the session for the run report. */
            x2_boot_run_game();
            break;
        default: break;
        }
    }
}

const char x2_soundEffectBankName[8] = "SYS_SE";

u8 *x2_WorkEnd = 0;

int x2_mainParamArgc = 0;

char **x2_mainParamArgv = 0;

signed char x2_uwamonoDrawDisabled = 1;
