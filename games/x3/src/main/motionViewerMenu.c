#include "common.h"

#include "main/xgl_pad.h"
#include "main/xgl_2.h"

typedef int s32;

typedef unsigned char u8;

typedef short s16;

/* Host file request block at gMotionViewerRequestRecord: text window at 0x10, requested file name at 0x11C. A tool on
 * the development PC would write the chosen name into it; this executable has no such tool. */
typedef struct MotionViewerTextRequest {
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
} MotionViewerTextRequest;

typedef struct MotionViewerSlotRecord {
    u8 unk_00[0x2C];
} MotionViewerSlotRecord;

#define gMotionViewerTextRequest (*(MotionViewerTextRequest *)x3_gMotionViewerRequestRecord)
/* The file name block is the fileName field of the request block (0x11C in). */
#define offsetof(type, field) ((s32) & ((type *)0)->field)
#define CONTAINER_OF(member, type, field) ((type *)((void *)(member) - offsetof(type, field)))

typedef struct MotionViewerRequestFileName {
    char fileName[0x102];
} MotionViewerRequestFileName;

#define gMotionViewerFileName (*(MotionViewerRequestFileName *)x3_gMotionViewerRequestFileName)

extern unsigned char x3_gMotionViewerRequestRecord[];
extern const char x3_gtestMapMenuHostPathText[];
extern const char x3_gtestActorMenuText[];
extern const char x3_gtestMotionMenuText[];
extern const char x3_gtestBlendStartMenuText[];
extern unsigned char x3_xglFontDebugPrintf[];

/* Resets the host file request block (gMotionViewerRequestRecord) for a new message: text window at (20, 20), the
 * message copied from text, the debug print function and an empty file name. */
void x3_motionViewerRequestWindowInit(const char *text) {
    gMotionViewerTextRequest.textX = 0x14;
    gMotionViewerTextRequest.textY = 0x14;
    gMotionViewerTextRequest.unk_00 = 8;
    gMotionViewerTextRequest.fileRequestPending = 0;
    strcpy(gMotionViewerTextRequest.message, text);
    gMotionViewerTextRequest.printFunction = x3_xglFontDebugPrintf;
    gMotionViewerTextRequest.unk_110 = 0x027B0000;
    gMotionViewerTextRequest.unk_114 = 0x100000;
    gMotionViewerTextRequest.fileName[0] = 0;
}

extern unsigned char x3_gMotionViewerRequestFileName[];
s32 x3_xglRenderIoBegin();
s32 x3_xglRenderIoEnd();
s32 x3_xglSleep();

/* Stores fileName in the file name block, marks the request pending in the enclosing request block and waits for
 * the I/O; the result is always -1, so the callers (which continue only on 1) never open a file. */
s32 x3_motionViewerFileRequest(const char *fileName) {
    MotionViewerTextRequest *fileRequest;

    strcpy(gMotionViewerFileName.fileName, fileName);
    fileRequest = CONTAINER_OF(&gMotionViewerFileName, MotionViewerTextRequest, fileName);
    fileRequest->unk_220 = fileRequest->unk_21E = 0;
    fileRequest->fileRequestPending = 1;
    x3_xglRenderIoBegin();
    x3_xglSleep();
    x3_xglRenderIoEnd();
    x3_xglSleep();
    return -1;
}

struct MotionViewerCycle {
    u8 unmodeled_00[0x8];
    unsigned int frameCount; /* +0x08 */
};

struct MotionViewerPlayback {
    u8 unmodeled_00[0x4F0];
    float unk_4F0; /* +0x4F0: current frame of the actor (shown as FRAME n on the info line) */
    u8 unmodeled_4F4[0x20];
    struct MotionViewerCycle *cycle; /* +0x514 */
};

typedef struct MotionViewerSlotEntry {
    char fileName[0x20];                /* +0x00 */
    struct MotionViewerPlayback *actor; /* +0x20 */
    s32 id;                             /* +0x24 */
    s32 playMode;                       /* +0x28 */
} MotionViewerSlotEntry;

extern MotionViewerSlotEntry x3_gMotionViewerSlots[];
extern s32 x3_gMotionViewerSelectedSlot;
void x3_XenoActorSetBlendFrames(struct MotionViewerPlayback *actor, float value);
void x3_XenoActorRequestLocalBlend(struct MotionViewerPlayback *actor);
void x3_XenoActorSetMode(struct MotionViewerPlayback *actor, s32 mode);

/* Starts the actor of the selected motion viewer slot (gMotionViewerSelectedSlot): channel value 12.0, channel enabled,
 * its play mode applied, and the play mode stored as the slot id. */
void x3_motionViewerSlotPlay(void) {
    struct MotionViewerPlayback *actor = x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].actor;

    if (actor != 0) {
        x3_XenoActorSetBlendFrames(actor, 12.0f);
        x3_XenoActorRequestLocalBlend(actor);
        x3_XenoActorSetMode(actor, x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].playMode);
        x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].id = x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].playMode;
    }
}

/* Same start as motionViewerSlotPlay, then swaps the slot's id and play mode. */
void x3_motionViewerSlotPlaySwapId(void) {
    struct MotionViewerPlayback *actor = x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].actor;

    if (actor != 0) {
        x3_XenoActorSetBlendFrames(actor, 12.0f);
        x3_XenoActorRequestLocalBlend(actor);
        x3_XenoActorSetMode(actor, x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].playMode);
        {
            s32 previousId = x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].id;

            x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].id = x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].playMode;
            x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].playMode = previousId;
        }
    }
}

typedef struct MotionViewerSlotView {
    struct MotionViewerPlayback *playback; /* +0x00 */
    char *messageText;                     /* +0x04 */
    s32 frameIndex;                        /* +0x08 */
    char nextFileName[0x20];               /* +0x0C */
} MotionViewerSlotView;

extern unsigned short gPad0RepeatedButtons[];
extern s32 gMotionViewerSlotFrameIndex[];

/* Advances the frame index of the selected slot's view (11 words = one 0x2C-byte MotionViewerSlotRecord) through its
 * playback cycle: pad 0 repeated bit 0x2000 (RIGHT) counts forward and wraps to 0 at frameCount, 0x8000 (LEFT) counts
 * back and wraps to frameCount - 1. */
void x3_motionViewerSlotAdvanceFrame(void) {
    s32 playingSlot = x3_gMotionViewerSelectedSlot;
    MotionViewerSlotView *slotView =
        CONTAINER_OF(gMotionViewerSlotFrameIndex + playingSlot * 11, MotionViewerSlotView, frameIndex);
    s32 *slotFrameIndex = gMotionViewerSlotFrameIndex + playingSlot * 11;
    struct MotionViewerCycle *cycle;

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

s32 x3_xglFontPrint();
s32 x3_xglFontPrintDirect();

/* Draws the info line of the selected slot (ID, play mode and the last frame) when it has an actor with a cycle. */
void x3_motionViewerSlotDrawInfo(s32 x, s32 y) {
    char infoText[0x40];

    if (x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].actor != 0 &&
        x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].actor->cycle != 0) {
        sprintf(infoText, "ID %3d -> NEXT %3d / %3d", x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].id,
                x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].playMode,
                x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].actor->cycle->frameCount - 1);
        x3_xglFontPrint(x + 0x82, y, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;");
        x3_xglFontPrintDirect(infoText);
    }
}

extern char x3_gMotionViewerFilePath[];
extern unsigned char x3_motionViewerEmptyName[];
extern const char *x3_gMotionViewerHostPrefix;
extern MotionViewerSlotRecord gMotionViewerSlotRecords[];
s32 x3_motionViewerOpenSet();
s32 x3_motionViewerFileRequest(const char *fileName);
void x3_motionViewerRequestWindowInit(const char *text);

/* Actor row: asks the host tool for a file name through gMotionViewerFilePath; when one comes back (never in this
 * build), cuts the path after the last '/' and passes gMotionViewerHostPrefix plus the name to motionViewerOpenSet for
 * the selected slot. */
void x3_motionViewerActorLoad(void) {
    u8 hostFilePath[0x100];

    memset(hostFilePath, 0, 0x100);
    x3_motionViewerRequestWindowInit(x3_gMotionViewerHostPrefix);
    if (x3_motionViewerFileRequest(x3_gMotionViewerFilePath) == 1) {
        if (strcmp(x3_gMotionViewerRequestFileName, x3_motionViewerEmptyName) != 0) {
            char *scanStart = x3_gMotionViewerFilePath - 1;
            char *baseNameStart;

            sprintf(hostFilePath, "%s%s", x3_gMotionViewerHostPrefix, x3_gMotionViewerRequestFileName);
            strcpy(x3_gMotionViewerFilePath, x3_gMotionViewerRequestFileName);
            baseNameStart = scanStart + strlen(x3_gMotionViewerFilePath);
            while (baseNameStart != x3_gMotionViewerFilePath) {
                if (*baseNameStart == '/') {
                    baseNameStart++;
                    break;
                }
                baseNameStart--;
            }
            *baseNameStart = 0;
            x3_motionViewerOpenSet(
                &gMotionViewerSlotRecords[x3_gMotionViewerSelectedSlot], hostFilePath,
                (MotionViewerSlotEntry *)((char *)&gMotionViewerSlotRecords[x3_gMotionViewerSelectedSlot] - 0x20));
        }
    }
}

extern s32 x3_gMotionViewerMapSlot;
s32 x3_motionViewerOpenPxyTxy();

/* Map row: asks the host tool for a file name and, when one comes back, opens the map model and texture with
 * motionViewerOpenPxyTxy into the fixed slot gMotionViewerMapSlot. */
void x3_motionViewerMapLoad(void) {
    u8 hostFilePath[0x100];

    memset(hostFilePath, 0, 0x100);
    x3_motionViewerRequestWindowInit(x3_gMotionViewerHostPrefix);
    if ((x3_motionViewerFileRequest(x3_gMotionViewerFilePath) == 1) &&
        (strcmp(x3_gMotionViewerRequestFileName, x3_motionViewerEmptyName) != 0)) {
        sprintf(hostFilePath, "%s%s", x3_gMotionViewerHostPrefix, x3_gMotionViewerRequestFileName);
        x3_motionViewerOpenPxyTxy(&x3_gMotionViewerMapSlot, hostFilePath);
    }
}

s32 x3_motionViewerLoadMotion();

/* Motion row: asks the host tool for a file name and, when one comes back, loads it as the .xap motion of the selected
 * slot with motionViewerLoadMotion. */
void x3_motionViewerMotionLoad(void) {
    u8 hostFilePath[0x100];

    memset(hostFilePath, 0, 0x100);
    x3_motionViewerRequestWindowInit(x3_gMotionViewerHostPrefix);
    if ((x3_motionViewerFileRequest(x3_gMotionViewerFilePath) == 1) &&
        (strcmp(x3_gMotionViewerRequestFileName, x3_motionViewerEmptyName) != 0)) {
        sprintf(hostFilePath, "%s%s", x3_gMotionViewerHostPrefix, x3_gMotionViewerRequestFileName);
        x3_motionViewerLoadMotion(&gMotionViewerSlotRecords[x3_gMotionViewerSelectedSlot], hostFilePath);
    }
}

/* Moves the selected slot (gMotionViewerSelectedSlot) by one with pad 0 repeated bits 0x2000 (RIGHT: next, wraps to 0)
 * and 0x8000 (LEFT: previous, wraps to 7). */
void x3_motionViewerSlotStep(void) {
    s32 nextSlot;

    if (gPad0RepeatedButtons[0] & 0x2000) {
        nextSlot = x3_gMotionViewerSelectedSlot + 1;
        x3_gMotionViewerSelectedSlot = nextSlot;
        if (nextSlot >= 8) {
            x3_gMotionViewerSelectedSlot = 0;
        }
    } else if (gPad0RepeatedButtons[0] & 0x8000) {
        nextSlot = x3_gMotionViewerSelectedSlot - 1;
        if (nextSlot < 0) {
            x3_gMotionViewerSelectedSlot = 7;
        } else {
            x3_gMotionViewerSelectedSlot = nextSlot;
        }
    }
}

/* Draws the info line of the selected slot: its name, or Empty, and the current frame when it has an actor. */
void x3_motionViewerSlotDrawName(s32 x, s32 y) {
    char infoText[0x40];
    struct MotionViewerPlayback *actor = x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].actor;

    if (strcmp(x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].fileName, x3_motionViewerEmptyName)) {
        sprintf(infoText, "ID %3d Name %s", x3_gMotionViewerSelectedSlot,
                x3_gMotionViewerSlots[x3_gMotionViewerSelectedSlot].fileName);
    } else {
        sprintf(infoText, "ID %3d Empty", x3_gMotionViewerSelectedSlot);
    }
    x3_xglFontPrint(x + 0x82, y, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;");
    x3_xglFontPrintDirect(infoText);
    if (actor != 0) {
        x3_xglFontPrint(330, 380, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;");
        sprintf(infoText, "FRAME %4d\n", (s32)actor->unk_4F0);
        x3_xglFontPrintDirect(infoText);
    }
}

struct MotionViewerPlaybackView {
    u8 unmodeled_00[0x20];
    float posX; /* +0x20 */
    float posY; /* +0x24 */
    float posZ; /* +0x28 */
    u8 unmodeled_2C[0x28];
    float offsetX; /* +0x54 */
    u8 unmodeled_58[0x498];
    float unk_4F0; /* +0x4F0: current frame of the actor (shown as FRAME n on the info line) */
    u8 unmodeled_4F4[0x20];
    struct MotionViewerCycle *cycle; /* +0x514 */
};

typedef struct MotionViewerSlotAlt {
    struct MotionViewerPlaybackView *playback; /* +0x00 */
    char *messageText;                         /* +0x04 */
    s32 frameIndex;                            /* +0x08 */
    char nextFileName[0x20];                   /* +0x0C */
} MotionViewerSlotAlt;

extern PadRecord x3_PadData;
void x3_xglCurSetRotateY(float angle);
void x3_xglCurApplyVector(Vector4 *destination, const Vector4 *source);

/* Moves the selected slot's actor from the pad: the right stick changes offsetX, the left stick changes posX and
 * posZ, and held bits 4 and 1 move posY up and down; every step is scaled by speed. */
void x3_motionViewerActorPadMove(void) {
    Vector4 rightStick;
    Vector4 leftStick;
    float speed = 5.0f;
    struct MotionViewerPlaybackView *actor =
        ((MotionViewerSlotAlt *)&gMotionViewerSlotRecords)[x3_gMotionViewerSelectedSlot].playback;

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

typedef struct MotionViewerMenuItem {
    const char *label;          /* +0x00 */
    void (*onTriangle)(void);   /* +0x04 */
    void (*onCircle)(void);     /* +0x08 */
    void (*onCross)(void);      /* +0x0C */
    void (*onSquare)(void);     /* +0x10 */
    void (*update)(void);       /* +0x14 */
    void (*draw)(s32 x, s32 y); /* +0x18 */
} MotionViewerMenuItem;

extern MotionViewerMenuItem x3_gMotionViewerMenuItems[];
extern s32 x3_gMotionViewerMenuOpen;
extern s32 x3_gMotionViewerMenuRow;
void *x3_InstanceOfRgHeapById(s32 id);
void x3_InitRgHeap(void *heap, unsigned int address, unsigned int size);
void x3_XenoActorReleaseAll(void);
void x3_XenoActorPoolInitDefault(void);
void x3_XenoActorSetHoldFlag(void);
void x3_XenoActorClearHoldFlag(void);
void x3_xglStudioReset();
void x3_setCurrentStudio();
void x3_xglStudioMainCameraInit();
void x3_xglCameraSetPadPort();
void x3_sdvStoreValue();
void x3_studioCameraAt();
void x3_pxySetFieldMode();
void x3_motionViewerDrawMessage();
void x3_XenoActorDoit();
void x3_XenoActorDisp();
void x3_xglRenderClearFrame();

/* Motion viewer menu loop (the MOTION VIEWER row of the debug launcher): sets up the heaps, actor pool and studio
 * camera, then runs until the held-and-pressed combination 0x8000100. gMotionViewerMenuOpen is 1 while the four-row
 * menu is drawn and handled, 0 otherwise; gMotionViewerMenuRow is the selected row. */
void x3_motionViewerMenuRun(void) {
    struct XglCamera *camera;
    unsigned int i;
    s32 holdState = 0;

    x3_InitRgHeap(x3_InstanceOfRgHeapById(0), 0xE00000, 0x2EE000);
    x3_InitRgHeap(x3_InstanceOfRgHeapById(1), 0x10EE000, 0x7D0000);
    x3_InitRgHeap(x3_InstanceOfRgHeapById(2), 0x18BE000, 0x2EE000);
    x3_XenoActorPoolInitDefault();
    x3_xglStudioReset();
    x3_setCurrentStudio(0);
    x3_xglStudioMainCameraInit();
    camera = x3_xglStudioGetCamera2(0);
    camera->cameraState = 2;
    x3_xglCameraSetPadPort(camera, 0);
    memset(x3_gMotionViewerSlots, 0, 0x160);
    x3_sdvStoreValue(1);
    while ((x3_PadData.heldAndPressed & 0x8000100) != 0x8000100) {
        x3_studioCameraAt(&camera, 0);
        x3_pxySetFieldMode(1);
        if (x3_gMotionViewerMenuOpen == 1) {
            if (x3_PadData.repeated & 0x1000) {
                if (--x3_gMotionViewerMenuRow < 0) {
                    x3_gMotionViewerMenuRow = 3;
                }
            } else if (x3_PadData.repeated & 0x4000) {
                if (++x3_gMotionViewerMenuRow >= 4) {
                    x3_gMotionViewerMenuRow = 0;
                }
            } else if (x3_PadData.pressed & 0x10) {
                if (x3_gMotionViewerMenuItems[x3_gMotionViewerMenuRow].onTriangle) {
                    x3_gMotionViewerMenuItems[x3_gMotionViewerMenuRow].onTriangle();
                }
            } else if (x3_PadData.pressed & 0x40) {
                if (x3_gMotionViewerMenuItems[x3_gMotionViewerMenuRow].onCross) {
                    x3_gMotionViewerMenuItems[x3_gMotionViewerMenuRow].onCross();
                }
            } else if (x3_PadData.pressed & 0x20) {
                if (x3_gMotionViewerMenuItems[x3_gMotionViewerMenuRow].onCircle) {
                    x3_gMotionViewerMenuItems[x3_gMotionViewerMenuRow].onCircle();
                }
            } else if (x3_PadData.pressed & 0x80) {
                if (x3_gMotionViewerMenuItems[x3_gMotionViewerMenuRow].onSquare) {
                    x3_gMotionViewerMenuItems[x3_gMotionViewerMenuRow].onSquare();
                }
            }
            for (i = 0; i < 4; i++) {
                if (i == x3_gMotionViewerMenuRow) {
                    x3_xglFontPrint(10, i * 20 + 10, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col60c000;");
                } else {
                    x3_xglFontPrint(10, i * 20 + 10, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;");
                }
                x3_xglFontPrintDirect(x3_gMotionViewerMenuItems[i].label);
                if (x3_gMotionViewerMenuItems[i].draw) {
                    x3_gMotionViewerMenuItems[i].draw(10, i * 20 + 10);
                }
            }
            if (x3_gMotionViewerMenuItems[x3_gMotionViewerMenuRow].update) {
                x3_gMotionViewerMenuItems[x3_gMotionViewerMenuRow].update();
            }
            camera->cameraState = 1;
            x3_motionViewerActorPadMove();
        } else if (x3_gMotionViewerMenuOpen == 0) {
            camera->cameraState = 2;
        }
        if (x3_PadData.pressed & 0x800) {
            holdState = holdState != 1;
        }
        if (x3_PadData.repeated & 0x100) {
            holdState = 2;
        }
        if (x3_PadData.pressed & 0x10) {
            if (x3_gMotionViewerMenuOpen == 1) {
                x3_gMotionViewerMenuOpen = 0;
            } else if (x3_gMotionViewerMenuOpen == 0) {
                x3_gMotionViewerMenuOpen = 1;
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
        x3_motionViewerDrawMessage();
        x3_XenoActorDoit();
        x3_XenoActorDisp();
        ((void (*)())x3_xglSleep)();
    }
    x3_sdvStoreValue(0);
    x3_XenoActorReleaseAll();
    x3_xglRenderClearFrame();
}

/* Data of this file in address order (the labels of the menu and the host prefix are Gtest rodata). */
MotionViewerMenuItem x3_gMotionViewerMenuItems[4] = {
    {x3_gtestMapMenuHostPathText, 0, x3_motionViewerMapLoad, 0, 0, 0, 0},
    {x3_gtestActorMenuText, 0, x3_motionViewerActorLoad, 0, 0, x3_motionViewerSlotStep, x3_motionViewerSlotDrawName},
    {x3_gtestMotionMenuText, 0, x3_motionViewerMotionLoad, 0, 0, 0, 0},
    {x3_gtestBlendStartMenuText, 0, x3_motionViewerSlotPlay, 0, x3_motionViewerSlotPlaySwapId, x3_motionViewerSlotAdvanceFrame,
     x3_motionViewerSlotDrawInfo},
};
char x3_gMotionViewerFilePath[256] = {0};
s32 x3_gMotionViewerSelectedSlot = 0;
s32 x3_gMotionViewerMapSlot = 0;
s32 x3_gMotionViewerMenuOpen = 0;
s32 x3_gMotionViewerMenuRow = 0;
const char *x3_gMotionViewerHostPrefix = x3_gtestMapMenuHostPathText + 8;
MotionViewerSlotEntry x3_gMotionViewerSlots[8];
unsigned char x3_gMotionViewerRequestRecord[0x11C];
unsigned char x3_gMotionViewerRequestFileName[0x114];
