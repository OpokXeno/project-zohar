#include "common.h"
#include "main/xgl_mc.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "main/movie_player.h"
#include "main/se_bank_load.h"
#include "main/sound_driver.h"
#include "main/xgl_dma_handler.h"
#include "main/xgl_cd.h"
#include "main/xgl_menu.h"
#include "main/xgl_task.h"
#include "main/xgl_pad.h"
#include "main/xgl_dma.h"
#include "main/control_entry.h"
#include "main/xgl_font.h"
#include "ov02/logo.h"
#include "ov02/boot_display.h"
#include "ov02/title.h"
#include "main/xgl_packet.h"

#include "main/xgl_2.h"
/* First address of the work heap WorkEnd tracks. */
#define WORK_HEAP_START 0xB00000

/* sceCdMmode media: DVD. */
#define SCECdDVD 2

/* Packet buffer of xglPacketInit: base, size and rate. */
#define PACKET_BUFFER_BASE 0xC00000
#define PACKET_BUFFER_SIZE 0x400000
#define PACKET_RATE 50.0f

extern const char x2_iopRebootImagePath[];
extern char x2_sio2manModuleName[];
extern char x2_mcmanModuleName[];
extern char x2_mcservModuleName[];
extern char x2_padmanModuleName[];
extern char x2_cdvdstmModuleName[];
extern char x2_libsdModuleName[];
extern const char x2_adxiModuleName[];
extern const char x2_adxiModuleArgs[];
extern const char x2_korgModuleName[];
extern const char x2_korgModuleArgs[];

/* SCE SDK entry points that bring up the IOP and its file system. */
void sceSifInitRpc(unsigned int mode);
int sceCdInit(int init_mode);
int sceSifRebootIop(const char *image);
int sceSifSyncIop(void);
int sceSifInitIopHeap(void);
int sceSifLoadFileReset(void);
int sceCdMmode(int media);
int sceFsReset(void);

/*
 * Reboots the IOP with IOPRP271, loads the SIF/CD/memory-card/pad/sound IOP
 * modules (XS2 adds cdvdstm, the CRI ADX driver and the KORG VAG driver and
 * drops XS1's ssd/rssd), then initialises every xgl subsystem.
 */
void x2_InitializeSystem(void) {
    sceSifInitRpc(0);
    sceCdInit(0);
    while (sceSifRebootIop(x2_iopRebootImagePath) == 0) {
    }
    while (sceSifSyncIop() == 0) {
    }
    sceSifInitRpc(0);
    sceSifInitIopHeap();
    sceSifLoadFileReset();
    sceCdInit(0);
    sceCdMmode(SCECdDVD);
    sceFsReset();
    x2_xglCdSifLoadModule(x2_sio2manModuleName, 0);
    x2_xglCdSifLoadModule(x2_mcmanModuleName, 0);
    x2_xglCdSifLoadModule(x2_mcservModuleName, 0);
    x2_xglCdSifLoadModule(x2_padmanModuleName, 0);
    x2_xglCdSifLoadModule(x2_cdvdstmModuleName, 0);
    x2_xglCdSifLoadModule(x2_libsdModuleName, 0);
    x2_xglCdSifLoadModule(x2_adxiModuleName, x2_adxiModuleArgs);
    x2_xglCdSifLoadModule(x2_korgModuleName, x2_korgModuleArgs);
    x2_WorkEnd = (u8 *)WORK_HEAP_START;
    x2_xglCdInitial();
    x2_soundDriverInit();
    x2_xglPadInitial();
    x2_xglMcInitial();
    x2_xglTaskInitial(0, 0, 0);
    x2_xglDmaInitial();
    x2_xglIntrInit();
    x2_xglGeometryInit();
    x2_xglPacketInit(PACKET_BUFFER_BASE, PACKET_BUFFER_SIZE, PACKET_RATE);
    x2_xglRenderInit();
    x2_xglFontInitial();
    x2_xglMovieInit();
    x2_xglMenuInitial();
}

/* ov02 (the title overlay): an empty function, the logo screen and the title screen. */

extern int x2_mainParamArgc;
extern char **x2_mainParamArgv;
extern const char x2_soundEffectBankName[];

/* Title's result: the low 24 bits are the entry address of the chosen screen, the top byte its overlay. */
#define TITLE_ENTRY_MASK 0xFFFFFF
#define TITLE_OVERLAY_SHIFT 24

/* Sound-bank slot and start address (in sound memory) of the system sound effects. */
#define SYSTEM_SE_SLOT 1
#define SYSTEM_SE_ADDRESS 0x5000

/*
 * Entry point: stores argc and argv in mainParamArgc and mainParamArgv, runs
 * InitializeSystem and the device, render and studio setup, loads the system
 * sound effects, shows the boot logo, then repeatedly runs the ov02 title
 * screen: while it returns 0 or its own entry address it reloads ov02 and
 * calls it again; otherwise the low 24 bits are the chosen screen's entry
 * address and the top byte is the overlay to load before jumping to it.
 * Never returns.
 *
 * The compiler emits the call to __main (running static/global constructors)
 * at entry to any function literally named main, as in XS1.
 */
int main(int argc, char **argv) {
    unsigned int selection;
    unsigned int (*entry)(void);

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
    x2_LogoFirst();

    for (;;) {
        x2_xglCdLoadOverlay(OVERLAY_TITLE);
        selection = x2_Title();
        if (selection == 0) {
            continue;
        }
        entry = (unsigned int (*)(void))(selection & TITLE_ENTRY_MASK);
        if (entry == x2_Title) {
            continue;
        }
        x2_xglCdLoadOverlay(selection >> TITLE_OVERLAY_SHIFT);
        entry();
    }
}

const char x2_iopRebootImagePath[32] = "cdrom0:\\IOP\\IOPRP271.IMG;1";

const char x2_adxiModuleName[16] = "cri_adxi";

const char x2_adxiModuleArgs[16] = "spucore=1";

const char x2_korgModuleName[16] = "korgivag";

const char x2_korgModuleArgs[48] = "vag=256\000key=256\000prg=64\000sbf=128\000seq=64\000ply=16";

char x2_sio2manModuleName[8] = "sio2man";

char x2_mcmanModuleName[8] = "mcman";

char x2_mcservModuleName[8] = "mcserv";

char x2_padmanModuleName[8] = "padman";

char x2_cdvdstmModuleName[8] = "cdvdstm";

char x2_libsdModuleName[8] = "libsd";

const char x2_soundEffectBankName[8] = "SYS_SE";

u8 *x2_WorkEnd = 0;

int x2_mainParamArgc = 0;

char **x2_mainParamArgv = 0;

signed char x2_uwamonoDrawDisabled = 1;
