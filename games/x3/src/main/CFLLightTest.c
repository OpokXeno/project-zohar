#include "common.h"
#include "main/xgl_pad.h"
#include "main/xgl_2.h"

typedef unsigned char u8;

typedef int s32;

typedef struct CflLightTestCycle {
    u8 unmodeled_00[0x8];
    unsigned int frameCount; /* +0x08 */
} CflLightTestCycle;

/* One playback object (actor) of a CF LIGHT test slot; the fields are the ones any of the slot functions reads. */
typedef struct CflLightTestPlayback {
    u8 unk_00[0x20];
    float posX; /* +0x20 */
    float posY; /* +0x24 */
    float posZ; /* +0x28 */
    u8 unk_2C[0x28];
    float offsetX; /* +0x54 */
    u8 unk_58[0x38];
    unsigned int stateFlags; /* +0x90: bit 0x1000 is set on slot 1 */
    u8 unk_94[0x45C];
    float frameTime; /* +0x4F0: current frame, converted to int for the FRAME n line */
    u8 unk_4F4[0x20];
    CflLightTestCycle *cycle; /* +0x514 */
} CflLightTestPlayback;

typedef struct CflLightTestMenuItem {
    const char *label;
    void (*onTriangle)(void); /* +0x04: pad button 0x10 */
    void (*onCircle)(void);   /* +0x08: pad button 0x20 */
    void (*onCross)(void);    /* +0x0C: pad button 0x40 */
    void (*onSquare)(void);   /* +0x10: pad button 0x80 */
    void (*update)(void);
    void (*draw)(s32 x, s32 y);
} CflLightTestMenuItem;

void x3_cflLightTestMapLoad(void);
void x3_cflLightTestActorLoad(void);
void x3_cflLightTestMotionLoad(void);
void x3_cflLightTestSlotPlay(void);
void x3_cflLightTestSlotStep(void);
void x3_cflLightTestSlotPlaySwapId(void);
void x3_cflLightTestSlotAdvanceFrame(void);
void x3_cflLightTestSlotDrawInfo(s32 x, s32 y);
void x3_cflLightTestSlotDrawName(s32 x, s32 y);

/* The four rows of the CF LIGHT test menu (Map, Actor, Motion, Start blend). */
CflLightTestMenuItem x3_gCflLightTestMenuItems[4] = {
    /* JP: マップ
     * EN: Map */
    {"\245\336\245\303\245\327", 0, x3_cflLightTestMapLoad, 0, 0, 0, 0},
    /* JP: アクター
     * EN: Actor */
    {"\245\242\245\257\245\277\241\274", 0, x3_cflLightTestActorLoad, 0, 0, x3_cflLightTestSlotStep,
     x3_cflLightTestSlotDrawName},
    /* JP: モーション
     * EN: Motion */
    {"\245\342\241\274\245\267\245\347\245\363", 0, x3_cflLightTestMotionLoad, 0, 0, 0, 0},
    /* JP: ブレンド開始
     * EN: Start blend */
    {"\245\326\245\354\245\363\245\311\263\253\273\317", 0, x3_cflLightTestSlotPlay, 0, x3_cflLightTestSlotPlaySwapId,
     x3_cflLightTestSlotAdvanceFrame, x3_cflLightTestSlotDrawInfo},
};

s32 x3_gCflLightTestSlotIndex = 0;
CflLightTestPlayback *x3_gCflLightTestFixedSlot = 0;
s32 x3_gCflLightTestMenuOpen = 0;
s32 x3_gCflLightTestMenuRow = 0;
const char *x3_gCflLightTestHostPrefix = "host0:/home/xeno/work/";
s32 x3_gCflLightTestMessageFrames = 0;
char x3_gCflLightTestFilePath[256] = {0};

/* One view of the CFL light test object: the flags word and the four file blocks. */
typedef struct CflLightTestView {
    u8 unk_000[0x90];
    s32 unmodeled_090;
    u8 unk_094[0x504 - 0x94];
    s32 pxyFile;
    s32 txyFile;
    s32 xhrFile;
    u8 unk_510[4];
    s32 xapFile;
} CflLightTestView;

extern char x3_cflLightTestMessageBuffer[];


/* Shows a caption message for 60 frames (0x3C) and copies the text into the message buffer. */
void x3_cflLightTestSetMessage(const char *text) {
    x3_gCflLightTestMessageFrames = 0x3C;
    strcpy(x3_cflLightTestMessageBuffer, text);
}

void x3_xglFontPrintDirect(const char *text);

void x3_xglFontPrint(int x, int y, unsigned int color, const char *text);

/* Counts the message down one frame and draws the caption and the message while frames remain. */
void x3_cflLightTestDrawMessage(void) {
    s32 remaining;

    remaining = x3_gCflLightTestMessageFrames - 1;
    if (remaining < 0) {
        x3_gCflLightTestMessageFrames = 0;
        return;
    }
    x3_gCflLightTestMessageFrames = remaining;
    if (!(remaining > 0)) {
        return;
    }
    x3_xglFontPrint(0xA, 0x190, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col1060f0;");
    x3_xglFontPrintDirect(x3_cflLightTestMessageBuffer);
}

s32 x3_RgHeapAllocById(s32, s32, const char *, s32);

void x3_assertFailed(const char *message, const char *file, int line);

s32 x3_xglDebFileRead(char *fileName, s32 destination);

s32 x3_xglDebFileSize(s32);

/* Loads fileName into a heap block of its size plus 0x10 bytes; returns the block, or 0 for an empty file. */
s32 x3_cflLightTestLoadFile(s32 heapId, char *fileName) {
    s32 fileSize;
    s32 loadedFileAddr;

    loadedFileAddr = 0;
    fileSize = x3_xglDebFileSize(fileName);
    if (fileSize > 0) {
        loadedFileAddr = x3_RgHeapAllocById(heapId, fileSize + 0x10, "CFLLightTest.euc.c", 0x86);
        if (loadedFileAddr == 0) {
            x3_assertFailed("pData", "CFLLightTest.euc.c", 0x87);
        }
        x3_xglDebFileRead(fileName, loadedFileAddr);
    }
    return loadedFileAddr;
}

void x3_RgHeapFree(s32 address, void *name, s32 line);

/* Frees the four file blocks of a view and clears their fields. */
void x3_cflLightTestFreeBuffers(CflLightTestView *viewer) {
    s32 pxyFile;
    s32 txyFile;
    s32 xhrFile;
    s32 xapFile;

    if (viewer != 0) {
        pxyFile = viewer->pxyFile;
        if (pxyFile != 0) {
            x3_RgHeapFree(pxyFile, "CFLLightTest.euc.c", 0x98);
            viewer->pxyFile = 0;
        }
        txyFile = viewer->txyFile;
        if (txyFile != 0) {
            x3_RgHeapFree(txyFile, "CFLLightTest.euc.c", 0x9C);
            viewer->txyFile = 0;
        }
        xhrFile = viewer->xhrFile;
        if (xhrFile != 0) {
            x3_RgHeapFree(xhrFile, "CFLLightTest.euc.c", 0xA0);
            viewer->xhrFile = 0;
        }
        xapFile = viewer->xapFile;
        if (xapFile != 0) {
            x3_RgHeapFree(xapFile, "CFLLightTest.euc.c", 0xA4);
            viewer->xapFile = 0;
        }
    }
}

char *stringFindSubstring(char *fileName, const char *extension);

CflLightTestView *x3_XenoActorAlloc(void);

void x3_XenoActorRelease(CflLightTestView *viewer);

void x3_XenoActorRebuildBuffers(CflLightTestView *viewer);

/* Loads the .pxy and .txy files of fileName into a new view in viewerSlot; a failed load releases the view. */
void x3_cflLightTestViewLoadPxyTxy(CflLightTestView **viewerSlot, char *fileName) {
    char *extension;

    extension = stringFindSubstring(fileName, ".pxy");
    if (extension == 0) {
        /* JP: PXYを選択してください
         * EN: Please select a PXY file. */
        x3_cflLightTestSetMessage("PXY\244\362\301\252\302\362\244\267\244\306\244\257\244\300\244\265\244\244");
        return;
    }
    if (*viewerSlot != 0) {
        x3_cflLightTestFreeBuffers(*viewerSlot);
        x3_XenoActorRelease(*viewerSlot);
        *viewerSlot = 0;
    }
    *viewerSlot = x3_XenoActorAlloc();
    extension[1] = 'p';
    extension[2] = 'x';
    extension[3] = 'y';
    (*viewerSlot)->pxyFile = x3_cflLightTestLoadFile(1, fileName);
    if ((*viewerSlot)->pxyFile == 0) {
        /* JP: PXYがありません
         * EN: No PXY file. */
        x3_cflLightTestSetMessage("PXY\244\254\244\242\244\352\244\336\244\273\244\363");
        x3_cflLightTestFreeBuffers(*viewerSlot);
        x3_XenoActorRelease(*viewerSlot);
        *viewerSlot = 0;
        return;
    }
    extension[1] = 't';
    extension[2] = 'x';
    extension[3] = 'y';
    (*viewerSlot)->txyFile = x3_cflLightTestLoadFile(1, fileName);
    if ((*viewerSlot)->txyFile == 0) {
        /* JP: TEXがありません
         * EN: No TEX file. */
        x3_cflLightTestSetMessage("TEX\244\254\244\242\244\352\244\336\244\273\244\363");
        x3_cflLightTestFreeBuffers(*viewerSlot);
        x3_XenoActorRelease(*viewerSlot);
        *viewerSlot = 0;
        return;
    }
    x3_XenoActorRebuildBuffers(*viewerSlot);
}

/* Loads all four files of fileName (.pxy, .txy, .xhr, .xap) into a new view; baseName receives the file's base name. */
void x3_cflLightTestViewLoadAll(CflLightTestView **viewerSlot, char *fileName, char *baseName) {
    char *extension;

    extension = stringFindSubstring(fileName, ".pxy");
    if (extension == 0) {
        /* JP: PXYを選択してください
         * EN: Please select a PXY file. */
        x3_cflLightTestSetMessage("PXY\244\362\301\252\302\362\244\267\244\306\244\257\244\300\244\265\244\244");
        return;
    }
    __builtin_strcpy(baseName, "");
    if (*viewerSlot != 0) {
        x3_cflLightTestFreeBuffers(*viewerSlot);
        x3_XenoActorRelease(*viewerSlot);
        *viewerSlot = 0;
    }
    *viewerSlot = x3_XenoActorAlloc();
    (*viewerSlot)->unmodeled_090 |= 0x08000000;
    extension[1] = 'p';
    extension[2] = 'x';
    extension[3] = 'y';
    (*viewerSlot)->pxyFile = x3_cflLightTestLoadFile(1, fileName);
    if ((*viewerSlot)->pxyFile == 0) {
        /* JP: PXYがありません
         * EN: No PXY file. */
        x3_cflLightTestSetMessage("PXY\244\254\244\242\244\352\244\336\244\273\244\363");
        x3_cflLightTestFreeBuffers(*viewerSlot);
        x3_XenoActorRelease(*viewerSlot);
        *viewerSlot = 0;
    } else {
        extension[1] = 't';
        extension[2] = 'x';
        extension[3] = 'y';
        (*viewerSlot)->txyFile = x3_cflLightTestLoadFile(1, fileName);
        if ((*viewerSlot)->txyFile == 0) {
            /* JP: TEXがありません
             * EN: No TEX file. */
            x3_cflLightTestSetMessage("TEX\244\254\244\242\244\352\244\336\244\273\244\363");
            x3_cflLightTestFreeBuffers(*viewerSlot);
            x3_XenoActorRelease(*viewerSlot);
            *viewerSlot = 0;
        } else {
            extension[1] = 'x';
            extension[2] = 'h';
            extension[3] = 'r';
            (*viewerSlot)->xhrFile = x3_cflLightTestLoadFile(1, fileName);
            if ((*viewerSlot)->xhrFile == 0) {
                /* JP: XHRがありません
                 * EN: No XHR file. */
                x3_cflLightTestSetMessage("XHR\244\254\244\242\244\352\244\336\244\273\244\363");
                x3_cflLightTestFreeBuffers(*viewerSlot);
                x3_XenoActorRelease(*viewerSlot);
                *viewerSlot = 0;
            } else {
                extension[1] = 'x';
                extension[2] = 'a';
                extension[3] = 'p';
                (*viewerSlot)->xapFile = x3_cflLightTestLoadFile(2, fileName);
                extension[0] = 0;
                do {
                    extension--;
                } while (*extension != '/');
                strcpy(baseName, extension + 1);
                x3_XenoActorRebuildBuffers(*viewerSlot);
                return;
            }
        }
    }
}


void x3_XenoActorSetMode(void *actor, s32 mode);

/* Reloads the .xap block of an existing view; without the .xap extension it shows a message instead. */
void x3_cflLightTestViewReloadXap(CflLightTestView **viewerSlot, char *fileName) {
    char messageText[64];
    char *extension;
    CflLightTestView *viewer;

    extension = stringFindSubstring(fileName, ".xap");
    if (extension == 0) {
        /* JP: .xapではありません
         * EN: Not a .xap file. */
        sprintf(messageText, ".xap\244\307\244\317\244\242\244\352\244\336\244\273\244\363");
        x3_cflLightTestSetMessage(messageText);
        return;
    }
    viewer = *viewerSlot;
    if (viewer == 0) {
        /* JP: モデルを読み込んでください
         * EN: Please load a model. */
        x3_cflLightTestSetMessage(
            "\245\342\245\307\245\353\244\362\306\311\244\337\271\376\244\363\244\307\244\257\244\300\244\265\244\244");
        return;
    }
    if (viewer->xapFile != 0) {
        x3_RgHeapFree(viewer->xapFile, "CFLLightTest.euc.c", 0x13B);
        (*viewerSlot)->xapFile = 0;
    }
    extension[1] = 'x';
    extension[2] = 'a';
    extension[3] = 'p';
    (*viewerSlot)->xapFile = x3_cflLightTestLoadFile(2, fileName);
    x3_XenoActorRebuildBuffers(*viewerSlot);
    x3_XenoActorSetMode(*viewerSlot, 0);
}

char x3_cflLightTestMessageBuffer[64] = {0};

typedef short s16;

/* Host file request block at gCflLightTestRequestBlock (a tool on the development PC would answer it; none exists
 * here): text window at 0x10, requested file name at 0x11C. */
typedef struct CflLightTestRequestState {
    s32 unk_00;
    s32 textX;
    s32 textY;
    s32 fileRequestPending; /* 0x0C: set to 1 while a file request is pending */
    char message[0x100];    /* 0x10 */
    s32 unk_110;
    s32 unk_114;
    void *printFunction;  /* 0x118: xglFontDebugPrintf */
    char fileName[0x102]; /* 0x11C */
    s16 unk_21E;
    s16 unk_220;
} CflLightTestRequestState;

#define gCflLightTestRequest x3_gCflLightTestRequestBlock

/* The file name block is the fileName field of the request block (0x11C in). */

#define offsetof(type, field) ((s32) & ((type *)0)->field)

#define CONTAINER_OF(member, type, field) ((type *)((void *)(member) - offsetof(type, field)))

typedef struct CflLightTestFileNameBlock {
    char fileName[0x102];
} CflLightTestFileNameBlock;

#define gCflLightTestFileName (*(CflLightTestFileNameBlock *)gCflLightTestRequestFileName)

extern CflLightTestRequestState x3_gCflLightTestRequestBlock;

extern unsigned char x3_xglFontDebugPrintf[];

/* Resets the host file request block: text window position, the message text and an empty requested file name. */
void x3_cflLightTestRequestWindowInit(const char *text) {
    gCflLightTestRequest.textX = 0x14;
    gCflLightTestRequest.textY = 0x14;
    gCflLightTestRequest.unk_00 = 8;
    gCflLightTestRequest.fileRequestPending = 0;
    strcpy(gCflLightTestRequest.message, text);
    gCflLightTestRequest.printFunction = x3_xglFontDebugPrintf;
    gCflLightTestRequest.unk_110 = 0x027B0000;
    gCflLightTestRequest.unk_114 = 0x100000;
    gCflLightTestRequest.fileName[0] = 0;
}

extern unsigned char gCflLightTestRequestFileName[];

s32 x3_xglRenderIoBegin();

s32 x3_xglRenderIoEnd();

s32 x3_xglSleep();

/* Stores the requested file name, marks the request pending and waits for two IO cycles; returns -1 in every case,
 * so the callers (which continue only on 1) never open a file. */
s32 x3_cflLightTestFileRequest(const char *fileName) {
    CflLightTestRequestState *fileRequest;

    strcpy(gCflLightTestFileName.fileName, fileName);
    fileRequest = CONTAINER_OF(&gCflLightTestFileName, CflLightTestRequestState, fileName);
    fileRequest->unk_220 = fileRequest->unk_21E = 0;
    fileRequest->fileRequestPending = 1;
    x3_xglRenderIoBegin();
    x3_xglSleep();
    x3_xglRenderIoEnd();
    x3_xglSleep();
    return -1;
}

/* One of the eight CF LIGHT test slots: the loaded file name, the actor and its two motion numbers. */
typedef struct CflLightTestSlotEntry {
    char fileName[0x20];         /* +0x00 */
    CflLightTestPlayback *actor; /* +0x20 */
    s32 id;                      /* +0x24: third sprintf argument */
    s32 playMode;                /* +0x28 */
} CflLightTestSlotEntry;

typedef struct CflLightTestSlotTable {
    CflLightTestSlotEntry slots[8];
} CflLightTestSlotTable;

extern CflLightTestSlotTable x3_gCflLightSlotTable;

void x3_XenoActorSetBlendFrames(void *actor, float value);

void x3_XenoActorRequestLocalBlend(void *actor);

/* Starts the current slot actor on channel 12 with its play mode and copies the play mode into its id. */
void x3_cflLightTestSlotPlay(void) {
    CflLightTestPlayback *actor = x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].actor;

    if (actor != 0) {
        x3_XenoActorSetBlendFrames(actor, 12.0f);
        x3_XenoActorRequestLocalBlend(actor);
        x3_XenoActorSetMode(actor, x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].playMode);
        x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].id = x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].playMode;
    }
}

/* Starts the current slot actor on channel 12, then swaps its id and playMode fields. */
void x3_cflLightTestSlotPlaySwapId(void) {
    CflLightTestPlayback *actor = x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].actor;

    if (actor != 0) {
        x3_XenoActorSetBlendFrames(actor, 12.0f);
        x3_XenoActorRequestLocalBlend(actor);
        x3_XenoActorSetMode(actor, x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].playMode);
        {
            s32 id = x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].id;

            x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].id =
                x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].playMode;
            x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].playMode = id;
        }
    }
}

/* One slot as the slot functions see it; the entries are 0x2C bytes each. */
typedef struct CflLightTestSlotView {
    CflLightTestPlayback *playback; /* +0x00 */
    char *messageText;              /* +0x04: third sprintf argument */
    s32 frameIndex;                 /* +0x08 */
    char nextFileName[0x20];        /* +0x0C: file name of the following slot */
} CflLightTestSlotView;

extern unsigned short gPad0RepeatedButtons[];

extern unsigned char gCflLightTestSlotViews[];

/* Steps the current slot frame index with pad 0 repeated bits 0x2000 (RIGHT: forward) or 0x8000 (LEFT: back) and wraps
 * it at the cycle frame count. */
void x3_cflLightTestSlotAdvanceFrame(void) {
    s32 playingSlot = x3_gCflLightTestSlotIndex;
    CflLightTestSlotView *slotView =
        CONTAINER_OF((s32 *)gCflLightTestSlotViews + playingSlot * 11, CflLightTestSlotView, frameIndex);
    s32 *slotFrameIndex = (s32 *)gCflLightTestSlotViews + playingSlot * 11;
    CflLightTestCycle *cycle;

    if (slotView->playback == 0) {
        return;
    }
    cycle = slotView->playback->cycle;
    if (cycle == 0) {
        return;
    }
    if (gPad0RepeatedButtons[0] & 0x2000) {
        *slotFrameIndex = *slotFrameIndex + 1;
        if (*slotFrameIndex < cycle->frameCount) {
            return;
        }
        *slotFrameIndex = 0;
    } else if (gPad0RepeatedButtons[0] & 0x8000) {
        *slotFrameIndex = *slotFrameIndex - 1;
        if (*slotFrameIndex >= 0) {
            return;
        }
        *slotFrameIndex = cycle->frameCount - 1;
    }
}

/* Draws the info line (ID, next play mode, last frame) of the current slot when its actor has a cycle. */
void x3_cflLightTestSlotDrawInfo(s32 x, s32 y) {
    char infoText[0x40];

    if (x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].actor != 0 &&
        x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].actor->cycle != 0) {
        sprintf(infoText, "ID %3d -> NEXT %3d / %3d", x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].id,
                x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].playMode,
                x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].actor->cycle->frameCount - 1);
        x3_xglFontPrint(x + 0x82, y, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;");
        x3_xglFontPrintDirect(infoText);
    }
}

void x3_cflLightTestRequestWindowInit(const char *text);

s32 x3_cflLightTestFileRequest(const char *fileName);




extern CflLightTestSlotView gCflLightTestSlotEntries[];

/* Actor row: asks the host tool for a file name, loads the four files of the actor into the current slot and sets
 * bit 0x1000 of the actor state of slot 1. */
void x3_cflLightTestActorLoad(void) {
    u8 hostFilePath[0x100];

    memset(hostFilePath, 0, 0x100);
    x3_cflLightTestRequestWindowInit(x3_gCflLightTestHostPrefix);
    if (x3_cflLightTestFileRequest(x3_gCflLightTestFilePath) == 1) {
        if (strcmp(gCflLightTestRequestFileName, "")) {
            char *scanStart = x3_gCflLightTestFilePath - 1;
            char *baseNameStart;

            sprintf(hostFilePath, "%s%s", x3_gCflLightTestHostPrefix, gCflLightTestRequestFileName);
            strcpy(x3_gCflLightTestFilePath, gCflLightTestRequestFileName);
            baseNameStart = scanStart + strlen(x3_gCflLightTestFilePath);
            while (baseNameStart != x3_gCflLightTestFilePath) {
                if (*baseNameStart == '/') {
                    baseNameStart++;
                    break;
                }
                baseNameStart--;
            }
            *baseNameStart = 0;
            x3_cflLightTestViewLoadAll(&gCflLightTestSlotEntries[x3_gCflLightTestSlotIndex], hostFilePath,
                                    gCflLightTestSlotEntries[x3_gCflLightTestSlotIndex - 1].nextFileName);
            if (x3_gCflLightTestSlotIndex == 1) {
                gCflLightTestSlotEntries[1].playback->stateFlags |= 0x1000;
            }
        }
    }
}

/* Map row: asks the host tool for a file name and loads the model and texture into the fixed slot through
 * cflLightTestViewLoadPxyTxy. */
void x3_cflLightTestMapLoad(void) {
    u8 hostFilePath[0x100];

    memset(hostFilePath, 0, 0x100);
    x3_cflLightTestRequestWindowInit(x3_gCflLightTestHostPrefix);
    if ((x3_cflLightTestFileRequest(x3_gCflLightTestFilePath) == 1) && (strcmp(gCflLightTestRequestFileName, "") != 0)) {
        sprintf(hostFilePath, "%s%s", x3_gCflLightTestHostPrefix, gCflLightTestRequestFileName);
        x3_cflLightTestViewLoadPxyTxy(&x3_gCflLightTestFixedSlot, hostFilePath);
    }
}

/* Motion row: asks the host tool for a file name and loads it as the .xap motion of the current slot through
 * cflLightTestViewReloadXap. */
void x3_cflLightTestMotionLoad(void) {
    u8 hostFilePath[0x100];

    memset(hostFilePath, 0, 0x100);
    x3_cflLightTestRequestWindowInit(x3_gCflLightTestHostPrefix);
    if ((x3_cflLightTestFileRequest(x3_gCflLightTestFilePath) == 1) && (strcmp(gCflLightTestRequestFileName, "") != 0)) {
        sprintf(hostFilePath, "%s%s", x3_gCflLightTestHostPrefix, gCflLightTestRequestFileName);
        x3_cflLightTestViewReloadXap(&x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].actor, hostFilePath);
    }
}

/* Moves the current slot with pad 0 repeated bits 0x2000 (RIGHT: next) or 0x8000 (LEFT: previous); wraps at 8 slots. */
void x3_cflLightTestSlotStep(void) {
    s32 nextSlot;

    if (gPad0RepeatedButtons[0] & 0x2000) {
        nextSlot = x3_gCflLightTestSlotIndex + 1;
        x3_gCflLightTestSlotIndex = nextSlot;
        if (nextSlot >= 8) {
            x3_gCflLightTestSlotIndex = 0;
        }
    } else if (gPad0RepeatedButtons[0] & 0x8000) {
        nextSlot = x3_gCflLightTestSlotIndex - 1;
        if (nextSlot < 0) {
            x3_gCflLightTestSlotIndex = 7;
        } else {
            x3_gCflLightTestSlotIndex = nextSlot;
        }
    }
}

/* Draws the current slot text lines: its file name (or Empty) and, when the actor exists, FRAME n from its frame time.
 */
void x3_cflLightTestSlotDrawName(s32 x, s32 y) {
    char infoText[0x40];
    CflLightTestPlayback *actor = x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].actor;

    if (strcmp(x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].fileName, "")) {
        sprintf(infoText, "ID %3d Name %s", x3_gCflLightTestSlotIndex,
                x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].fileName);
    } else {
        sprintf(infoText, "ID %3d Empty", x3_gCflLightTestSlotIndex);
    }
    x3_xglFontPrint(x + 130, y, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;");
    x3_xglFontPrintDirect(infoText);
    if (actor != 0) {
        x3_xglFontPrint(330, 380, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;");
        sprintf(infoText, "FRAME %4d\n", (s32)actor->frameTime);
        x3_xglFontPrintDirect(infoText);
    }
}

extern PadRecord x3_PadData;

void x3_xglCurSetRotateY(float angle);

void x3_xglCurApplyVector(Vector4 *destination, const Vector4 *source);

/* Moves the current slot actor: the right stick changes offsetX, the left stick (rotated by the camera yaw) changes
 * posX and posZ, and held bits 4 and 1 raise and lower posY. */
void x3_cflLightTestActorPadMove(void) {
    Vector4 rightStick;
    Vector4 leftStick;
    float speed = 5.0f;
    CflLightTestPlayback *actor = x3_gCflLightSlotTable.slots[x3_gCflLightTestSlotIndex].actor;

    if (actor != 0) {
        rightStick.x = x3_PadData.rightX;
        rightStick.y = 0.0f;
        rightStick.z = x3_PadData.rightY;
        rightStick.w = 1.0f;
        leftStick.x = x3_PadData.leftX;
        leftStick.y = 0.0f;
        leftStick.z = x3_PadData.leftY;
        leftStick.w = 1.0f;
        x3_xglCurSetRotateY(x3_xglStudioGetCamera2(0)->travel.rotation.y);
        x3_xglCurApplyVector(&leftStick, &leftStick);
        actor->offsetX += rightStick.x * 0.0003f * speed;
        actor->posX += leftStick.x * 0.0002f * speed;
        actor->posZ += leftStick.z * 0.0002f * speed;
        if (x3_PadData.held & 4) {
            actor->posY += 0.002f * speed;
        }
        if (x3_PadData.held & 1) {
            actor->posY -= 0.002f * speed;
        }
    }
}

extern u8 x3_gCflLightTestPartFlags[];

void *x3_InstanceOfRgHeapById(s32 id);

void x3_InitRgHeap(void *heap, unsigned int address, unsigned int size);

void x3_XenoActorReleaseAll(void);

void x3_XenoActorPoolInitDefault(void);

void x3_xglStudioReset(void);

void x3_setCurrentStudio(s32 studio);

void x3_xglStudioMainCameraInit(void);

void x3_xglCameraSetPadPort(struct XglCamera *camera, s32 port);

void x3_gifStateSetTimings(s32 a, s32 b, s32 c);

void x3_sdvStoreValue(s32 value);

void x3_studioCameraAt(struct XglCamera **camera, s32 index);

void x3_pxySetFieldMode(s32 enabled);

void x3_pxyEnableFlag8(void);

void x3_XenoActorSetHoldFlag(void);

void x3_XenoActorClearHoldFlag(void);

void x3_XenoActorSetPartFlags(CflLightTestPlayback *actor, u8 *flags);

void x3_cflLightTestDrawMessage(void);

void x3_XenoActorDoit(void);

void x3_XenoActorDisp(void);

void x3_xglRenderClearFrame(void);

/* CF LIGHT test main loop (the CF LIGHT row of the debug launcher): runs the four-row menu until SELECT+START, then
 * releases the actors. */
void x3_cflLightTestMainLoop(void) {
    struct XglCamera *camera;
    unsigned int i;
    s32 holdState = 0;

    for (i = 0; i < 0x100; i++) {
        x3_gCflLightTestPartFlags[i] = 1;
    }
    x3_InitRgHeap(x3_InstanceOfRgHeapById(0), 0xE00000, 0x2EE000);
    x3_InitRgHeap(x3_InstanceOfRgHeapById(1), 0x10EE000, 0x7D0000);
    x3_InitRgHeap(x3_InstanceOfRgHeapById(2), 0x18BE000, 0x2EE000);
    x3_XenoActorReleaseAll();
    x3_XenoActorPoolInitDefault();
    x3_xglStudioReset();
    x3_setCurrentStudio(0);
    x3_xglStudioMainCameraInit();
    camera = x3_xglStudioGetCamera2(0);
    camera->cameraState = 2;
    x3_xglCameraSetPadPort(camera, 0);
    x3_gifStateSetTimings(5, 0x80, 15);
    memset(&x3_gCflLightSlotTable, 0, 0x160);
    x3_sdvStoreValue(1);
    while ((x3_PadData.heldAndPressed & 0x8000100) != 0x8000100) {
        x3_studioCameraAt(&camera, 0);
        x3_pxySetFieldMode(1);
        x3_pxyEnableFlag8();
        if (x3_gCflLightTestMenuOpen == 1) {
            if (x3_PadData.repeated & 0x1000) {
                if (--x3_gCflLightTestMenuRow < 0) {
                    x3_gCflLightTestMenuRow = 3;
                }
            } else if (x3_PadData.repeated & 0x4000) {
                if (++x3_gCflLightTestMenuRow >= 4) {
                    x3_gCflLightTestMenuRow = 0;
                }
            } else if (x3_PadData.pressed & 0x10) {
                if (x3_gCflLightTestMenuItems[x3_gCflLightTestMenuRow].onTriangle) {
                    x3_gCflLightTestMenuItems[x3_gCflLightTestMenuRow].onTriangle();
                }
            } else if (x3_PadData.pressed & 0x40) {
                if (x3_gCflLightTestMenuItems[x3_gCflLightTestMenuRow].onCross) {
                    x3_gCflLightTestMenuItems[x3_gCflLightTestMenuRow].onCross();
                }
            } else if (x3_PadData.pressed & 0x20) {
                if (x3_gCflLightTestMenuItems[x3_gCflLightTestMenuRow].onCircle) {
                    x3_gCflLightTestMenuItems[x3_gCflLightTestMenuRow].onCircle();
                }
            } else if (x3_PadData.pressed & 0x80) {
                if (x3_gCflLightTestMenuItems[x3_gCflLightTestMenuRow].onSquare) {
                    x3_gCflLightTestMenuItems[x3_gCflLightTestMenuRow].onSquare();
                }
            }
            for (i = 0; i < 4; i++) {
                if (i == x3_gCflLightTestMenuRow) {
                    x3_xglFontPrint(10, i * 20 + 10, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col60c000;");
                } else {
                    x3_xglFontPrint(10, i * 20 + 10, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;");
                }
                x3_xglFontPrintDirect(x3_gCflLightTestMenuItems[i].label);
                if (x3_gCflLightTestMenuItems[i].draw) {
                    x3_gCflLightTestMenuItems[i].draw(10, i * 20 + 10);
                }
            }
            if (x3_gCflLightTestMenuItems[x3_gCflLightTestMenuRow].update) {
                x3_gCflLightTestMenuItems[x3_gCflLightTestMenuRow].update();
            }
            camera->cameraState = 1;
            x3_cflLightTestActorPadMove();
        } else if (x3_gCflLightTestMenuOpen == 0) {
            camera->cameraState = 2;
        }
        if (x3_PadData.pressed & 0x800) {
            holdState = holdState != 1;
        }
        if (x3_PadData.repeated & 0x100) {
            holdState = 2;
        }
        if (x3_PadData.pressed & 0x10) {
            if (x3_gCflLightTestMenuOpen == 1) {
                x3_gCflLightTestMenuOpen = 0;
            } else if (x3_gCflLightTestMenuOpen == 0) {
                x3_gCflLightTestMenuOpen = 1;
            }
        }
        if (holdState == 1) {
            x3_XenoActorSetHoldFlag();
        } else {
            x3_XenoActorClearHoldFlag();
        }
        if (holdState == 2) {
            holdState = 1;
        }
        if (x3_gCflLightTestFixedSlot != 0) {
            x3_gCflLightTestFixedSlot->stateFlags |= 0x40000000;
            x3_XenoActorSetPartFlags(x3_gCflLightTestFixedSlot, x3_gCflLightTestPartFlags);
        }
        x3_cflLightTestDrawMessage();
        x3_XenoActorDoit();
        x3_XenoActorDisp();
        ((void (*)(void))x3_xglSleep)();
    }
    x3_sdvStoreValue(0);
    x3_XenoActorReleaseAll();
    x3_xglRenderClearFrame();
}

u8 x3_gCflLightTestPartFlags[256];

CflLightTestSlotTable x3_gCflLightSlotTable;

CflLightTestRequestState x3_gCflLightTestRequestBlock;
