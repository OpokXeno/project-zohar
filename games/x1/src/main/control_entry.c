#include "common.h"
#include "shared.h"
#include "main/control_entry.h"
#include "main/xgl_cd.h"
#include "main/xgl_mc.h"
#include "main/xgl_menu.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"

/* Sound bank names ControlEntry loads before the boot logo: REGIST for effects, REGIST2 for the SWD. */
/* Overlay index of the boot logo / title screen (ov02). */
#define OVERLAY_TITLE 2

/* The title screen returns the chosen screen's entry address in the low 24
 * bits and the overlay index to load in the top byte. */
#define TITLE_ENTRY_MASK 0x00ffffff
#define TITLE_OVERLAY_SHIFT 24

/* First address of the work heap WorkEnd tracks. */
#define WORK_HEAP_START 0xA80000

/* sceCdMmode media: DVD. */
#define SCECdDVD 2

extern char x1_soundEffectBankName[];
extern char x1_sio2manModuleName[];
extern char x1_mcmanModuleName[];
extern char x1_mcservModuleName[];
extern char x1_padmanModuleName[];
extern char x1_libsdModuleName[];
extern char x1_ssdModuleName[];
extern char x1_rssdModuleName[];
extern const char x1_soundRegist2Path[16];
extern const char x1_iopRebootImagePath[32];

extern void x1_BootDisplay(void);
/* InitializeSystem is file-local. */
static void InitializeSystem(void);

extern void x1_xglCdLoadOverlay(int overlayId);

extern void x1_xglSoundLoadEffect(const char *bankName, void *buffer, int mode);
extern void x1_xglSoundLoadSwd(const char *swdName, void *buffer);
extern int x1_SsdAddWaveData(void *data, int size, int wave);
extern int x1_SsdSpuDmaCompleted(int wait);
extern void x1_xglRenderDispOn(void);
extern void x1_LogoFirst(void);
extern int x1_Title(void);

/* SCE SDK entry points that InitializeSystem calls to bring up the IOP and its CD and file-system modules. */
extern void sceSifInitRpc(int mode);

extern int sceCdInit(int mode);
extern int sceSifRebootIop(const char *img_file);
extern int sceSifSyncIop(void);
extern int sceSifInitIopHeap(void);
extern int sceSifLoadFileReset(void);
extern int sceCdMmode(int media);
extern int sceFsReset(void);
extern void *sceCdPOffCallback(void (*func)(void), void *old_func);

extern int x1_xglCdSifLoadModule(const char *path, int flags);

extern void x1_xglSoundInitial(void);
extern void x1_xglPadInitial(void);
extern void *x1_xglTaskInitial(void *pool, int capacity, int flags);
extern void x1_xglDmaInitial(void);
extern void x1_xglGeometryInit(void);
extern void x1_xglPacketInit(void);
extern void x1_xglFontInitial(void);
extern int x1_xglMovieInit(void);
char x1_soundEffectBankName[8] = "REGIST";

char x1_sio2manModuleName[8] = "sio2man";

char x1_mcmanModuleName[8] = "mcman";

char x1_mcservModuleName[8] = "mcserv";

char x1_padmanModuleName[8] = "padman";

char x1_libsdModuleName[8] = "libsd";

char x1_ssdModuleName[8] = "ssd";

char x1_rssdModuleName[8] = "rssd";

u8 *x1_WorkEnd = 0;

int x1_main_param_argc = 0;

char **x1_main_param_argv = 0;

/*
 * Loads the boot sound banks, waits for the SPU DMA transfer to finish,
 * shows the boot logo, then repeatedly runs the ov02 title screen: while it
 * returns 0 (no selection yet) or its own entry address (stay on title), it
 * reloads ov02 and calls it again; otherwise the low 24 bits are the chosen
 * screen's entry address and the top byte is the overlay to load before
 * jumping to it. Never returns.
 */
void x1_ControlEntry(void) {
    unsigned int selection;
    int (*entry)(void);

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
        if (selection == 0) {
            continue;
        }
        entry = (int (*)(void))(selection & TITLE_ENTRY_MASK);
        if (entry == x1_Title) {
            continue;
        }
        x1_xglCdLoadOverlay(selection >> TITLE_OVERLAY_SHIFT);
        entry();
    }
}

/*
 * Reboots and syncs the IOP, loads the CD, file-system and device modules, then
 * initializes the sound, pad, memory-card, task, DMA, geometry, packet, render,
 * font, movie and menu subsystems.
 */
static void InitializeSystem(void) {
    sceSifInitRpc(0);
    sceCdInit(0);
    while (sceSifRebootIop(x1_iopRebootImagePath) == 0) {
    }
    while (sceSifSyncIop() == 0) {
    }
    sceSifInitRpc(0);
    sceSifInitIopHeap();
    sceSifLoadFileReset();
    sceCdInit(0);
    sceCdMmode(SCECdDVD);
    sceFsReset();
    x1_xglCdSifLoadModule(x1_sio2manModuleName, 0);
    x1_xglCdSifLoadModule(x1_mcmanModuleName, 0);
    x1_xglCdSifLoadModule(x1_mcservModuleName, 0);
    x1_xglCdSifLoadModule(x1_padmanModuleName, 0);
    x1_xglCdSifLoadModule(x1_libsdModuleName, 0);
    x1_xglCdSifLoadModule(x1_ssdModuleName, 0);
    x1_xglCdSifLoadModule(x1_rssdModuleName, 0);
    sceCdPOffCallback(x1_xglCdPowerOffCB, 0);
    x1_WorkEnd = (u8 *)WORK_HEAP_START;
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
 * system and starts the thread library. The compiler emits the call to __main
 * (static and global constructors) at entry to main, so no source-level call is needed.
 */
int main(int argc, char **argv) {
    x1_main_param_argc = argc;
    x1_main_param_argv = argv;
    x1_BootDisplay();
    InitializeSystem();
    x1_xglThreadInitial();
    x1_xglThreadRotate();
    return 0;
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
const char x1_soundRegist2Path[16] = "sed\\REGIST2";

const char x1_iopRebootImagePath[32] = "cdrom0:\\IOP\\IOPRP24D.IMG;1";
