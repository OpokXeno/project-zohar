#include "common.h"
#include "shared.h"
#include "main/sb_vm.h"
#include "main/sb_natives.h"
#include "main/xgl_2.h"
#include "x3_sb_ref.h"
#include "quadword.h"
#include "main/cameraShared.h"
#include "main/battleCamShotShared.h"

#include "main/filter.h"
#include "main/xgl_render.h"
#include "zohar/zr.h"
/* Messages in a thread's queue (sbQueueReset: first 0, last 0xF). */
#define SB_QUEUE_LAST 0xF

struct SbThread;

void x3_sbFatal(struct SbThread *thread);

void x3_sbFatalReport(struct SbThread *thread, int pc);

/* The argument count of the current call: the word below the stack top. */
int x3_VM_PLUGIN_CNT_GET(SbThread *thread) {
    return thread->stack[thread->sp - 1];
}

/* Returns the word of argument argumentNumber (1-based) of the current call. */
int x3_vmArgGet(SbThread *thread, int argumentNumber) {
    int *frameTop;
    int argumentCount;

    frameTop = thread->stack + thread->sp;
    argumentCount = frameTop[-1];
    if (argumentCount < argumentNumber || argumentNumber == 0) {
        x3_sbFatal(thread);
    }
    return frameTop[-2 - (argumentCount - argumentNumber)];
}

/* Returns argument argumentNumber (1-based) of the current call as a float, scaled by 0.01f. */
f32 x3_vmArgFloatGet(SbThread *thread, int argumentNumber) {
    return x3_vmArgGet(thread, argumentNumber) * 0.01f;
}

/* Returns the tag byte of argument argumentNumber (1-based) of the current call. */
int x3_vmArgTagGet(SbThread *thread, int argumentNumber) {
    int *frameTop;
    signed char *tagTop;
    int argumentCount;

    frameTop = thread->stack + thread->sp;
    tagTop = thread->tags + thread->sp;
    argumentCount = frameTop[-1];
    if (argumentCount < argumentNumber || argumentNumber == 0) {
        x3_sbFatal(thread);
    }
    return tagTop[-2 - (argumentCount - argumentNumber)];
}

/*
 * Reports whether argument argumentNumber has a zero tag. An index past the frame's argument count returns 1.
 */
int x3_vmArgTagIsZero(SbThread *thread, int argumentNumber) {
    int *frameTop;
    signed char *tagTop;
    int argumentCount;

    frameTop = thread->stack + thread->sp;
    tagTop = thread->tags + thread->sp;
    if (argumentNumber == 0) {
        x3_sbFatal(thread);
    }
    argumentCount = frameTop[-1];
    if (!(argumentCount >= argumentNumber)) {
        return 1;
    }
    return tagTop[-2 - (argumentCount - argumentNumber)] == 0;
}

/* Returns argument argumentNumber of the current call when its tag is nonzero, else fallbackValue. */
int x3_vmArgGetOrDefault(SbThread *thread, int argumentNumber, int fallbackValue) {
    int argumentValue;

    argumentValue = fallbackValue;
    if (x3_vmArgTagIsZero(thread, argumentNumber) == 0) {
        argumentValue = x3_vmArgGet(thread, argumentNumber);
    }
    return argumentValue;
}

/* Float form of vmArgGetOrDefault: argument argumentNumber as a scaled float when its tag is nonzero, else
 * fallbackValue. */
f32 x3_vmArgFloatGetOrDefault(SbThread *thread, int argumentNumber, f32 fallbackValue) {
    f32 argumentValue;

    argumentValue = fallbackValue;
    if (x3_vmArgTagIsZero(thread, argumentNumber) == 0) {
        argumentValue = x3_vmArgFloatGet(thread, argumentNumber);
    }
    return argumentValue;
}

/* The string table of an image (header +0x10): the words of its index array start indexOffset bytes from the table,
 * stringCount entries long; the string data follows the index words. */
struct SbStringTable {
    int indexOffset; /* +0x00 */
    int stringCount; /* +0x04 */
};

/* String table of the image (a leaf in main/tu105). */
struct SbStringTable *x3_sbStringTableGet(struct SbImageHeader *image);

/* Address of string `key` (a string index of the image's string table, as the text arguments of natives are), or 0 when
 * it is past the table. */
char *x3_vmStringGet(SbThread *thread, int key) {
    struct SbStringTable *stringTable;
    char *indexArray;

    stringTable = x3_sbStringTableGet(thread->image);
    if (!(key < stringTable->stringCount)) {
        return 0;
    }
    indexArray = (char *)stringTable + stringTable->indexOffset;
    return indexArray + stringTable->stringCount * 4 + ((int *)indexArray)[key];
}

/* Address of entry `index` of the SBL library image attached to the thread's image (header +0x20, a reference number):
 * the entry count is the word at the library header's +8, the name index array is at its name table offset, the entry
 * data at the offset stored at +0x18. */
void *x3_sbLibraryEntryGet(SbThread *thread, int libraryEntryIndex) {
    struct SbImageHeader *library;
    char *nameIndexArray;

    library = x3_sb_deref(thread->image->library);
    if (libraryEntryIndex >= library->codeTableOffset) {
        return 0;
    }
    nameIndexArray = (char *)library + library->name_table;
    return (char *)library + ((int *)library)[0x18 / 4] + ((int *)nameIndexArray)[libraryEntryIndex];
}

/* Base of the image's global section (a leaf in main/sb_vm.c). */
unsigned char *x3_sbGlobalSection(struct SbImageHeader *image);

/* Address of global word `globalWordNumber` of the thread's image: the section base plus the offset of the values (the
 * section's first word) plus 4 bytes per word. sbOpSend and sbOpReceive copy a whole message record from there. */
SbMessage *x3_sbGlobalEntryGet(SbThread *thread, int globalWordNumber) {
    unsigned char *globalSection;

    globalSection = x3_sbGlobalSection(thread->image);
    return (SbMessage *)(globalSection + *(int *)globalSection + globalWordNumber * 4);
}

/* Address of entry word entryWordNumber of the global section entry sectionWordNumber (each word is 4 bytes). */
int *x3_sbGlobalSectionWordAddress(SbThread *thread, int sectionWordNumber, int entryWordNumber) {
    unsigned char *globalSectionBase;
    int *indexedGlobalEntry;

    globalSectionBase = x3_sbGlobalSection(thread->image);
    globalSectionBase += *(int *)globalSectionBase;
    indexedGlobalEntry = (int *)(globalSectionBase + sectionWordNumber * 4);
    return (int *)(globalSectionBase + indexedGlobalEntry[entryWordNumber] * 4);
}

/* Empty in this build: sbFatal passes the thread and its pc, as for a debug report. Called for every fatal VM error. */
void x3_sbFatalReport(SbThread *thread, int pc) {}

extern unsigned char x3_gSbStudioBlock[];

void x3_cameraTablesReset(void);

void x3_cameraPendingClear(void);

void x3_cameraWaveSlotsReset(void);

struct XglCamera *x3_xglStudioGetCamera2(int camera_index);

/* The block at gSbStudioBlock; its 64-bit word at +0x10 has bit 0 cleared by sbStudioCameraReset. */
typedef struct SbStudioBlock {
    unsigned char unmodeled_00[0x10];
    long long studioFlags; /* +0x10 */
} SbStudioBlock;

/* The status block at gSbStudioBlock as an lvalue. */
#define SB_STUDIO_BLOCK (*(SbStudioBlock *)x3_gSbStudioBlock)

/* Sets the studio camera's state to 4, resets the camera tables, slots and pending state, and clears bit 0 of the
 * studio flags. */
void x3_sbStudioCameraReset(void) {
    long long studioFlags;

    x3_xglStudioGetCamera2(0)->cameraState = 4;
    x3_cameraTablesReset();
    x3_cameraWaveSlotsReset();
    x3_cameraPendingClear();
    studioFlags = SB_STUDIO_BLOCK.studioFlags & (~1);
    SB_STUDIO_BLOCK.studioFlags = studioFlags;
}

/* Resets the camera tables, slots and pending state when the battle phase byte (x3_gBattleModeActors.nextSyncMode) is 1. */
void x3_sbStudioCameraResetIfFlagged(void) {
    if (x3_gBattleModeActors.nextSyncMode == 1) {
        x3_cameraTablesReset();
        x3_cameraWaveSlotsReset();
        x3_cameraPendingClear();
    }
}

void x3_battleCameraUpdate(void);

/* Returns bit flagBit of the studio flags word. */
static inline int studioFlagBit(unsigned long long studioFlags, int flagBit) {
    return (studioFlags >> flagBit) & 1;
}

/* Studio camera step: flag bit 5 selects the held camera (state 2, travel cleared on entry) or the stepped one. */
void x3_sbStudioCameraStep(void) {
    struct XglCamera *camera;

    camera = x3_xglStudioGetCamera2(0);
    if (!studioFlagBit(SB_STUDIO_BLOCK.studioFlags, 5)) {
        if (camera->cameraState != 2) {
            QuadwordZero(&camera->travel.place_velocity);
            QuadwordZero(&camera->travel.place_delta);
            QuadwordZero(&camera->travel.angle_velocity);
            QuadwordZero(&camera->travel.angle_delta);
            camera->travel.fov_velocity = camera->travel.scale = 0.0f;
        }
        camera->cameraState = 2;
    } else {
        if (studioFlagBit(SB_STUDIO_BLOCK.studioFlags, 6)) {
            camera->cameraState = 4;
        }
        x3_battleCameraUpdate();
        if (studioFlagBit(SB_STUDIO_BLOCK.studioFlags, 6)) {
            camera->cameraState = 2;
        }
    }
}

typedef int s32;

/* The natives below build their command packet in a block of words and pass its address. The block is 16 words, as
 * the senders copy up to 15 words of a packet (slotSendPoolRecord copies a whole send block). The words a native does
 * not write are 0. */
#define SB_PACKET_WORDS 16






void x3_xglRenderGlobalFadeValueSet(s32);



int x3_sbNativeOwnerAdd(const char *name, SbNativeMethod *methods);

extern SbNativeMethod x3_gSbFadeNativeMethods[];

extern SbNativeMethod x3_gSbFilterNativeMethods[];

extern const char x3_gScreenFilterNames[];
extern const char x3_gSbOwnerNameFade[];

/* VM native: word 1 is 2, words 0 and 2 are VM args; sent with cmd 0x1F. */
int x3_vmFadeWipe(SbThread *vm, int *status) {
    s32 packet[SB_PACKET_WORDS] = {0};
    s32 packetFirstWord;
    s32 packetThirdWord;

    packetFirstWord = x3_vmArgGet(vm, 1);
    packet[1] = 2;
    packet[0] = packetFirstWord;
    packetThirdWord = x3_vmArgGet(vm, 2);
    packet[2] = packetThirdWord;
    x3_filterWipeStart(packet);
    return 1;
}

/* VM native: word 1 is 2, word 0 is one VM arg; sent with cmd 0x0A. */
int x3_vmFadeCross(SbThread *vm, int *status) {
    s32 packet[SB_PACKET_WORDS] = {0};
    s32 packetFirstWord;

    packetFirstWord = x3_vmArgGet(vm, 1);
    packet[0] = packetFirstWord;
    packet[1] = 2;
    x3_filterCrossFadeStart(packet);
    return 1;
}

/* VM native: five VM args as packet words 0-4, sent through filterPrevFadeInStart. */
int x3_vmFadeIn(SbThread *vm, int *status) {
    s32 packet[SB_PACKET_WORDS] = {0};
    s32 packetFirstWord;
    s32 packetSecondWord;
    s32 packetThirdWord;
    s32 packetFourthWord;
    s32 packetFifthWord;

    packetFirstWord = x3_vmArgGet(vm, 1);
    packet[0] = packetFirstWord;
    packetSecondWord = x3_vmArgGet(vm, 2);
    packet[1] = packetSecondWord;
    packetThirdWord = x3_vmArgGet(vm, 3);
    packet[2] = packetThirdWord;
    packetFourthWord = x3_vmArgGet(vm, 4);
    packet[3] = packetFourthWord;
    packetFifthWord = x3_vmArgGet(vm, 5);
    packet[4] = packetFifthWord;
    x3_filterPrevFadeInStart(packet);
    return 1;
}

/* Same five-word packet as vmFadeIn, sent through filterPrevFadeOutStart (command 0x27, mode 5). */
int x3_vmFadeOut(SbThread *vm, int *status) {
    s32 packet[SB_PACKET_WORDS] = {0};
    s32 packetFirstWord;
    s32 packetSecondWord;
    s32 packetThirdWord;
    s32 packetFourthWord;
    s32 packetFifthWord;

    packetFirstWord = x3_vmArgGet(vm, 1);
    packet[0] = packetFirstWord;
    packetSecondWord = x3_vmArgGet(vm, 2);
    packet[1] = packetSecondWord;
    packetThirdWord = x3_vmArgGet(vm, 3);
    packet[2] = packetThirdWord;
    packetFourthWord = x3_vmArgGet(vm, 4);
    packet[3] = packetFourthWord;
    packetFifthWord = x3_vmArgGet(vm, 5);
    packet[4] = packetFifthWord;
    x3_filterPrevFadeOutStart(packet);
    return 1;
}

/* VM native: calls slotReleaseFixedSlots and sets the global fade value to 0. */
int x3_vmFadeClear(SbThread *vm, int *status) {
    x3_slotReleaseFixedSlots();
    x3_xglRenderGlobalFadeValueSet(0);
    return 1;
}

/* VM native: five VM args as packet words 0-4, command 0x49 with subId 9. */
int x3_vmFilterMonochrome(SbThread *vm, int *status) {
    s32 packet[SB_PACKET_WORDS] = {0};
    s32 packetFirstWord;
    s32 packetSecondWord;
    s32 packetThirdWord;
    s32 packetFourthWord;
    s32 packetFifthWord;

    packetFirstWord = x3_vmArgGet(vm, 1);
    packet[0] = packetFirstWord;
    packetSecondWord = x3_vmArgGet(vm, 2);
    packet[1] = packetSecondWord;
    packetThirdWord = x3_vmArgGet(vm, 3);
    packet[2] = packetThirdWord;
    packetFourthWord = x3_vmArgGet(vm, 4);
    packet[3] = packetFourthWord;
    packetFifthWord = x3_vmArgGet(vm, 5);
    packet[4] = packetFifthWord;
    x3_slotPoolSendKeep(0x49, 9, packet);
    return 1;
}

XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);

/* PORT: camera->screen.window is widened to frame_width pixels for 3D projection, while the page layer (x3_page.h)
 * works in the original 512 x 448 coordinates and widens its draws through ZR_ANCHOR_FILL. Map the window's horizontal
 * bounds back to [0, 512] when wider than 4:3, leaving 4:3 untouched. */
static void cameraPageWindow(const XglCamera *camera, float out[4]) {
    const int frameWidth = x3_gRenderStateBlock.frame_width;

    out[0] = camera->screen.window.component[0];
    out[1] = camera->screen.window.component[1];
    out[2] = camera->screen.window.component[2];
    out[3] = camera->screen.window.component[3];
    if (frameWidth <= ZR_GAME_WIDTH) {
        return;
    }
    if (out[0] == 0.0f && out[2] == (float)frameWidth) {
        out[0] = 0.0f;
        out[2] = (float)ZR_GAME_WIDTH;
    } else {
        const float scale = zgs_console_div((float)ZR_GAME_WIDTH, (float)frameWidth);

        out[0] *= scale;
        out[2] *= scale;
    }
}

/* VM native (the "Negaposi" method): sends command 0x46 with subId 6, built from the active camera window: word 0 is
   0xffffff, words 1-2 the window centre, words 3-4 its size, then three VM args. */
int x3_vmFilterNegaposi(SbThread *vm, int *status) {
    s32 packet[SB_PACKET_WORDS] = {0};
    XglCamera *camera;
    float win[4];
    s32 left;
    s32 top;
    s32 width;
    s32 height;
    s32 packetFirstWord;
    s32 packetSecondWord;
    s32 packetThirdWord;

    camera = x3_xglStudioSelectGetActiveCamera(0);
    cameraPageWindow(camera, win);
    left = (s32)win[0];
    top = (s32)win[1];
    width = (s32)win[2] - left;
    height = (s32)win[3] - top;
    packet[0] = 0xffffff;
    packet[1] = left + (width >> 1);
    packet[2] = top + (height >> 1);
    packet[3] = width;
    packet[4] = height;
    packetFirstWord = x3_vmArgGet(vm, 1);
    packet[5] = packetFirstWord;
    packetSecondWord = x3_vmArgGet(vm, 2);
    packet[6] = packetSecondWord;
    packetThirdWord = x3_vmArgGet(vm, 3);
    packet[7] = packetThirdWord;
    x3_slotPoolSendKeep(0x46, 6, packet);
    return 1;
}

/* VM native: five VM args as packet words 0-4, command 0x5D with subId 0x1D. */
int x3_vmFilterCorrect(SbThread *vm, int *status) {
    s32 packet[SB_PACKET_WORDS] = {0};
    s32 packetFirstWord;
    s32 packetSecondWord;
    s32 packetThirdWord;
    s32 packetFourthWord;
    s32 packetFifthWord;

    packetFirstWord = x3_vmArgGet(vm, 1);
    packet[0] = packetFirstWord;
    packetSecondWord = x3_vmArgGet(vm, 2);
    packet[1] = packetSecondWord;
    packetThirdWord = x3_vmArgGet(vm, 3);
    packet[2] = packetThirdWord;
    packetFourthWord = x3_vmArgGet(vm, 4);
    packet[3] = packetFourthWord;
    packetFifthWord = x3_vmArgGet(vm, 5);
    packet[4] = packetFifthWord;
    x3_slotPoolSendKeep(0x5D, 0x1D, packet);
    return 1;
}

/* VM native: six VM args as packet words 0-5, words 6-8 zeroed, command 0x60 with subId 0x20. */
int x3_vmFilterGradation(SbThread *vm, int *status) {
    s32 packet[SB_PACKET_WORDS] = {0};
    s32 packetFirstWord;
    s32 packetSecondWord;
    s32 packetThirdWord;
    s32 packetFourthWord;
    s32 packetFifthWord;
    s32 packetSixthWord;

    packetFirstWord = x3_vmArgGet(vm, 1);
    packet[0] = packetFirstWord;
    packetSecondWord = x3_vmArgGet(vm, 2);
    packet[1] = packetSecondWord;
    packetThirdWord = x3_vmArgGet(vm, 3);
    packet[2] = packetThirdWord;
    packetFourthWord = x3_vmArgGet(vm, 4);
    packet[3] = packetFourthWord;
    packetFifthWord = x3_vmArgGet(vm, 5);
    packet[4] = packetFifthWord;
    packetSixthWord = x3_vmArgGet(vm, 6);
    packet[5] = packetSixthWord;
    packet[6] = 0;
    packet[7] = 0;
    packet[8] = 0;
    x3_slotPoolSendKeep(0x60, 0x20, packet);
    return 1;
}

/* VM native (the "GradFrame" method): command 0x60 with subId 0x20, nine VM args as words 0-8; words 4-6 also get +8,
   +half the active camera window's width and +half its height. */
int x3_vmFilterGradFrame(SbThread *vm, int *status) {
    s32 packet[SB_PACKET_WORDS] = {0};
    XglCamera *camera;
    float win[4];
    s32 left;
    s32 top;
    s32 right;
    s32 bottom;
    s32 width;
    s32 height;
    s32 packetFirstWord;
    s32 packetSecondWord;
    s32 packetThirdWord;
    s32 packetFourthWord;
    s32 packetFifthWord;
    s32 packetSixthWord;
    s32 packetSeventhWord;
    s32 packetEighthWord;
    s32 packetNinthWord;

    camera = x3_xglStudioSelectGetActiveCamera(0);
    cameraPageWindow(camera, win);
    left = (s32)win[0];
    top = (s32)win[1];
    right = (s32)win[2];
    bottom = (s32)win[3];
    packetFirstWord = x3_vmArgGet(vm, 1);
    packet[0] = packetFirstWord;
    packetSecondWord = x3_vmArgGet(vm, 2);
    packet[1] = packetSecondWord;
    packetThirdWord = x3_vmArgGet(vm, 3);
    packet[2] = packetThirdWord;
    packetFourthWord = x3_vmArgGet(vm, 4);
    packet[3] = packetFourthWord;
    packetFifthWord = x3_vmArgGet(vm, 5);
    width = right - left;
    packet[4] = packetFifthWord + 8;
    packetSixthWord = x3_vmArgGet(vm, 6);
    height = bottom - top;
    packet[5] = packetSixthWord + width / 2;
    packetSeventhWord = x3_vmArgGet(vm, 7);
    packet[6] = packetSeventhWord + height / 2;
    packetEighthWord = x3_vmArgGet(vm, 8);
    packet[7] = packetEighthWord;
    packetNinthWord = x3_vmArgGet(vm, 9);
    packet[8] = packetNinthWord;
    x3_slotPoolSendKeep(0x60, 0x20, packet);
    return 1;
}

/* VM native: four VM args as packet words 0-3, command 0x64 with subId 0x24. */
int x3_vmFilterFog(SbThread *vm, int *status) {
    s32 packet[SB_PACKET_WORDS] = {0};
    s32 packetFirstWord;
    s32 packetSecondWord;
    s32 packetThirdWord;
    s32 packetFourthWord;

    packetFirstWord = x3_vmArgGet(vm, 1);
    packet[0] = packetFirstWord;
    packetSecondWord = x3_vmArgGet(vm, 2);
    packet[1] = packetSecondWord;
    packetThirdWord = x3_vmArgGet(vm, 3);
    packet[2] = packetThirdWord;
    packetFourthWord = x3_vmArgGet(vm, 4);
    packet[3] = packetFourthWord;
    x3_slotPoolSendKeep(0x64, 0x24, packet);
    return 1;
}

/* VM native: calls slotReleasePoolHooks, which releases the 8-record slot pool, and returns 1. */
int x3_vmFilterClear(SbThread *vm, int *status) {
    x3_slotReleasePoolHooks();
    return 1;
}

/* Registers the native owners fade and filter (the full-screen effects) with sbNativeOwnerAdd. */
void x3_sbNativeOwnersRegister(void) {
    x3_sbNativeOwnerAdd(x3_gSbOwnerNameFade, x3_gSbFadeNativeMethods);
    x3_sbNativeOwnerAdd(x3_gScreenFilterNames, x3_gSbFilterNativeMethods);
}

const char x3_gSbMethodNameClear[8] = "Clear";
const char x3_gSbMethodNameCross[8] = "Cross";
const char x3_gSbMethodNameWipe[8] = "Wipe";
const char x3_gSbMethodNameGradFrame[16] = "GradFrame";
const char x3_gSbMethodNameGradation[16] = "Gradation";
const char x3_gSbMethodNameCorrect[8] = "Correct";
const char x3_gSbMethodNameNegaposi[16] = "Negaposi";
const char x3_gSbMethodNameMonochrome[16] = "Monochrome";
const char x3_gSbOwnerNameFade[8] = "fade";

SbNativeMethod x3_gSbFadeNativeMethods[] = {
    {x3_gSbMethodNameWipe, x3_vmFadeWipe, 2},
    {x3_gSbMethodNameCross, x3_vmFadeCross, 1},
    {"In", x3_vmFadeIn, 4},
    {"Out", x3_vmFadeOut, 4},
    {x3_gSbMethodNameClear, x3_vmFadeClear, 0},
    {0, 0, 0},
};

SbNativeMethod x3_gSbFilterNativeMethods[] = {
    {x3_gSbMethodNameMonochrome, x3_vmFilterMonochrome, 5},
    {x3_gSbMethodNameNegaposi, x3_vmFilterNegaposi, 3},
    {x3_gSbMethodNameCorrect, x3_vmFilterCorrect, 4},
    {x3_gSbMethodNameGradation, x3_vmFilterGradation, 6},
    {x3_gSbMethodNameGradFrame, x3_vmFilterGradFrame, 9},
    {"Fog", x3_vmFilterFog, 4},
    {x3_gSbMethodNameClear, x3_vmFilterClear, 0},
    {0, 0, 0},
};

/* 800 bytes of 16-byte name cells: the first holds the owner name "filter", the names of the screen filter effects
   (BLUR at +0x50, MOSAIC, NEGAPOSI, ...) follow. */
const char x3_gScreenFilterNames[800] = "filter\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "BLUR\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "MOSAIC\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "NEGAPOSI\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "MONOTONE\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "CROSS FADE\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "SWELL2\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "WAVY BLUR\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "TORUS\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "DIR BLUR\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "RIPPLE\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "RIPPLE2\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "DISTORT\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "SWELL\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "DOF\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "NOISE\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "NOISE2\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "SPECULER\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "SHIMMER\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "REFRACT\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "CORRECT\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "SOFTFOCUS\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "WIPE\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "GRADATION\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "SCR BLUR\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "COLOR\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "GLOBAL FADE\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "PLANE\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "DOF2\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "WAVY BLUR2\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "PREV FADE\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "POST FADE\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "CUT IN\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "TEST\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "TEST2\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "TEST3\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "TEST4\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "TEST5\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "TEST6\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "\x00"
                                     "TEST7";

f32 x3_gXglPacketBudgetMargin = 0.0f;
