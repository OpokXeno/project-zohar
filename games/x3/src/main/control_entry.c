#include "common.h"
#include "shared.h"
#include "main/assert_fail.h"
#include "main/xgl_font.h"

void x3_xglSleep(void);
void x3_xglRenderFrame(void);
void x3_xglStudioUpdate(void);
void x3_xglCdControlThread(void);
void sceSifInitRpc(unsigned int mode);
void sceCdInit(unsigned int mode);
int sceSifRebootIop(const char *image);
int sceSifSyncIop(void);
void sceSifInitIopHeap(void);
void sceSifLoadFileReset(void);
void sceCdMmode(int media);
void sceFsReset(void);
void x3_xglCdInitHookNoop(void);
void x3_xglCdSifLoadModule(const char *name, const char *args);
void soundIopDriverStart(void);
void soundIopParam(int a, int b, int c);
void x3_xglCdInitial(void);
void x3_soundDriverSetup(void);
void x3_xglPadInitial(void);
void x3_xglMcInitial(void);
void x3_xglDmaInitial(void);
void x3_xglIntrInit(void);
void x3_xglGeometryInit(void);
void x3_xglPacketInitDoubleBuffer(unsigned int base, unsigned int size, float rate);
void x3_xglRenderInit(void);
void x3_moviePlayerSetSize(void);
void x3_systemStateInit(void);

const char x3_iopRebootImagePath[32] = "cdrom0:\\IOP\\IOPRP300.IMG;1";
const char x3_sio2manModuleName[8] = "sio2man";
const char x3_mcmanModuleName[8] = "mcman";
const char x3_mcservModuleName[8] = "mcserv";
const char x3_padmanModuleName[8] = "padman";
const char x3_libsdModuleName[8] = "libsd";
const char x3_sdrdrvModuleName[8] = "sdrdrv";
const char x3_adxiModuleName[16] = "cri_adxi";
const char x3_adxiModuleArgs[24] = "sdinit=0\0spucore=2";
const char x3_sndfiModuleName[8] = "sndfi";
const char x3_iopsubModuleName[16] = "iopsub";

/*
 * Boots the system: reboots the IOP and waits for it, loads its SIF, CD, memory card, pad, CRI and sound modules,
 * then initialises the CD, pad, memory card, DMA, interrupt, geometry, packet, render, font and movie subsystems.
 */
void x3_InitializeSystem(void) {
    sceSifInitRpc(0);
    sceCdInit(0);
    while (sceSifRebootIop(x3_iopRebootImagePath) == 0) {
    }
    while (sceSifSyncIop() == 0) {
    }
    sceSifInitRpc(0);
    sceSifInitIopHeap();
    sceSifLoadFileReset();
    sceCdInit(0);
    sceCdMmode(2);
    sceFsReset();
    x3_xglCdInitHookNoop();
    x3_xglCdSifLoadModule(x3_sio2manModuleName, 0);
    x3_xglCdSifLoadModule(x3_mcmanModuleName, 0);
    x3_xglCdSifLoadModule(x3_mcservModuleName, 0);
    x3_xglCdSifLoadModule(x3_padmanModuleName, 0);
    x3_xglCdSifLoadModule(x3_libsdModuleName, 0);
    x3_xglCdSifLoadModule(x3_sdrdrvModuleName, 0);
    soundIopDriverStart();
    soundIopParam(1, 0x8000, 0);
    x3_xglCdSifLoadModule(x3_adxiModuleName, x3_adxiModuleArgs);
    x3_xglCdSifLoadModule(x3_sndfiModuleName, 0);
    x3_xglCdSifLoadModule(x3_iopsubModuleName, 0);
    x3_xglCdInitial();
    x3_soundDriverSetup();
    x3_xglPadInitial();
    x3_xglMcInitial();
    x3_xglDmaInitial();
    x3_xglIntrInit();
    x3_iopSubBindRpcServer();
    x3_xglGeometryInit();
    x3_xglPacketInitDoubleBuffer(0xB00000, 0x180000, 50.0f);
    x3_xglRenderInit();
    x3_xglFontInitial();
    x3_moviePlayerSetSize();
    x3_systemStateInit();
}

extern int x3_mainParamArgc;
extern char **x3_mainParamArgv;
void bootRuntimeSetup(void);
void x3_BootDisplay(void);
void x3_xglCdOpenDevice(void);
void x3_xglRenderScaledBegin(void);
void x3_xglStudioInit(void);
void x3_seLoadMasterBank(void);
void x3_LogoFirst(void);
void x3_xglCdLoadOverlay(unsigned int overlay);
unsigned int x3_Title(void);

/* An overlay entry word (low 24 bits: the code address) seen as an address or as the function it names. */
typedef union TitleResultWord {
    unsigned int screenAddress;
    unsigned int (*call)(void);
} TitleResultWord;

/*
 * Program entry after the startup code: stores argc and argv, boots the display and the system, then loops over
 * the title screen. A 0 result or the title's own entry reruns it; any other result loads the overlay in its top
 * byte and calls the screen at the low 24 bits. Never returns.
 */
int x3_gameBootAndScreenLoop(int argc, char **argv) {
    unsigned int selection;
    TitleResultWord chosenScreen;

    bootRuntimeSetup();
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
    x3_xglCdLoadOverlay(1);
    x3_LogoFirst();

    for (;;) {
        x3_xglCdLoadOverlay(1);
        selection = x3_Title();
        if (selection == 0) {
            continue;
        }
        chosenScreen.screenAddress = selection & 0xFFFFFF;
        if (chosenScreen.call == x3_Title) {
            continue;
        }
        if ((selection >> 24) == 1) {
            continue;
        }
        x3_xglCdLoadOverlay(selection >> 24);
        chosenScreen.call();
    }
}

/* Runs one frame step: renders (draw, sound settings and pad read), ticks the disc service and updates the studios.
 * Every screen loop calls it once per frame. */
void x3_xglSleep(void) {
    x3_xglRenderFrame();
    x3_xglCdControlThread();
    x3_xglStudioUpdate();
}

int x3_mainParamArgc = 0;
char **x3_mainParamArgv = 0;
