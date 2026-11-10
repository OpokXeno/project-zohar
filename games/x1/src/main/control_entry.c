#include "common.h"
#include "shared.h"
#include "main/control_entry.h"
#include "main/ssd_1.h"
#include "main/xgl_1.h"
#include "main/xgl_cd.h"
#include "main/xgl_dma.h"
#include "main/xgl_font.h"
#include "main/xgl_mc.h"
#include "main/xgl_menu.h"
#include "main/xgl_render.h"
#include "main/xgl_task.h"
#include "main/xgl_thread.h"
#include "x1_boot.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"

/* Overlay index of the boot logo / title screen (ov02). */
#define OVERLAY_TITLE 2

extern const char x1_soundRegist2Path[16];

extern void x1_BootDisplay(void);

extern void x1_xglCdLoadOverlay(int overlayId);

extern void x1_xglSoundLoadEffect(const char *bankName, void *buffer, int mode);
extern int x1_xglSoundLoadSwd(const char *swdName, void *buffer);
extern void x1_xglRenderDispOn(void);
extern void x1_LogoFirst(void);
extern int x1_Title(void);

extern void x1_xglSoundInitial(void);
extern void x1_xglPadInitial(void);
extern void x1_xglGeometryInit(void);
extern void x1_xglPacketInit(void);

/* Sound bank names ControlEntry loads before the boot logo: REGIST for effects, REGIST2 for the SWD. */
char x1_soundEffectBankName[8] = "REGIST";

u8 *x1_WorkEnd = 0;

int x1_main_param_argc = 0;

char **x1_main_param_argv = 0;

/* The scope that owns the work area for the whole session. */
static ZmemScope *sWorkScope;

/*
 * Loads the boot sound banks, waits for the transfer of their waves to sound memory to
 * finish, shows the boot logo, then repeatedly runs the ov02 title screen. While the title
 * returns a selection without a destination (nothing was started), it reloads ov02 and
 * calls the title again. Otherwise it loads the overlay of the selection and calls its
 * entry, and shows the title again when that returns. Never returns.
 *
 * The original title returned the entry address in the low 24 bits and the overlay index in
 * the top byte of one word. The selection is now a value of X1TitleSelection, and
 * x1_title_destination gives the overlay and the entry.
 */
void x1_ControlEntry(void *argument) {
    int selection;
    const X1TitleDestination *destination;

    (void)argument;
    x1_xglSleep();
    x1_xglSoundLoadEffect(x1_soundEffectBankName, x1_WorkEnd, 0);
    x1_xglSoundLoadSwd(x1_soundRegist2Path, x1_WorkEnd);
    x1_SsdAddWaveData(x1_WorkEnd, 0, 0);
    while (x1_SsdSpuDmaCompleted(0) != 0) {
    }
    x1_xglRenderDispOn();
    x1_xglCdLoadOverlay(OVERLAY_TITLE);
    x1_LogoFirst();

    for (;;) {
        x1_xglCdLoadOverlay(OVERLAY_TITLE);
        selection = x1_Title();
        destination = x1_title_destination(selection);
        if (destination == 0 || destination->entry == 0) {
            continue;
        }
        x1_xglCdLoadOverlay(destination->overlay);
        destination->entry();
    }
}

/*
 * Gives the work area its memory and initializes the sound, file, pad, memory-card, task,
 * DMA, geometry, packet, render, font, movie and menu subsystems, in this order.
 *
 * The original first restarted the second processor, loaded its device and sound driver
 * modules and installed the power-off callback. None of that exists here: the devices
 * belong to the base library, and the sound driver is part of the program. It then set
 * WorkEnd to the fixed address where the work area began. The area is now a block of the
 * game memory with the original's size, owned by a scope that lasts for the session.
 */
void x1_InitializeSystem(void) {
    if (sWorkScope == 0) {
        sWorkScope = zmem_scope_open(ZMEM_SESSION, "x1 work area");
        x1_WorkEnd = zmem_alloc(sWorkScope, WORK_AREA_SIZE, 64, "work area");
        if (x1_WorkEnd == 0) {
            zlog_write(zlog_channel("x1"), ZLOG_ERROR, "no memory for the work area of %d bytes", WORK_AREA_SIZE);
        }
    }
    x1_xglSoundInitial();
    x1_xglCdInitial();
    x1_xglPadInitial();
    x1_xglMcInitial();
    x1_xglTaskInitial(0, 0, 0);
    x1_xglDmaInitial();
    x1_xglGeometryInit();
    x1_xglPacketInit();
    x1_xglRenderInit();
    x1_xglFontInitial();
    x1_xglMovieInit();
    x1_xglMenuInitial();
}

/*
 * Entry point: stores argc and argv, shows the boot display, initializes the
 * system and starts the thread library. Returns when the threads have stopped, which is
 * when the game was asked to exit: the original never returned from the thread rotation.
 */
int x1_main(int argc, char **argv) {
    x1_main_param_argc = argc;
    x1_main_param_argv = argv;
    x1_BootDisplay();
    x1_InitializeSystem();
    x1_xglThreadInitial();
    x1_xglThreadRotate();
    return 0;
}

const char x1_soundRegist2Path[16] = "sed\\REGIST2";
