#include "common.h"
#include "main/helpLine.h"
#include "shared.h"
#include "main/keyGuide.h"
typedef signed char s8;
typedef int s32;
#include "main/xc_decode.h"
#include "main/sb_vm.h"
#include "main/njPlane.h"
#include "main/njString.h"
#include "main/fontQueue.h"

int x3_sbNativeOwnerAdd(const char *name, SbNativeMethod *methods);
void x3_scriptRegisterNatives(void);
extern SbNativeMethod x3_segmentFileNativeTable[];
extern SbNativeMethod x3_databaseNativeTable[];
extern SbNativeMethod x3_modelViewerNativeTable[];

/* .sdata of this file (0x69D7B8-0x69D7D0): the module names of scriptRegisterNatives. */
/*
 * Registers three native modules with the script VM: "seg" (the Segment File, table 0x3ec868),
 * "database" (table 0x3ec8f0) and "modelviewer" (table 0x3ec918); the module names sit at
 * 0x69D7B8-0x69D7D0.
 */
void x3_scriptRegisterNatives(void) {
    x3_sbNativeOwnerAdd("seg", x3_segmentFileNativeTable);
    x3_sbNativeOwnerAdd("database", x3_databaseNativeTable);
    x3_sbNativeOwnerAdd("modelviewer", x3_modelViewerNativeTable);
}

#define offsetof(type, field) ((u32) & ((type *)0)->field)
#define CONTAINER_OF(member, type, field) ((type *)((void *)(member) - offsetof(type, field)))

/* One of the 3 door frames of the state block (gDoorFrames, stride 0x810): positions, the three condition bits and the
 * text planes. */
typedef struct PlaneObjectSlot {
    NjPlane plane;
    u8 unmodeled_80[0x40];
} PlaneObjectSlot;

typedef struct PlaneObject {
    f32 positionX;
    f32 positionY;
    u8 unk_08[0x10 - 0x08];
    f32 unk_10;
    f32 unk_14;
    u8 unk_18[0x20 - 0x18];
    f32 unk_20;
    f32 unk_24;
    u8 unk_28[0x30 - 0x28];
    s8 cursorRow;
    u8 unk_31[0x100 - 0x31];
    PlaneObjectSlot planeSlots[5];
    u8 strings[3][0x100];
    u8 unk_7C0[0x800 - 0x7C0];
    s32 isLeftShifted;
    s8 flags;
    u8 unk_805[0x810 - 0x805];
} PlaneObject;

/* One of the 15 Segment Address doors (0x10 bytes each, from +0x1870): the bytes +0x0C and +0x0D say whether the party
 * owns its decoder and its prize. */
typedef struct SegmentDoor {
    u8 doorNumber;
    u8 unk_01[3];
    s32 stringLimitA;
    s32 stringLimitB;
    s8 hasDecoder;
    s8 hasPrize;
    u8 unk_0E[2];
} SegmentDoor;

typedef struct SegmentFile {
    s32 unk_00;
    s32 unk_04;
    s32 unk_08;
    s32 unk_0C;
    s32 unk_10;
    s32 unk_14;
    s32 unk_18;
    s32 unk_1C;
    s32 unk_20;
    s32 unk_24;
    s32 unk_28;
    s32 unk_2C;
    s32 unk_30;
    s32 unk_34;
    u8 unk_38[0x8];
    PlaneObject planeObjects[3];
    SegmentDoor doors[15];
    f32 detailPanelOrigin[2];
    u8 unk_1968[0x1970 - 0x1968];
    f32 detailTitlePos[2];
    u8 unk_1978[0x1980 - 0x1978];
    NjString textLayoutString;
    u8 unk_1A88[0x1A90 - 0x1A88];
    NjPlane textLayoutPlaneA;
    u8 unk_1B10[0x1B50 - 0x1B10];
    NjPlane textLayoutPlaneB;
    u8 unk_1BD0[0x1C10 - 0x1BD0];
    f32 layoutX;
    f32 layoutY;
    u8 unk_1C18[0x1C20 - 0x1C18];
    f32 layoutMarginA;
    f32 layoutMarginB;
    u8 unk_1C28[0x1C30 - 0x1C28];
    u8 layoutStrings[3][0x100];
    s32 slidePhase;
    s32 pollStatus;
    s32 frameDoor[3];
    s32 completeDoors[15];
    s32 largePoolBuffer;
    s32 smallPoolBuffer;
    s32 loadState;
    s32 lastSelectedRecord;
    s32 sheetText;
    s8 cursorFrame;
    s8 firstDoor;
    s8 cursorDoor;
    s8 completeSlot;
    s8 completeCount;
    u8 unk_1F99[0x1FC0 - 0x1F99];
} SegmentFile;

typedef struct PlaneObjectView {
    f32 positionX;
    f32 positionY;
    u8 unk_08[0x10 - 0x08];
    f32 unk_10;
    f32 unk_14;
    u8 unk_18[0x20 - 0x18];
    f32 unk_20;
    f32 unk_24;
    u8 unk_28[0x800 - 0x28];
    s32 isLeftShifted;
    u8 unk_804[0x810 - 0x804];
} PlaneObjectView;

typedef struct PlaneSlot {
    NjPlane plane;
    u8 unk_80[0x40];
} PlaneSlot;

typedef struct PlaneObjectThird {
    f32 positionX;
    f32 positionY;
    u8 unk_08[0x30 - 0x08];
    s8 cursorRow;
    u8 unk_31[0x100 - 0x31];
    PlaneSlot planeSlots[5];
    u8 strings[3][0x100];
    u8 unk_7C0[0x800 - 0x7C0];
    s32 isLeftShifted;
    s8 flags;
} PlaneObjectThird;

typedef enum LoadedRecordSlot { LOADED_RECORD_SLOT_NONE = 0 } LoadedRecordSlot;

typedef struct SegmentFileOther {
    s32 unk_00;
    s32 unk_04;
    s32 unk_08;
    s32 unk_0C;
    s32 unk_10;
    s32 unk_14;
    s32 unk_18;
    s32 unk_1C;
    s32 unk_20;
    s32 unk_24;
    s32 unk_28;
    s32 unk_2C;
    s32 unk_30;
    s32 unk_34;
    u8 unk_38[0x8];
    PlaneObjectView planeObjects[3];
    SegmentDoor doors[15];
    u8 unk_1960[0x1F30 - 0x1960];
    s32 unk_1F30;
    s32 pollStatus;
    s32 unk_1F38[3];
    u8 unk_1F44[0x1F80 - 0x1F44];
    s32 largePoolBuffer;
    s32 smallPoolBuffer;
    s32 unk_1F88;
    LoadedRecordSlot unk_1F8C;
    s32 sheetText;
    s8 unk_1F94;
    s8 unk_1F95;
    s8 cursorDoor;
    s8 unk_1F97;
    u8 unk_1F98[0x1FC0 - 0x1F98];
} SegmentFileOther;

/* Input flags of the Segment File screen set by segmentFileInputUpdate: leave the screen, R2 pressed, L2 pressed. */
static s32 gSegmentFileLeaveFlag;
static s32 gSegmentFileR2Flag;
static s32 gSegmentFileL2Flag;
extern SegmentFile x3_gSegmentFile[];
s32 x3_memPoolAlloc(s32);
s32 x3_messageTextGet(s32);
void x3_menuPadReset(void);
void x3_sineWavesReset(void);
void x3_doorFlagsRefresh(void);
void x3_doorTableLoad();
s32 x3_doorTextGet();
void x3_doorIconsLoadStart(void);
void x3_xglPadSetRepeat(int port, unsigned short mask, int delay, int interval);

/* Initialises gSegmentFile[0] (the Segment File state): slide phase, the frame door indices, the pool buffers for the
 * pictures, the door table, the key guide pairs, the door flags and the three result flags (cleared). */
void x3_segmentFileInit(void) {
    x3_gSegmentFile[0].slidePhase = 4;
    x3_gSegmentFile[0].frameDoor[1] = 1;
    x3_gSegmentFile[0].frameDoor[2] = 2;
    x3_gSegmentFile[0].cursorDoor = 0;
    x3_gSegmentFile[0].firstDoor = 0;
    x3_gSegmentFile[0].cursorFrame = 0;
    x3_gSegmentFile[0].frameDoor[0] = 0;
    x3_gSegmentFile[0].completeSlot = 0;
    x3_gSegmentFile[0].largePoolBuffer = x3_memPoolAlloc(0x54000);
    x3_gSegmentFile[0].smallPoolBuffer = x3_memPoolAlloc(0x20000);
    x3_doorTableLoad();
    x3_gSegmentFile[0].unk_00 = 0x10;
    x3_gSegmentFile[0].unk_04 = x3_doorTextGet(4);
    x3_gSegmentFile[0].unk_08 = 0x40;
    x3_gSegmentFile[0].unk_0C = x3_doorTextGet(3);
    x3_gSegmentFile[0].unk_10 = 0x20;
    x3_gSegmentFile[0].unk_14 = x3_doorTextGet(2);
    x3_gSegmentFile[0].unk_18 = 8;
    x3_gSegmentFile[0].unk_1C = x3_doorTextGet(1);
    x3_gSegmentFile[0].unk_20 = 4;
    x3_gSegmentFile[0].unk_28 = 2;
    x3_gSegmentFile[0].unk_24 = 0;
    x3_gSegmentFile[0].unk_2C = x3_messageTextGet(0x23);
    x3_gSegmentFile[0].unk_30 = 1;
    x3_gSegmentFile[0].unk_34 = 0;
    x3_doorIconsLoadStart();
    memset(x3_gSegmentFile[0].doors, 0, 0xF0);
    x3_doorFlagsRefresh();
    x3_sineWavesReset();
    x3_gSegmentFile[0].lastSelectedRecord = 0;
    x3_xglPadSetRepeat(0, 0xF00C, 0xA, 3);
    x3_menuPadReset();
    x3_gSegmentFile[0].pollStatus = 0;
    gSegmentFileLeaveFlag = 0;
    gSegmentFileR2Flag = 0;
    gSegmentFileL2Flag = 0;
}

s32 x3_doorTextGet(s32 subtableIndex);
void x3_sineWavesAdvance();
void x3_menuPadUpdate();
void x3_keyGuideClearEntries();
void x3_segmentFileLoadCursorDoor(void);
void x3_segmentFileDetailSetup(void);
void x3_segmentFileInputUpdate(void);
void x3_segmentFileSetupFrames(void);
void x3_segmentFileSlideStep(void);
void x3_segmentFileSlideInStart(void);
s32 x3_helpBarTextSet(s32);

/* Per-frame update of the Segment File: the sine waves, the result flags, then the step of the current pollStatus
 * phase. */
void x3_segmentFileStep(void) {
    x3_sineWavesAdvance();
    x3_menuPadUpdate();
    x3_segmentFileInputUpdate();
    switch (x3_gSegmentFile[0].pollStatus) {
    case 0:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry(x3_gSegmentFile[0].unk_00, x3_gSegmentFile[0].unk_04);
        x3_keyGuideAddEntry(x3_gSegmentFile[0].unk_08, x3_gSegmentFile[0].unk_0C);
        x3_keyGuideAddEntry(x3_gSegmentFile[0].unk_10, x3_gSegmentFile[0].unk_14);
        x3_keyGuideAddEntry(x3_gSegmentFile[0].unk_28, x3_gSegmentFile[0].unk_2C);
        x3_keyGuideAddEntry(x3_gSegmentFile[0].unk_30, x3_gSegmentFile[0].unk_34);
        x3_keyGuideCommit();
        x3_segmentFileSetupFrames();
        x3_segmentFileSlideInStart();
        break;
    case 1: x3_segmentFileSlideStep(); break;
    case 2:
        x3_keyGuideClearEntries();
        x3_keyGuideAddEntry(x3_gSegmentFile[0].unk_00, x3_gSegmentFile[0].unk_04);
        x3_keyGuideAddEntry(x3_gSegmentFile[0].unk_08, x3_gSegmentFile[0].unk_0C);
        x3_keyGuideAddEntry(x3_gSegmentFile[0].unk_18, x3_gSegmentFile[0].unk_1C);
        x3_keyGuideAddEntry(x3_gSegmentFile[0].unk_20, x3_gSegmentFile[0].unk_24);
        x3_keyGuideAddEntry(x3_gSegmentFile[0].unk_28, x3_gSegmentFile[0].unk_2C);
        x3_keyGuideAddEntry(x3_gSegmentFile[0].unk_30, x3_gSegmentFile[0].unk_34);
        x3_keyGuideCommit();
        x3_segmentFileDetailSetup();
        break;
    case 3: x3_segmentFileLoadCursorDoor(); break;
    }
    ((void (*)(s32))x3_helpBarTextSet)(x3_doorTextGet(0));
    x3_helpLineSetText(x3_gSegmentFile[0].sheetText);
}

extern u8 x3_gDatabaseEntryFlags[];
extern s32 gSegmentFilePhase[];
s32 x3_xglFontFlush();
void x3_segmentFileListDraw(void);
s32 x3_segmentFileDetailDraw();
void x3_segmentFileNoticeDraw();

/* Per-frame draw of the Segment File: phase 1 draws the list and phase 3 the detail view, then the completion notice
 * when bit 0x08 of gDatabaseEntryFlags[0] is set, then flushes the font queue. */
void x3_segmentFileDraw(void) {
    switch (gSegmentFilePhase[0]) {
    case 1: x3_segmentFileListDraw(); break;
    case 3: x3_segmentFileDetailDraw(); break;
    }
    if (x3_gDatabaseEntryFlags[0] & 8) {
        x3_segmentFileNoticeDraw();
    }
    x3_xglFontFlush();
}

s32 x3_memPoolFree(s32);

/* Releases the large and small pool buffers, clears loadState and resets the help bar text. */
void x3_segmentFileRelease(void) {
    x3_gSegmentFile[0].loadState = 0;
    x3_memPoolFree(x3_gSegmentFile[0].largePoolBuffer);
    x3_memPoolFree(x3_gSegmentFile[0].smallPoolBuffer);
    x3_helpBarTextSet(0);
}

/* View of the first four words of the menu pad snapshot (gMenuPad[0], see menuPad.c): held, pressed, repeated
 * and the previous frame's pressed word. */
typedef struct MenuPadView {
    u16 directionHeld;
    u16 directionPressed;
    u16 repeated;
    u16 previousDirectionPressed;
} MenuPadView;

MenuPadView *x3_menuPadGet(void);
void x3_segmentFileCursorUp(void);
void x3_segmentFileCursorDown(void);
void x3_completeDoorSelect(void);
s32 x3_segmentFileCrossPressed(void);
void x3_completeDoorNext(void);
void x3_completeDoorPrevious(void);

/* Reads the menu pad and sets gSegmentFileLeaveFlag/B/C (leave, R2, L2); while the notice is shown only circle is read
 * and clears bit 0x08 of gDatabaseEntryFlags[0]. */
void x3_segmentFileInputUpdate(void) {
    s32 flagByte;
    s32 pollStatus;
    s32 setupBase;
    s32 slidePhase;
    s32 polled;
    s32 flagA;

    gSegmentFileLeaveFlag = 0;
    flagByte = x3_gDatabaseEntryFlags[0];
    gSegmentFileR2Flag = 0;
    gSegmentFileL2Flag = 0;
    if ((flagByte & 8) != 0) {
        if ((x3_menuPadGet()->repeated & 0x20) == 0) {
            return;
        }
        x3_gDatabaseEntryFlags[0] = x3_gDatabaseEntryFlags[0] & 0xF7;
        return;
    }
    pollStatus = x3_gSegmentFile[0].pollStatus;
    setupBase = (s32)x3_gSegmentFile;
    if (pollStatus == 1) {
        setupBase = x3_gSegmentFile[0].slidePhase;
        if (setupBase == pollStatus) {
            goto flagsTail;
        }
        if (setupBase != 3) {
            x3_segmentFileCursorUp();
            x3_segmentFileCursorDown();
        }
    }
    slidePhase = x3_gSegmentFile[0].slidePhase;
    switch (slidePhase) {
    case 1:
    case 3: goto flagsTail;
    default: goto flagsSetupOther;
    }
flagsSetupOther:
    if ((x3_menuPadGet()->repeated & 0x20) != 0) {
        x3_completeDoorSelect();
    }
    if ((x3_menuPadGet()->repeated & 0x40) != 0) {
        polled = x3_segmentFileCrossPressed();
        flagA = gSegmentFileLeaveFlag;
        if (polled != 0) {
            flagA = 1;
        }
        gSegmentFileLeaveFlag = flagA;
    }
flagsTail:
    if ((x3_menuPadGet()->repeated & 0x10) != 0) {
        gSegmentFileLeaveFlag = 1;
    }
    x3_completeDoorNext();
    if ((x3_menuPadGet()->repeated & 4) != 0) {
        x3_completeDoorPrevious();
    }
    if ((x3_menuPadGet()->repeated & 2) != 0) {
        gSegmentFileR2Flag = 1;
    }
    if (((x3_menuPadGet()->repeated & 1) & 0xFFFF) == 0) {
        return;
    }
    gSegmentFileL2Flag = 1;
}

/* Returns 1 when gSegmentFileLeaveFlag (leave the screen, set by segmentFileInputUpdate) is non-zero. */
s32 x3_segmentFileDone(void) {
    return gSegmentFileLeaveFlag != 0;
}

/* Returns 1 when gSegmentFileR2Flag (R2, set by segmentFileInputUpdate) is non-zero. No caller. */
s32 x3_segmentFileR2Pressed(void) {
    return gSegmentFileR2Flag != 0;
}

/* Returns 1 when gSegmentFileL2Flag (L2, set by segmentFileInputUpdate) is non-zero. No caller. */
s32 x3_segmentFileL2Pressed(void) {
    return gSegmentFileL2Flag != 0;
}

extern f32 x3_gDoorFrameBasePositions[];

void x3_doorFrameInit(PlaneObject *planeObject);
void x3_doorFrameSetPosition(PlaneObject *planeObject, f32 positionX, f32 positionY);

void x3_doorFrameLoadDoor(PlaneObject *planeObject, s32 recordIndex);

/* Slide setup: the three door frames, their positions and their door indices. */
void x3_segmentFileSetupFrames(void) {
    f32 planeX;

    x3_doorFrameInit(&x3_gSegmentFile[0].planeObjects[0]);
    planeX = 520.0f;
    x3_doorFrameInit(&x3_gSegmentFile[0].planeObjects[1]);
    x3_doorFrameInit(&x3_gSegmentFile[0].planeObjects[2]);
    x3_gSegmentFile[0].planeObjects[0].isLeftShifted = 1;
    x3_gSegmentFile[0].firstDoor = x3_gSegmentFile[0].cursorDoor;
    x3_gSegmentFile[0].planeObjects[1].isLeftShifted = 0;
    x3_gSegmentFile[0].planeObjects[2].isLeftShifted = 0;
    x3_gSegmentFile[0].cursorFrame = 0;
    x3_doorFrameSetPosition(&x3_gSegmentFile[0].planeObjects[0], planeX, x3_gDoorFrameBasePositions[1]);
    x3_doorFrameSetPosition(&x3_gSegmentFile[0].planeObjects[1], planeX, x3_gDoorFrameBasePositions[3]);
    x3_doorFrameSetPosition(&x3_gSegmentFile[0].planeObjects[2], planeX, x3_gDoorFrameBasePositions[5]);
    x3_doorFrameLoadDoor(&x3_gSegmentFile[0].planeObjects[0], 0);
    x3_doorFrameLoadDoor(&x3_gSegmentFile[0].planeObjects[1], 1);
    x3_doorFrameLoadDoor(&x3_gSegmentFile[0].planeObjects[2], 2);
    x3_gSegmentFile[0].pollStatus = 1;
}

void x3_seVoiceStartDefault(unsigned int handle);

/* Steps the cursor frame index back by one, wrapping into the previous first door. */
static inline void cursorFrameUp(void) {
    x3_gSegmentFile[0].cursorFrame--;
    if (x3_gSegmentFile[0].cursorFrame < 0) {
        x3_gSegmentFile[0].cursorFrame = 0;
        x3_gSegmentFile[0].firstDoor--;
        if (x3_gSegmentFile[0].firstDoor < 0) {
            x3_gSegmentFile[0].firstDoor = 14;
        }
    }
}

/* Up key (0x1000): plays system sound 1 and moves the cursor one frame up (scrolling the ring of doors at the top)
 * unless the first door must be re-pressed. */
void x3_segmentFileCursorUp(void) {
    MenuPadView *status;

    status = x3_menuPadGet();
    if (status->repeated & 0x1000) {
        if (x3_gSegmentFile[0].frameDoor[x3_gSegmentFile[0].cursorFrame] == 0) {
            if (x3_menuPadGet()->directionPressed & 0x1000) {
                x3_seVoiceStartDefault(1);
                cursorFrameUp();
            }
        } else {
            x3_seVoiceStartDefault(1);
            cursorFrameUp();
        }
    }
}

/* Steps the cursor frame index forward by one, wrapping into the next first door. */
static inline void cursorFrameDown(void) {
    x3_gSegmentFile[0].cursorFrame++;
    if (x3_gSegmentFile[0].cursorFrame >= 3) {
        x3_gSegmentFile[0].cursorFrame = 2;
        x3_gSegmentFile[0].firstDoor++;
        if (x3_gSegmentFile[0].firstDoor >= 15) {
            x3_gSegmentFile[0].firstDoor = 0;
        }
    }
}

/* Down key (0x4000): plays system sound 1 and moves the cursor one frame down (scrolling the ring of doors at the
 * bottom) unless the last door must be re-pressed. */
void x3_segmentFileCursorDown(void) {
    MenuPadView *status;

    status = x3_menuPadGet();
    if (status->repeated & 0x4000) {
        if (x3_gSegmentFile[0].frameDoor[x3_gSegmentFile[0].cursorFrame] == 14) {
            if (x3_menuPadGet()->directionPressed & 0x4000) {
                x3_seVoiceStartDefault(1);
                cursorFrameDown();
            }
        } else {
            x3_seVoiceStartDefault(1);
            cursorFrameDown();
        }
    }
}

s32 x3_axisStepToLimit(PlaneObject *planeObject);
void x3_doorFrameResetX(PlaneObject *planeObject);
void x3_doorRecordRead(s32 *doorWords, s32 doorIndex);

/* Per-frame step of the door frames: sets the three frame doors from the first door, advances slide phases 1 and 3 once
 * the axes reach their limits, and reads the door under the cursor. */
void x3_segmentFileSlideStep(void) {
    s32 recordWords[12];
    s32 phase;
    u8 selected;

    ((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[0].isLeftShifted = 0;
    ((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[1].isLeftShifted = 0;
    ((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[2].isLeftShifted = 0;
    ((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[x3_gSegmentFile[0].cursorFrame].isLeftShifted = 1;
    phase = x3_gSegmentFile[0].firstDoor;
    ((SegmentFileOther *)&x3_gSegmentFile)[0].unk_1F38[0] = phase;
    if (phase >= 15) {
        ((SegmentFileOther *)&x3_gSegmentFile)[0].unk_1F38[0] = phase - 15;
    }
    ((SegmentFileOther *)&x3_gSegmentFile)[0].unk_1F38[1] = phase + 1;
    if (phase + 1 >= 15) {
        ((SegmentFileOther *)&x3_gSegmentFile)[0].unk_1F38[1] = phase - 14;
    }
    ((SegmentFileOther *)&x3_gSegmentFile)[0].unk_1F38[2] = phase + 2;
    if (phase + 2 >= 15) {
        ((SegmentFileOther *)&x3_gSegmentFile)[0].unk_1F38[2] = phase - 13;
    }
    selected = ((SegmentFileOther *)&x3_gSegmentFile)[0].unk_1F38[x3_gSegmentFile[0].cursorFrame];
    x3_gSegmentFile[0].cursorDoor = selected;
    if ((s8)selected != x3_gSegmentFile[0].lastSelectedRecord) {
        x3_sineWavesReset();
    }
    x3_doorFrameLoadDoor(&((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[0],
                      ((SegmentFileOther *)&x3_gSegmentFile)[0].unk_1F38[0]);
    x3_doorFrameLoadDoor(&((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[1],
                      ((SegmentFileOther *)&x3_gSegmentFile)[0].unk_1F38[1]);
    x3_doorFrameLoadDoor(&((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[2],
                      ((SegmentFileOther *)&x3_gSegmentFile)[0].unk_1F38[2]);
    if (x3_gSegmentFile[0].slidePhase == 1) {
        if (x3_axisStepToLimit(&((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[0]) != 0) {
            if (x3_axisStepToLimit(&((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[1]) != 0) {
                if (x3_axisStepToLimit(&((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[2]) != 0) {
                    x3_gSegmentFile[0].slidePhase = 2;
                }
            }
        }
    }
    if (x3_gSegmentFile[0].slidePhase == 3) {
        if (x3_axisStepToLimit(&((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[0]) != 0) {
            if (x3_axisStepToLimit(&((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[1]) != 0) {
                if (x3_axisStepToLimit(&((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[2]) != 0) {
                    x3_gSegmentFile[0].slidePhase = 4;
                    x3_gSegmentFile[0].pollStatus = 2;
                }
            }
        }
    }
    x3_doorFrameResetX(&((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[0]);
    x3_doorFrameResetX(&((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[1]);
    x3_doorFrameResetX(&((SegmentFileOther *)&x3_gSegmentFile)[0].planeObjects[2]);
    x3_doorRecordRead(recordWords, x3_gSegmentFile[0].cursorDoor);
    ((SegmentFileOther *)&x3_gSegmentFile)[0].unk_1F8C = x3_gSegmentFile[0].cursorDoor;
    x3_gSegmentFile[0].sheetText = recordWords[5];
}

extern PlaneObject gDoorFrames[];
s32 x3_xglFontGetDepthIndex();
void x3_doorFrameDraw();
void x3_xglFontBindAtlas();
s32 x3_xglFontSetDepthIndex(s32 colorIndex);
u8 x3_sineWaveMidGet(void);
void x3_fontDrawRotatedSpriteU143(s16 *position, s32 mode, s32 width, s32 height);
void x3_doorFrameVeilDraw(PlaneObject *planeObject);
void x3_doorFrameBorderDraw(PlaneObject *planeObject);
extern f32 x3_gSegmentFilePanelPositions[];

/* Draws the door list (phase 1): the three door frames, the veils, the two scroll sprites and the glowing border of the
 * cursor frame. */
void x3_segmentFileListDraw(void) {
    s16 position[4];
    s32 stateMask;
    s32 colorIndex;

    stateMask = x3_xglFontGetStateMask();
    colorIndex = x3_xglFontGetDepthIndex();
    x3_doorFrameDraw(&gDoorFrames[0]);
    x3_doorFrameDraw(&((PlaneObjectView *)&gDoorFrames)[1]);
    x3_doorFrameDraw(&((PlaneObjectView *)&gDoorFrames)[2]);
    x3_xglFontFlush();
    x3_doorFrameVeilDraw(&gDoorFrames[0]);
    x3_doorFrameVeilDraw(&((PlaneObjectView *)&gDoorFrames)[1]);
    x3_doorFrameVeilDraw(&((PlaneObjectView *)&gDoorFrames)[2]);
    position[0] = ((s32)x3_gSegmentFilePanelPositions[0] << 4) + 28664;
    position[1] = ((s32)x3_gSegmentFilePanelPositions[1] << 4) + 29176;
    position[2] = ((s32)x3_gSegmentFilePanelPositions[2] << 4) + 28664;
    position[3] = ((s32)x3_gSegmentFilePanelPositions[3] << 4) + 29176;
    x3_xglFontBindAtlas();
    x3_xglFontSetDepthIndex(0x00FFFF02);
    x3_fontQueueColorState((s32)((((u64)(u8)x3_sineWaveMidGet()) << 24) | 0x00804848));
    x3_fontDrawRotatedSpriteU143(position, 0, 256, 256);
    x3_fontDrawRotatedSpriteU143(&position[2], 2, 256, 256);
    x3_fontQueueColorState(0x5A71802F);
    x3_doorFrameBorderDraw(&gDoorFrames[0]);
    x3_doorFrameBorderDraw(&((PlaneObjectView *)&gDoorFrames)[1]);
    x3_doorFrameBorderDraw(&((PlaneObjectView *)&gDoorFrames)[2]);
    x3_fontQueueColorState(stateMask);
    x3_xglFontSetDepthIndex(colorIndex);
}

/* Slide-in setup: the door frame target positions and the -49.9 start speeds, then slidePhase = 1. */
void x3_segmentFileSlideInStart(void) {
    f32 zero;

    x3_gSegmentFile[0].planeObjects[0].unk_20 = x3_gDoorFrameBasePositions[0] - 20.0f;
    x3_gSegmentFile[0].planeObjects[1].unk_20 = x3_gDoorFrameBasePositions[2];
    x3_gSegmentFile[0].planeObjects[2].unk_20 = x3_gDoorFrameBasePositions[4];
    x3_gSegmentFile[0].planeObjects[0].unk_24 = x3_gDoorFrameBasePositions[1];
    x3_gSegmentFile[0].planeObjects[1].unk_24 = x3_gDoorFrameBasePositions[3];
    x3_gSegmentFile[0].planeObjects[2].unk_24 = x3_gDoorFrameBasePositions[5];
    x3_gSegmentFile[0].planeObjects[0].unk_10 = -49.9f;
    zero = 0.0f;
    x3_gSegmentFile[0].planeObjects[1].unk_10 = -49.9f;
    x3_gSegmentFile[0].planeObjects[2].unk_10 = -49.9f;
    x3_gSegmentFile[0].planeObjects[2].unk_14 = zero;
    x3_gSegmentFile[0].planeObjects[1].unk_14 = zero;
    x3_gSegmentFile[0].planeObjects[0].unk_14 = zero;
    x3_gSegmentFile[0].slidePhase = 1;
}

/* Slide-out setup: the door frame target positions (the 520 / 49.9 layout values), then slidePhase = 3. */
void x3_segmentFileSlideOutStart(void) {
    f32 left;
    f32 top;
    f32 right;
    f32 y0;
    f32 y1;
    f32 y2;

    right = 520.0f;
    left = 49.9f;
    top = 0.0f;
    y0 = x3_gDoorFrameBasePositions[1];
    y1 = x3_gDoorFrameBasePositions[3];
    y2 = x3_gDoorFrameBasePositions[5];
    x3_gSegmentFile[0].planeObjects[0].unk_20 = right;
    x3_gSegmentFile[0].planeObjects[1].unk_20 = right;
    x3_gSegmentFile[0].planeObjects[0].unk_10 = left;
    x3_gSegmentFile[0].planeObjects[1].unk_10 = left;
    x3_gSegmentFile[0].planeObjects[2].unk_14 = top;
    x3_gSegmentFile[0].planeObjects[1].unk_14 = top;
    x3_gSegmentFile[0].planeObjects[2].unk_20 = right;
    x3_gSegmentFile[0].planeObjects[0].unk_24 = y0;
    x3_gSegmentFile[0].planeObjects[1].unk_24 = y1;
    x3_gSegmentFile[0].planeObjects[2].unk_24 = y2;
    x3_gSegmentFile[0].planeObjects[2].unk_10 = left;
    x3_gSegmentFile[0].planeObjects[0].unk_14 = top;
    x3_gSegmentFile[0].slidePhase = 3;
}

void x3_doorFrameInit();
void x3_doorFrameLoadDoor();
void x3_detailTextPanelInit();
void x3_doorCounterInit();

/* Detail view setup: initialises frame 0 with the door under the cursor, the detail text layout and the counter
 * strings, then sets pollStatus to 3. */
void x3_segmentFileDetailSetup(void) {
    PlaneObject *planeObject;
    SegmentFile *segmentFile;

    planeObject = gDoorFrames;
    segmentFile = CONTAINER_OF(planeObject, SegmentFile, planeObjects);
    x3_doorFrameInit(planeObject);
    segmentFile->planeObjects[0].isLeftShifted = 1;
    x3_doorFrameSetPosition(planeObject, x3_gDoorFrameBasePositions[0], x3_gDoorFrameBasePositions[1]);
    x3_doorFrameLoadDoor(planeObject, segmentFile->cursorDoor);
    x3_detailTextPanelInit();
    x3_doorCounterInit();
    segmentFile->pollStatus = 3;
}

void x3_detailDoorLoadBegin();
void x3_detailDoorLoadEnd();
void x3_doorRecordRead();

/* Loads the door under the cursor into frame 0 and keeps its record word 5 as the sheet text. */
void x3_segmentFileLoadCursorDoor(void) {
    PlaneObject *planeObject;
    SegmentFile *segmentFile;
    s32 doorWords[0xC];
    s32 sheetText;

    x3_detailDoorLoadBegin();
    planeObject = gDoorFrames;
    segmentFile = CONTAINER_OF(planeObject, SegmentFile, planeObjects);
    x3_doorFrameLoadDoor(planeObject, segmentFile->cursorDoor);
    x3_detailDoorLoadEnd();
    x3_doorRecordRead(doorWords, segmentFile->cursorDoor);
    sheetText = doorWords[7];
    segmentFile->sheetText = sheetText;
}

void x3_doorFrameDraw(PlaneObjectThird *planeObject);
void x3_detailTextPanelDraw(void);
void x3_doorCounterDraw(void);

/* Draws the detail view (phase 3): the door frame, the text panel, the counter panel and the two side sprites. */
s32 x3_segmentFileDetailDraw(void) {
    s16 position[4];
    s32 stateMask;
    s32 colorIndex;

    x3_doorFrameDraw(&x3_gSegmentFile[0].planeObjects[0]);
    x3_detailTextPanelDraw();
    x3_doorCounterDraw();
    stateMask = x3_xglFontGetStateMask();
    colorIndex = x3_xglFontGetDepthIndex();
    position[0] = (((s32)x3_gSegmentFilePanelPositions[4] << 4) + 28664);
    position[1] = (((s32)x3_gSegmentFilePanelPositions[5] << 4) + 29176);
    position[2] = (((s32)x3_gSegmentFilePanelPositions[6] << 4) + 28664);
    position[3] = (((s32)x3_gSegmentFilePanelPositions[7] << 4) + 29176);
    x3_xglFontBindAtlas();
    x3_xglFontSetDepthIndex(0x00FFFF02);
    x3_fontQueueColorState((s32)((((u64)(s32)(128 - x3_sineWaveMidGet())) << 24) | 0x00804848));
    x3_fontDrawRotatedSpriteU143(position, 3, 272, 272);
    x3_fontDrawRotatedSpriteU143(&position[2], 1, 272, 272);
    x3_fontQueueColorState(stateMask);
    return x3_xglFontSetDepthIndex(colorIndex);
}

/* Empty hook: nothing to do when a state object begins. */
void x3_segmentFileDoorLoadBegin(void) {}

/* Empty hook: nothing to do when a state object ends. */
void x3_segmentFileDoorLoadEnd(void) {}

s32 x3_njPlaneSetSize(s32 *, f32, f32);
void x3_njStringReset(void *string);
void x3_njStringSetTint(void *string, u64 colour);
s32 x3_njPlaneInit();

/* Initialises one door frame: its position, the five planes (origins and tints) and the three string blocks. */
void x3_doorFrameInit(PlaneObject *planeObject) {
    f32 zero;
    NjPlane *planeSlot0;
    NjPlane *planeSlot1;
    NjPlane *planeSlot2;
    NjPlane *planeSlot3;
    NjPlane *planeSlot4;
    u8 *stringA;
    u8 *stringB;
    u8 *stringC;

    planeSlot3 = &planeObject->planeSlots[3].plane;
    planeSlot0 = &planeObject->planeSlots[0].plane;
    planeSlot1 = &planeObject->planeSlots[1].plane;
    stringA = planeObject->strings[0];
    stringB = planeObject->strings[1];
    planeSlot2 = &planeObject->planeSlots[2].plane;
    zero = 0.0f;
    planeObject->positionY = zero;
    planeObject->positionX = zero;
    x3_njPlaneInit(planeSlot3);
    x3_njPlaneSetTint(planeSlot3, zero, zero, zero);
    x3_njPlaneSetSize(planeSlot3, 75.0f, 65.0f);
    planeSlot4 = &planeObject->planeSlots[4].plane;
    x3_njPlaneInit(planeSlot4);
    x3_njPlaneSetSize(planeSlot4, 71.0f, 61.0f);
    x3_njPlaneInit(planeSlot0);
    x3_njPlaneSetTint(planeSlot0, zero, zero, zero);
    x3_njPlaneSetSize(planeSlot0, 26.0f, 10.0f);
    x3_njPlaneInit(planeSlot1);
    x3_njPlaneSetTint(planeSlot1, zero, zero, zero);
    x3_njPlaneSetSize(planeSlot1, 26.0f, 10.0f);
    x3_njPlaneInit(planeSlot2);
    x3_njPlaneSetTint(planeSlot2, zero, zero, zero);
    x3_njPlaneSetSize(planeSlot2, 26.0f, 10.0f);
    x3_njStringReset(planeObject->strings[0]);
    x3_njStringSetTint(planeObject->strings[0], 0x80808080);
    x3_njStringSetZoom((NjString *)planeObject->strings[0], 0xF, 0xF);
    x3_njStringSetFlags((NjString *)planeObject->strings[0], 0xC);
    x3_njStringReset(planeObject->strings[1]);
    x3_njStringSetTint(planeObject->strings[1], 0x80808080);
    x3_njStringSetZoom((NjString *)planeObject->strings[1], 0xF, 0xF);
    x3_njStringSetFlags((NjString *)planeObject->strings[1], 0xC);
    stringC = planeObject->strings[2];
    x3_njStringReset(stringC);
    x3_njStringSetTint(stringC, 0x80808080);
    x3_njStringSetZoom((NjString *)stringC, 0xE, 0xE);
    x3_njStringSetFlags((NjString *)stringC, 0xC);
    planeObject->isLeftShifted = 0;
    planeObject->flags = 0;
}

/* Stores the position of a door frame. */
void x3_doorFrameSetPosition(PlaneObject *planeObject, f32 positionX, f32 positionY) {
    planeObject->positionX = positionX;
    planeObject->positionY = positionY;
}

extern unsigned char x3_gSegmentDoorStates[];

/* Loads one door into a door frame: its number, the two string limits and the three condition bits (reached, decoder
 * owned, prize owned). */
void x3_doorFrameLoadDoor(PlaneObject *planeObject, s32 doorIndex) {
    planeObject->cursorRow = x3_gSegmentFile[0].doors[doorIndex].doorNumber;
    x3_njStringSetLineText((NjString *)planeObject->strings[0], x3_gSegmentFile[0].doors[doorIndex].stringLimitA);
    x3_njStringSetLineText((NjString *)planeObject->strings[1], x3_gSegmentFile[0].doors[doorIndex].stringLimitB);
    planeObject->flags = 0;
    if (((s8 *)x3_gSegmentDoorStates)[doorIndex] != 0) {
        planeObject->flags = 1;
    }
    if (x3_gSegmentFile[0].doors[doorIndex].hasDecoder != 0) {
        planeObject->flags |= 2;
    }
    if (x3_gSegmentFile[0].doors[doorIndex].hasPrize != 0) {
        planeObject->flags |= 4;
    }
}

extern s32 gSegmentFileSlidePhase[];

/* Resets the X position of a door frame: the base X (minus 20 when it is the cursor frame) while gSegmentFileSlidePhase
 * is 2, then re-stores the position. */
void x3_doorFrameResetX(PlaneObject *planeObject) {
    if (gSegmentFileSlidePhase[0] == 2) {
        if (planeObject->isLeftShifted != 0) {
            x3_doorFrameSetPosition(planeObject, x3_gDoorFrameBasePositions[0] - 20.0f, planeObject->positionY);
        } else {
            x3_doorFrameSetPosition(planeObject, x3_gDoorFrameBasePositions[0], planeObject->positionY);
        }
    }
    x3_doorFrameSetPosition(planeObject, planeObject->positionX, planeObject->positionY);
}

extern s32 x3_gDoorMarkText[];

extern s32 x3_gDoorColonText[];

s32 x3_njPlaneDrawGlyph();

#define GS_COORD(v) ((((v) + 0x700) << 4) - 8)

s32 x3_xglFontDrawStringScaled(s32 startX, s32 startY, s8 *text, s32 scale);
s32 x3_xglFontDrawRightAligned16(s32 x, s32 y, s32 text, s32 size);
void x3_doorConditionMarkDraw(s32 cursorX, s32 cursorY, s32 selected);
void x3_njPlaneTintVectorSetRgba(void *frame, s32 a, s32 b, s32 c, s32 d);
void x3_xglDirectQueueLineScaled(u64 start, u64 end, void *frame);
s32 x3_itemNameByCategory(s32 a, s32 b);
void x3_xglDirectQueueAppendTextureTrans(s32 value);
void x3_njStringDraw(NjString *string);
s32 x3_njPlaneSetOffset(s32 *, f32, f32);
s32 x3_njPlaneSubmitGsRecords();

/* Draws one door frame: its box and rules, the name and caption texts, the condition marks, the three strings and the
 * planes. */
void x3_doorFrameDraw(PlaneObjectThird *planeObject) {
    s32 stateMask;
    s32 colorIndex;
    s32 x;
    s32 y;
    f32 yFloat;
    DoublewordVector4 start;
    DoublewordVector4 end;
    u8 color[16];
    s32 record[12];
    FontRect rect;

    x = planeObject->positionX;
    y = planeObject->positionY;
    stateMask = x3_xglFontGetStateMask();
    colorIndex = x3_xglFontGetDepthIndex();
    yFloat = y;
    rect.left = GS_COORD(x);
    rect.top = GS_COORD(y + 32);
    rect.right = GS_COORD(x + 431);
    rect.bottom = GS_COORD(y + 135);
    x3_fontQueueColorState(0x73221E1D);
    x3_xglFontDrawBoxBlend(&rect, 2, 0x73221E1D, 1);
    rect.left = GS_COORD(x + 4);
    rect.top = GS_COORD(y + 36);
    rect.right = GS_COORD(x + 216);
    rect.bottom = GS_COORD(y + 54);
    x3_fontQueueRectTwoColors(&rect, 0x803A2823, 0x803A2823, 0x101);
    rect.left = GS_COORD(x + 216);
    rect.right = GS_COORD(x + 428);
    x3_fontQueueRectTwoColors(&rect, 0x803A2823, 0x003A2823, 0x101);
    x3_njPlaneSetOffset(&planeObject->planeSlots[0].plane, x + 0x187, y + 0x2D);
    ((void (*)(NjPlane *))x3_njPlaneSubmitGsRecords)(&planeObject->planeSlots[0].plane);
    x3_njPlaneSetOffset(&planeObject->planeSlots[1].plane, x + 0x187, y + 0x3F);
    ((void (*)(NjPlane *))x3_njPlaneSubmitGsRecords)(&planeObject->planeSlots[1].plane);
    x3_njPlaneSetOffset(&planeObject->planeSlots[2].plane, x + 0x187, y + 0x51);
    x3_njPlaneSubmitGsRecords(&planeObject->planeSlots[2].plane);
    x3_njPlaneTintVectorSetRgba(color, 50, 55, 66, 128);
    start.vector.x = x + 107.0f;
    start.vector.y = end.vector.y = yFloat + 30.0f;
    end.vector.x = start.vector.x + 177.0f;
    x3_xglDirectQueueLineScaled(start.words[0], end.words[0], color);
    start.vector.x = x + 107.0f;
    start.vector.y = end.vector.y = yFloat + 62.0f;
    end.vector.x = start.vector.x + 177.0f;
    x3_xglDirectQueueLineScaled(start.words[0], end.words[0], color);
    start.vector.x = x + 107.0f;
    start.vector.y = end.vector.y = yFloat + 94.0f;
    end.vector.x = start.vector.x + 177.0f;
    x3_xglDirectQueueLineScaled(start.words[0], end.words[0], color);
    x3_xglFontBindAtlas();
    x3_fontQueueColorState(0x80562E2D);
    x3_xglFontDrawStringScaled(GS_COORD(x + 12) & 0xFFF8, GS_COORD(y + 38) & 0xFFF8, (s32)x3_gDoorMarkText, 16);
    x3_xglFontDrawStringScaled(GS_COORD(x + 107) & 0xFFFF, GS_COORD(y + 64) & 0xFFF8, x3_doorTextGet(5), 13);
    x3_xglFontDrawStringScaled(GS_COORD(x + 107) & 0xFFFF, GS_COORD(y + 96) & 0xFFF8, x3_doorTextGet(6), 13);
    x3_fontQueueColorState(0x80545934);
    x3_xglFontDrawStringScaled(GS_COORD(x + 300) & 0xFFFF, GS_COORD(y + 76) & 0xFFFF, x3_doorTextGet(7), 13);
    x3_xglFontDrawStringScaled(GS_COORD(x + 380) & 0xFFFF, GS_COORD(y + 76) & 0xFFFF, (s32)x3_gDoorColonText, 13);
    x3_xglFontDrawStringScaled(GS_COORD(x + 300) & 0xFFFF, GS_COORD(y + 94) & 0xFFFF, x3_doorTextGet(8), 13);
    x3_xglFontDrawStringScaled(GS_COORD(x + 380) & 0xFFFF, GS_COORD(y + 94) & 0xFFFF, (s32)x3_gDoorColonText, 13);
    x3_xglFontDrawStringScaled(GS_COORD(x + 300) & 0xFFFF, GS_COORD(y + 112) & 0xFFFF, x3_doorTextGet(6), 13);
    x3_xglFontDrawStringScaled(GS_COORD(x + 380) & 0xFFFF, GS_COORD(y + 112) & 0xFFFF, (s32)x3_gDoorColonText, 13);
    if (planeObject->flags == 7) {
        x3_fontQueueColorState(0x80865CFF);
        x3_xglFontDrawRightAligned16(GS_COORD(x + 419) & 0xFFF8, GS_COORD(y + 37) & 0xFFF8, x3_doorTextGet(11), 16);
        x3_doorConditionMarkDraw(x + 0x18B, y + 0x2F, 1);
        x3_doorConditionMarkDraw(x + 0x18B, y + 0x41, 1);
        x3_doorConditionMarkDraw(x + 0x18B, y + 0x53, 1);
    } else if (planeObject->flags == 0) {
        x3_fontQueueColorState(0x80AC5B5A);
        x3_xglFontDrawRightAligned16(GS_COORD(x + 419) & 0xFFF8, GS_COORD(y + 37) & 0xFFF8, x3_doorTextGet(9), 16);
    } else {
        if (planeObject->flags & 1) {
            x3_fontQueueColorState(0x80A8B369);
            x3_xglFontDrawRightAligned16(GS_COORD(x + 419) & 0xFFF8, GS_COORD(y + 37) & 0xFFF8, x3_doorTextGet(10), 16);
            x3_doorConditionMarkDraw(x + 0x18B, y + 0x2F, 0);
        }
        if (planeObject->flags & 2) {
            x3_fontQueueColorState(0x80A8B369);
            x3_xglFontDrawRightAligned16(GS_COORD(x + 419) & 0xFFF8, GS_COORD(y + 37) & 0xFFF8, x3_doorTextGet(10), 16);
            x3_doorConditionMarkDraw(x + 0x18B, y + 0x41, 0);
        }
        if (planeObject->flags & 4) {
            x3_fontQueueColorState(0x80A8B369);
            x3_xglFontDrawRightAligned16(GS_COORD(x + 419) & 0xFFF8, GS_COORD(y + 37) & 0xFFF8, x3_doorTextGet(10), 16);
            x3_doorConditionMarkDraw(x + 0x18B, y + 0x53, 0);
        }
    }
    x3_doorRecordRead(record, planeObject->cursorRow - 1);
    x3_njStringSetPosition((NjString *)planeObject->strings[0], x + 109, y + 42);
    if (planeObject->flags & 1) {
        x3_njStringSetLineText((NjString *)planeObject->strings[0], record[2]);
    } else {
        x3_njStringSetLineText((NjString *)planeObject->strings[0], x3_doorTextGet(9));
    }
    x3_njStringDraw((NjString *)planeObject->strings[0]);
    x3_njStringSetPosition((NjString *)planeObject->strings[1], x + 109, y + 74);
    if (planeObject->flags & 4) {
        x3_njStringSetLineText((NjString *)planeObject->strings[1], x3_itemNameByCategory(record[3], record[4]));
    } else {
        x3_njStringSetLineText((NjString *)planeObject->strings[1], x3_doorTextGet(9));
    }
    x3_njStringDraw((NjString *)planeObject->strings[1]);
    x3_njStringSetPosition((NjString *)planeObject->strings[2], x + 28, y + 3);
    x3_njStringSetLineText((NjString *)planeObject->strings[2], record[1]);
    x3_njStringDraw((NjString *)planeObject->strings[2]);
    x3_njPlaneSetOffset(&planeObject->planeSlots[3].plane, x + 13, y + 29);
    ((void (*)(NjPlane *))x3_njPlaneSubmitGsRecords)(&planeObject->planeSlots[3].plane);
    ((void (*)(NjPlane *, f32, f32))x3_njPlaneSetOffset)(&planeObject->planeSlots[4].plane, x + 15, y + 31);
    if (planeObject->flags & 1) {
        if (x3_gSegmentFile[0].loadState >= 2) {
            x3_xglDirectQueueAppendTextureTrans(x3_gSegmentFile[0].smallPoolBuffer);
            x3_njPlaneDrawGlyph(&planeObject->planeSlots[4].plane, planeObject->cursorRow - 1, 2);
        }
    } else {
        x3_xglFontBindAtlas();
        x3_fontQueueColorState(0x80545934);
        x3_xglFontDrawStringScaled(GS_COORD(x + 17) & 0xFFF8, GS_COORD(y + 87) & 0xFFF8, x3_doorTextGet(9), 13);
    }
    x3_fontQueueColorState(stateMask);
    x3_xglFontSetDepthIndex(colorIndex);
}

s32 x3_njPlaneSetTintWord();

/* Initialises the transform of a frame that is not under the cursor and submits its GS records (the dark veil). */
void x3_doorFrameVeilDraw(PlaneObject *planeObject) {
    s32 planeTransform[0x30];

    if (planeObject->isLeftShifted == 0) {
        x3_njPlaneInit(&planeTransform[0]);
        x3_njPlaneSetOffset(&planeTransform[0], planeObject->positionX, planeObject->positionY);
        x3_njPlaneSetSize(&planeTransform[0], 431.0f, 103.0f);
        x3_njPlaneSetTintWord(&planeTransform[0], 0x40000000);
        x3_njPlaneSubmitGsRecords(&planeTransform[0]);
    }
}

void x3_fontDrawPanelFrame(u16 *pos, s32 a, s32 b);

/* Draws the glowing border of the frame under the cursor (only when it is the cursor frame). */
void x3_doorFrameBorderDraw(PlaneObject *planeObject) {
    u16 queuePos[2];
    s32 savedStateMask;
    s32 savedColorIndex;

    savedStateMask = x3_xglFontGetStateMask();
    savedColorIndex = x3_xglFontGetDepthIndex();
    if (planeObject->isLeftShifted != 0) {
        /* kept: explicit x/y screen-coordinate formula; the fontGs helpers change the schedule. */
        queuePos[0] = ((s32)planeObject->positionX << 4) + 0x6FF8;
        queuePos[1] = ((s32)planeObject->positionY << 4) + 0x71F8;
        x3_fontQueueColorState((s32)((u64)(s32)(x3_sineWaveMidGet() + 64) << 24 | 0x71802F));
        x3_fontDrawPanelFrame(queuePos, 6896, 1648);
    }
    x3_fontQueueColorState(savedStateMask);
    x3_xglFontSetDepthIndex(savedColorIndex);
}

s32 x3_njPlaneSetLevel(s32 *, f32);
s32 x3_njPlaneSetMode();

/* Draws a cursor at (cursorX, cursorY); the selected cursor is tinted and its level follows sineWaveMidGet, the other
 * one fades with it. */
void x3_doorConditionMarkDraw(s32 cursorX, s32 cursorY, s32 selected) {
    s32 transformA[0x30];
    s32 transformB[0x30];
    int alphaB;
    int alphaA;
    u32 randomA;
    u32 randomB;
    x3_njPlaneInit(&transformB[0]);
    x3_njPlaneSetSize(&transformB[0], 18.0f, 6.0f);
    x3_njPlaneSetOffset(&transformB[0], cursorX, cursorY);
    x3_njPlaneInit(&transformA[0]);
    x3_njPlaneSetMode(&transformA[0], 0x20);
    x3_njPlaneSetSize(&transformA[0], 38.0f, 20.0f);
    x3_njPlaneSetOffset(&transformA[0], cursorX - 0xB, cursorY - 7);
    if (selected != 0) {
        x3_njPlaneSetTint(&transformA[0], 95.0f, 255.0f, 227.0f);
        randomA = x3_sineWaveMidGet();
        x3_njPlaneSetLevel(&transformA[0], 0x20 - (alphaA = (randomA >> 2) & 0xFF));
        x3_njPlaneDrawGlyph(&transformB[0], 0x1D, 0);
    } else {
        x3_njPlaneSetTint(&transformA[0], 128.0f, 137.0f, 249.0f);
        randomB = x3_sineWaveMidGet();
        alphaB = (randomB >> 2) & 0xFF;
        x3_njPlaneSetLevel(&transformA[0], 0x20 - alphaB);
        x3_njPlaneDrawGlyph(&transformB[0], 0x1E, 0);
    }
    x3_njPlaneDrawGlyph(&transformA[0], 0x1F, 0);
}

void x3_njStringResetWindow(NjString *string);

/* Sets up the text layout block: its string and its two planes, and the cached origins of the text panel. */
void x3_detailTextPanelInit(void) {
    NjString *string;
    NjPlane *planeA;
    NjPlane *planeB;

    string = &x3_gSegmentFile[0].textLayoutString;
    planeA = &x3_gSegmentFile[0].textLayoutPlaneA;
    planeB = &x3_gSegmentFile[0].textLayoutPlaneB;
    x3_njStringResetWindow(string);
    x3_njStringSetZoomB(string, 15, 15);
    x3_njStringSetFlagsB(string, 100);
    x3_njStringSetVisibleLineSpan(string, 5);
    x3_njPlaneInit(planeA);
    x3_njPlaneSetSize(planeA, 124.0f, 140.0f);
    x3_njPlaneSetTint(planeA, 0.0f, 0.0f, 0.0f);
    x3_njPlaneInit(planeB);
    ((void (*)(NjPlane *plane, f32 originX, f32 originY))x3_njPlaneSetSize)(planeB, 122.0f, 136.0f);
    x3_gSegmentFile[0].detailPanelOrigin[0] = 41.0f;
    x3_gSegmentFile[0].detailPanelOrigin[1] = 176.0f;
    x3_gSegmentFile[0].detailTitlePos[0] = 56.0f;
    x3_gSegmentFile[0].detailTitlePos[1] = 179.0f;
    x3_njStringSetPositionB(string, 55.0f, 194.0f);
}

/* Empty hook: nothing to do before a door is loaded. */
void x3_detailDoorLoadBegin(void) {}

/* Converts a screen X to the GS coordinate: x * 16 + 0x6FF8. */
static __inline__ s32 fontGsX(s32 x) {
    return x * 16 + 0x6FF8;
}

/* Converts a screen Y to the GS coordinate: y * 16 + 0x71F8. */
static __inline__ s32 fontGsY(s32 y) {
    return y * 16 + 0x71F8;
}

typedef struct Vec2F {
    f32 x;
    f32 y;
} Vec2F;

typedef union Vec2FBits {
    Vec2F pair;
    u64 bits;
} Vec2FBits;

/* Draws the detail text panel: its frame and rules, the title text and the long text of the door, and the large
 * picture. */
void x3_detailTextPanelDraw(void) {
    s32 i;
    s32 panelX;
    s32 panelY;
    s32 textX;
    s32 textY;
    Vec2F vecA;
    Vec2F vecB;
    FontRect box;
    u8 frameColor[16];
    s32 recordWords[12];
    u32 stateMask;
    u32 colorIndex;
    s32 titleValue;

    x3_doorRecordRead(recordWords, x3_gSegmentFile[0].cursorDoor);
    panelX = (s32)x3_gSegmentFile[0].detailPanelOrigin[0];
    panelY = (s32)x3_gSegmentFile[0].detailPanelOrigin[1];
    box.left = fontGsX(panelX);
    box.top = fontGsY(panelY);
    box.bottom = fontGsY(panelY + 137);
    box.right = fontGsX(panelX + 294);
    x3_fontQueueColorState(0x73221E1D);
    x3_xglFontDrawBoxBlend(&box, 2, 0x73221E1D, 1);
    x3_njPlaneTintVectorSetRgba(frameColor, 50, 55, 66, 128);
    for (i = 0; i < 6; i++) {
        vecA.x = x3_gSegmentFile[0].detailPanelOrigin[0] + 3.0f;
        vecB.y = x3_gSegmentFile[0].detailPanelOrigin[1] + 16.0f + (float)i * 22.0f;
        vecB.x = (x3_gSegmentFile[0].detailPanelOrigin[0] + 294.0f) - 3.0f;
        vecA.y = vecB.y;
        x3_xglDirectQueueLineScaled(((Vec2FBits *)&vecA)->bits, ((Vec2FBits *)&vecB)->bits, frameColor);
    }
    stateMask = x3_xglFontGetStateMask();
    colorIndex = x3_xglFontGetDepthIndex();
    x3_xglFontBindAtlas();
    x3_fontQueueColorState(0x80562E2D);
    titleValue = x3_doorTextGet(12);
    textX = (s32)x3_gSegmentFile[0].detailTitlePos[0];
    textY = (s32)x3_gSegmentFile[0].detailTitlePos[1];
    x3_xglFontDrawStringScaled(fontGsX(textX) & 0xfff8, fontGsY(textY) & 0xfff8, titleValue, 14);
    x3_fontQueueColorState(stateMask);
    ((void (*)(u32 index))x3_xglFontSetDepthIndex)(colorIndex);
    /* kept: the 16-bit word at +0x106 is past NjString's last named field (njString.h has none there). */
    *(s16 *)((u8 *)&x3_gSegmentFile[0].textLayoutString + 0x106) = -1;
    x3_njStringSetText(&x3_gSegmentFile[0].textLayoutString, recordWords[6]);
    x3_njStringDrawWindow(&x3_gSegmentFile[0].textLayoutString);
    x3_njPlaneSetOffset(&x3_gSegmentFile[0].textLayoutPlaneA, x3_gSegmentFile[0].detailPanelOrigin[0] + 307.0f,
                     x3_gSegmentFile[0].detailPanelOrigin[1]);
    x3_njPlaneSubmitGsRecords(&x3_gSegmentFile[0].textLayoutPlaneA);
    x3_njPlaneSetOffset(&x3_gSegmentFile[0].textLayoutPlaneB, x3_gSegmentFile[0].detailPanelOrigin[0] + 307.0f + 1.0f,
                     x3_gSegmentFile[0].detailPanelOrigin[1] + 2.0f);
    if (x3_gSegmentFile[0].loadState == 5) {
        x3_xglDirectQueueAppendTextureTrans(x3_gSegmentFile[0].largePoolBuffer);
        x3_njPlaneDrawGlyph(&x3_gSegmentFile[0].textLayoutPlaneB, x3_gSegmentFile[0].cursorDoor, 1);
    }
}

extern s32 x3_gDoorSlashText[];

/* Sets the layout origins and the three layout strings (title, counter and value). */
void x3_doorCounterInit(void) {
    f32 yOffset;

    x3_gSegmentFile[0].layoutX = 178.0f;
    x3_gSegmentFile[0].layoutY = 322.0f;
    x3_gSegmentFile[0].layoutMarginA = 233.0f;
    x3_gSegmentFile[0].layoutMarginB = 324.0f;
    yOffset = 18.0f;
    x3_njStringReset((NjString *)x3_gSegmentFile[0].layoutStrings[0]);
    x3_njStringSetFlags((NjString *)x3_gSegmentFile[0].layoutStrings[0], 524);
    x3_njStringSetTint((NjString *)x3_gSegmentFile[0].layoutStrings[0], 0x80808080u);
    x3_njStringSetPosition((NjString *)x3_gSegmentFile[0].layoutStrings[0], x3_gSegmentFile[0].layoutX + 71.0f,
                        x3_gSegmentFile[0].layoutY + yOffset);
    x3_njStringReset((NjString *)x3_gSegmentFile[0].layoutStrings[1]);
    x3_njStringSetFlags((NjString *)x3_gSegmentFile[0].layoutStrings[1], 12);
    x3_njStringSetTint((NjString *)x3_gSegmentFile[0].layoutStrings[1], 0x80808080u);
    x3_njStringSetPosition((NjString *)x3_gSegmentFile[0].layoutStrings[1], x3_gSegmentFile[0].layoutX + 74.0f,
                        x3_gSegmentFile[0].layoutY + yOffset);
    x3_njStringSetZoom((NjString *)x3_gSegmentFile[0].layoutStrings[1], 8, 16);
    x3_njStringSetLineText((NjString *)x3_gSegmentFile[0].layoutStrings[1], (s32)x3_gDoorSlashText);
    x3_njStringReset((NjString *)x3_gSegmentFile[0].layoutStrings[2]);
    x3_njStringSetFlags((NjString *)x3_gSegmentFile[0].layoutStrings[2], 12);
    x3_njStringSetTint((NjString *)x3_gSegmentFile[0].layoutStrings[2], 0x80808080u);
    x3_njStringSetPosition((NjString *)x3_gSegmentFile[0].layoutStrings[2], x3_gSegmentFile[0].layoutX + 84.0f,
                        x3_gSegmentFile[0].layoutY + yOffset);
    x3_njStringSetLineText((NjString *)x3_gSegmentFile[0].layoutStrings[2], x3_doorTextGet(14));
}

/* Empty hook: nothing to do after a door is loaded. */
void x3_detailDoorLoadEnd(void) {}

/* Draws the counter panel: its frame, the two rules, the title and the three counter strings. */
void x3_doorCounterDraw(void) {
    Vec2F vecA;
    Vec2F vecB;
    FontRect box;
    u8 frameColor[16];
    u32 stateMask;
    u32 colorIndex;
    s32 titleValue;
    s32 panelX;
    s32 panelY;
    s32 textX;
    s32 textY;

    panelX = (s32)x3_gSegmentFile[0].layoutX;
    panelY = (s32)x3_gSegmentFile[0].layoutY;
    box.left = fontGsX(panelX);
    box.top = fontGsY(panelY);
    box.bottom = fontGsY(panelY + 50);
    box.right = fontGsX(panelX + 156);
    x3_fontQueueColorState(0x73221E1D);
    x3_xglFontDrawBoxBlend(&box, 2, 0x73221E1D, 1);
    x3_njPlaneTintVectorSetRgba(frameColor, 50, 55, 66, 128);
    vecA.x = x3_gSegmentFile[0].layoutX + 3.0f;
    vecB.y = x3_gSegmentFile[0].layoutY + 17.0f;
    vecB.x = (x3_gSegmentFile[0].layoutX + 156.0f) - 3.0f;
    vecA.y = vecB.y;
    x3_xglDirectQueueLineScaled(((Vec2FBits *)&vecA)->bits, ((Vec2FBits *)&vecB)->bits, frameColor);
    vecB.y = x3_gSegmentFile[0].layoutY + 39.0f;
    vecA.y = x3_gSegmentFile[0].layoutY + 39.0f;
    x3_xglDirectQueueLineScaled(((Vec2FBits *)&vecA)->bits, ((Vec2FBits *)&vecB)->bits, frameColor);
    stateMask = x3_xglFontGetStateMask();
    colorIndex = x3_xglFontGetDepthIndex();
    x3_xglFontBindAtlas();
    x3_fontQueueColorState(0x80562E2D);
    titleValue = x3_doorTextGet(13);
    textX = (s32)x3_gSegmentFile[0].layoutMarginA;
    textY = (s32)x3_gSegmentFile[0].layoutMarginB;
    x3_xglFontDrawStringScaled(fontGsX(textX) & 0xfff8, fontGsY(textY) & 0xfff8, titleValue, 16);
    x3_fontQueueColorState(stateMask);
    x3_xglFontSetDepthIndex(colorIndex);
    x3_njStringDrawNumber((NjString *)x3_gSegmentFile[0].layoutStrings[0], x3_gSegmentFile[0].cursorDoor + 1);
    x3_njStringDraw((NjString *)x3_gSegmentFile[0].layoutStrings[1]);
    x3_njStringDraw((NjString *)x3_gSegmentFile[0].layoutStrings[2]);
}

/* Zeroes the 15 door state bytes (indexes 0 to 14). */
void x3_doorStatesClear(void) {
    s32 i;
    u8 *cursor;
    unsigned char *doorStateBytes;
    doorStateBytes = x3_gSegmentDoorStates;
    cursor = doorStateBytes + 0xE;
    for (i = 0; i < 15; i++) {
        *cursor = 0;
        cursor -= 1;
    }
}

/* Stores the state byte of a door. */
void x3_doorStateSet(s32 doorIndex, s32 state) {
    x3_gSegmentDoorStates[doorIndex] = state;
}

/* Returns the state byte of a door. */
s8 x3_doorStateGet(s32 doorIndex) {
    return x3_gSegmentDoorStates[doorIndex];
}

/* Zeroes the decoder-owned flag of all 15 doors. */
void x3_doorDecoderFlagsClear(void) {
    s32 i;
    SegmentFile *segmentFile;
    u8 *cursor;
    segmentFile = x3_gSegmentFile;
    cursor = &segmentFile->doors[14].hasDecoder;
    for (i = 0; i < 15; i++) {
        *cursor = 0;
        cursor -= sizeof(SegmentDoor);
    }
}

extern s8 gSegmentDoorDecoderFlags[];

/* Stores the decoder-owned flag of door doorIndex. */
void x3_doorDecoderFlagSet(s32 doorIndex, s32 flagValue) {
    gSegmentDoorDecoderFlags[doorIndex * 0x10] = flagValue;
}

/* Returns the decoder-owned flag of door doorIndex. */
s8 x3_doorDecoderFlagGet(s32 doorIndex) {
    return gSegmentDoorDecoderFlags[doorIndex * 0x10];
}

/* Zeroes the prize-owned flag of all 15 doors. */
void x3_doorPrizeFlagsClear(void) {
    s32 i;
    SegmentFile *segmentFile;
    u8 *cursor;
    segmentFile = x3_gSegmentFile;
    cursor = &segmentFile->doors[14].hasPrize;
    for (i = 0; i < 15; i++) {
        *cursor = 0;
        cursor -= sizeof(SegmentDoor);
    }
}

extern s8 gSegmentDoorPrizeFlags[];

/* Stores the prize-owned flag of door doorIndex. */
void x3_doorPrizeFlagSet(s32 doorIndex, s32 flagValue) {
    gSegmentDoorPrizeFlags[doorIndex * 0x10] = flagValue;
}

/* Returns the prize-owned flag of door doorIndex. */
s8 x3_doorPrizeFlagGet(s32 doorIndex) {
    return gSegmentDoorPrizeFlags[doorIndex * 0x10];
}

void x3_doorStatesClear();
void x3_doorDecoderFlagsClear();
void x3_doorPrizeFlagsClear();

/* Clears the door state bytes and the decoder and prize flags of all doors. */
void x3_doorFlagsClearAll(void) {
    x3_doorStatesClear();
    x3_doorDecoderFlagsClear();
    x3_doorPrizeFlagsClear();
}

/* Zeroes the first 15 door state bytes. */
void x3_doorStatesReset(void) {
    memset(x3_gSegmentDoorStates, 0, 0xF);
}

s32 x3_partyOwnsItem(s32, s32);

/* Refreshes the 15 doors from the door table: the decoder and prize flags (item ownership) and the completion bits of
 * gDatabaseEntryFlags[0]. */
void x3_doorFlagsRefresh(void) {
    s32 doorWords[12];
    s32 i;
    s32 nextIndex;
    s32 recordOffset;
    SegmentFile *segmentFile;
    SegmentDoor *record;

    segmentFile = x3_gSegmentFile;
    for (i = 0; i < 15; i = nextIndex) {
        nextIndex = i + 1;
        x3_doorRecordRead(doorWords, i);
        recordOffset = i * 16 + 0x1870;
        record = (SegmentDoor *)(recordOffset + (int)segmentFile);
        record->doorNumber = nextIndex;
        if (x3_partyOwnsItem(8, i + 5) != 0) {
            record->hasDecoder = 1;
        } else {
            record->hasDecoder = 0;
        }
        /* kept: the hasPrize byte is addressed from segmentFile + i * 16 (+0x187D); the record pointer form changes
         * codegen. */
        if (x3_partyOwnsItem(doorWords[3], doorWords[4]) != 0) {
            ((s8 *)segmentFile + i * 16)[0x187D] = 1;
        } else {
            ((s8 *)segmentFile + i * 16)[0x187D] = 0;
        }
    }
    if (x3_completeDoorsBuild() != 0) {
        if (!(x3_gDatabaseEntryFlags[0] & 0x10)) {
            x3_gDatabaseEntryFlags[0] = x3_gDatabaseEntryFlags[0] | 0x18;
        }
    }
}

/* Lists the doors whose three conditions are met (reached, decoder owned, prize owned); returns 1 when all 15 are
 * listed. */
s32 x3_completeDoorsBuild(void) {
    s32 i;
    s32 count;
    s32 recordOffset;
    s32 *listCursor;
    SegmentFile *completeCountScreen;
    s32 *screenWords;

    screenWords = &x3_gSegmentFile[0].unk_04;
    listCursor = screenWords + 2000;
    completeCountScreen = (SegmentFile *)(screenWords - 1);
    count = 0;
    for (i = 0, recordOffset = 0x1870; i < 15; i++, recordOffset += 16) {
        SegmentFile *screen = x3_gSegmentFile;

        if ((s8)x3_gSegmentDoorStates[i] != 0 && ((SegmentDoor *)(recordOffset + (int)screen))->hasDecoder != 0 &&
            ((SegmentDoor *)(recordOffset + (int)screen))->hasPrize != 0) {
            *listCursor++ = i;
            count++;
        }
        completeCountScreen->completeCount = count;
    }
    return x3_gSegmentFile[0].completeCount == 15;
}

static unsigned char gSegmentDoorTable[10240];
void x3_xglCdWaitQueueDrain();
void x3_xcBlockClear(void *block);

/* Requests the door table load (key 0x09000009) into gSegmentDoorTable and waits for the CD queue to drain. */
void x3_doorTableLoad(void) {
    XcLoadCommand packet;

    x3_xcBlockClear(&packet);
    packet.key = 0x09000009;
    packet.buffer = gSegmentDoorTable;
    x3_xcLoadFile(&packet);
    x3_xglCdWaitQueueDrain(0, 0, 0);
}

s32 x3_tableGetWord();
s32 x3_tableResolveEntry();

/* Reads the door record doorIndex (12 words per record) into doorWords: words 1, 2 and 5 to 8 through tableResolveEntry
 * and words 3 and 4 through tableGetWord. */
void x3_doorRecordRead(s32 *doorWords, s32 doorIndex) {
    u8 *doorTable;
    s32 recordWordOffset;

    doorTable = &gSegmentDoorTable[x3_tableGetWord(gSegmentDoorTable, 1)];
    recordWordOffset = doorIndex * 0xC;
    doorWords[1] = x3_tableResolveEntry(doorTable, recordWordOffset + 1);
    doorWords[2] = x3_tableResolveEntry(doorTable, recordWordOffset + 2);
    doorWords[3] = x3_tableGetWord(doorTable, recordWordOffset + 3);
    doorWords[4] = x3_tableGetWord(doorTable, recordWordOffset + 4);
    doorWords[5] = x3_tableResolveEntry(doorTable, recordWordOffset + 5);
    doorWords[6] = x3_tableResolveEntry(doorTable, recordWordOffset + 6);
    doorWords[7] = x3_tableResolveEntry(doorTable, recordWordOffset + 7);
    doorWords[8] = x3_tableResolveEntry(doorTable, recordWordOffset + 8);
}

/* Returns text subtableIndex of the sub-table the door table header (word 3) points to. */
s32 x3_doorTextGet(s32 subtableIndex) {
    s32 subtableOffset;
    subtableOffset = x3_tableGetWord(gSegmentDoorTable, 3);
    return x3_tableResolveEntry(&gSegmentDoorTable[subtableOffset], subtableIndex);
}

/* Circle on the list: plays system sound 2 for a complete door, selects it in the list of complete doors and starts the
 * slide out. */
void x3_completeDoorSelect(void) {
    s32 i;
    s8 selectedIndex;
    SegmentFile *screen;

    screen = &x3_gSegmentFile[0];

    if (screen->pollStatus == 1) {
        if (screen->planeObjects[screen->cursorFrame].flags == 7) {
            x3_seVoiceStartDefault(2);
            x3_segmentFileSlideOutStart();
            selectedIndex = screen->cursorDoor;
            if (screen->completeDoors[0] == selectedIndex) {
                screen->completeSlot = 0;
            } else {
                i = 0;
            scanCompleteDoors:
                i++;
                if (i < 15) {
                    if (x3_gSegmentFile[0].completeDoors[i] == x3_gSegmentFile[0].cursorDoor) {
                        x3_gSegmentFile[0].completeSlot = i;
                        return;
                    }
                    goto scanCompleteDoors;
                }
            }
        } else {
            return x3_seVoiceStartDefault(3);
        }
    }
}

/* Plays system sound 6 and returns 1 while pollStatus is 1; a pollStatus of 3 is reset to 0. */
s32 x3_segmentFileCrossPressed(void) {
    x3_seVoiceStartDefault(6);
    if (x3_gSegmentFile[0].pollStatus == 1) {
        return 1;
    }
    if (x3_gSegmentFile[0].pollStatus == 3) {
        x3_gSegmentFile[0].pollStatus = 0;
    }
    return 0;
}

/* R1 in the detail view: steps to the next complete door (wrapping after the last one). */
void x3_completeDoorNext(void) {
    MenuPadView *status;

    status = x3_menuPadGet();
    if (status->repeated & 8) {
        if (x3_gSegmentFile[0].pollStatus == 3) {
            if (x3_gSegmentFile[0].completeSlot == x3_gSegmentFile[0].completeCount - 1) {
                status = x3_menuPadGet();
                if (status->directionPressed & 8) {
                    x3_seVoiceStartDefault(1);
                    x3_gSegmentFile[0].completeSlot = 0;
                }
            } else {
                x3_seVoiceStartDefault(1);
                x3_gSegmentFile[0].completeSlot = x3_gSegmentFile[0].completeSlot + 1;
                if (x3_gSegmentFile[0].completeCount - 1 < x3_gSegmentFile[0].completeSlot) {
                    x3_gSegmentFile[0].completeSlot = x3_gSegmentFile[0].completeCount - 1;
                }
            }
            x3_gSegmentFile[0].cursorDoor = x3_gSegmentFile[0].completeDoors[x3_gSegmentFile[0].completeSlot];
        }
    }
}

/* L1 in the detail view: steps to the previous complete door (wrapping before the first one). */
void x3_completeDoorPrevious(void) {
    MenuPadView *status;

    status = x3_menuPadGet();
    if (status->repeated & 4) {
        if (x3_gSegmentFile[0].pollStatus == 3) {
            if (x3_gSegmentFile[0].completeSlot == 0) {
                status = x3_menuPadGet();
                if (status->directionPressed & 4) {
                    x3_seVoiceStartDefault(1);
                    x3_gSegmentFile[0].completeSlot = x3_gSegmentFile[0].completeCount - 1;
                }
            } else {
                x3_seVoiceStartDefault(1);
                x3_gSegmentFile[0].completeSlot = x3_gSegmentFile[0].completeSlot - 1;
                if (x3_gSegmentFile[0].completeSlot < 0) {
                    x3_gSegmentFile[0].completeSlot = 0;
                }
            }
            x3_gSegmentFile[0].cursorDoor = x3_gSegmentFile[0].completeDoors[x3_gSegmentFile[0].completeSlot];
        }
    }
}

typedef struct PictureLoadStep PictureLoadStep;

struct PictureLoadStep {
    s32 state;
    u8 unk_04[0xC];
    PictureLoadStep *next;
};

void x3_doorPicturesLoadStart(void);

/* Completion callback of the picture loads: moves the load state on (1 -> 2 starts the large picture load, 3 -> 4 ->
 * 5). */
void x3_pictureLoadCallback(PictureLoadStep *loadStep) {
    s32 stepState;

    loadStep = loadStep->next;
    stepState = loadStep->state;
    if (stepState == 1) {
        loadStep->state = 2;
        stepState = 2;
    }
    if (stepState == 3) {
        loadStep->state = 4;
        stepState = 4;
    }
    switch (stepState) {
    case 2: x3_doorPicturesLoadStart(); break;
    case 4: loadStep->state = 5; break;
    }
}

/* Starts the small door icon load (key 0x09010007); the load state goes to 1. */
void x3_doorIconsLoadStart(void) {
    XcLoadCommand command;

    x3_gSegmentFile[0].loadState = 1;
    x3_xcBlockClear(&command);
    command.key = 0x09010007;
    command.buffer = (void *)x3_gSegmentFile[0].smallPoolBuffer;
    command.completionCallback = x3_pictureLoadCallback;
    command.callbackParam = &x3_gSegmentFile[0].loadState;
    x3_xcLoadFile(&command);
}

/* Starts the large door picture load (key 0x09010006); the load state goes to 3. */
void x3_doorPicturesLoadStart(void) {
    XcLoadCommand command;

    x3_gSegmentFile[0].loadState = 3;
    x3_xcBlockClear(&command);
    command.key = 0x09010006;
    command.buffer = (void *)x3_gSegmentFile[0].largePoolBuffer;
    command.completionCallback = x3_pictureLoadCallback;
    command.callbackParam = &x3_gSegmentFile[0].loadState;
    x3_xcLoadFile(&command);
}

s32 x3_noticeBoxInit();
s32 x3_noticeBoxLayout();
s32 x3_noticeBoxSetTitle();
s32 x3_noticeBoxDraw();

/* Builds and draws the completion notice box from door table texts 0xF (title) and 0x10 (body). */
void x3_segmentFileNoticeDraw(void) {
    s32 refreshBuffer[0xAC];

    x3_noticeBoxInit(&refreshBuffer[0]);
    x3_noticeBoxSetTitle(&refreshBuffer[0], x3_doorTextGet(0xF));
    x3_noticeBoxLayout(&refreshBuffer[0], x3_doorTextGet(0x10));
    x3_noticeBoxDraw(&refreshBuffer[0]);
}

extern const s32 x3_gSegmentDoorPrizePairs[30];

/* Counts the doors that are reached, have their decoder and whose prize pair of gSegmentDoorPrizePairs is owned. No
 * caller. */
s32 x3_doorsPrizeOwnedCount(void) {
    s32 count = 0;
    s32 index = 0;

    index = count;
    for (; index < 15; index++) {
        if ((s8)x3_gSegmentDoorStates[index] > 0) {
            if (x3_partyOwnsItem(8, index + 5) != 0) {
                if (x3_partyOwnsItem(x3_gSegmentDoorPrizePairs[2 * index], x3_gSegmentDoorPrizePairs[2 * index + 1]) != 0) {
                    count++;
                }
            }
        }
    }
    return count;
}

SegmentFile x3_gSegmentFile[1];
/* .data of this file (0x403AB0-0x403B00): the door frame base positions and the door state bytes. */
/* The native method names (njPlane.c's .rodata holds the strings) and the three tables of scriptRegisterNatives. */
extern const char x3_gGetCompleteMethodName[];
extern const char x3_gGetAddrOnMethodName[];
extern const char x3_gAddrOnMethodName[];
extern const char x3_gSetFlagMethodName[];
int x3_sbNativeSegAddrOn();
int x3_sbNativeModelViewerSetFlag();
int x3_sbNativeSegGetAddrOn();
int x3_sbNativeSegGetComplete();
int x3_sbNativeDatabaseSetFlag();
int x3_sbNativeDatabaseGetComplete();

SbNativeMethod x3_segmentFileNativeTable[] = {
    {x3_gAddrOnMethodName, x3_sbNativeSegAddrOn, 2},
    {x3_gGetAddrOnMethodName, x3_sbNativeSegGetAddrOn, 1},
    {x3_gGetCompleteMethodName, x3_sbNativeSegGetComplete, 0},
    {0, 0, 0},
};

SbNativeMethod x3_databaseNativeTable[] = {
    {x3_gSetFlagMethodName, x3_sbNativeDatabaseSetFlag, 2},
    {x3_gGetCompleteMethodName, x3_sbNativeDatabaseGetComplete, 0},
    {0, 0, 0},
};

SbNativeMethod x3_modelViewerNativeTable[] = {
    {x3_gSetFlagMethodName, x3_sbNativeModelViewerSetFlag, 2},
    {0, 0, 0},
};

f32 x3_gDoorFrameBasePositions[8] = {41.0f, 63.0f, 41.0f, 166.0f, 41.0f, 269.0f, 0.0f, 0.0f};

f32 x3_gSegmentFilePanelPositions[8] = {248.0f, 45.0f, 248.0f, 373.0f, 15.0f, 181.0f, 480.0f, 181.0f};

unsigned char x3_gSegmentDoorStates[16] = {0};

/* .sdata of this file (0x550F10-0x550F28): the single-character strings of doorFrameDraw and doorCounterInit. */
s32 x3_gDoorMarkText[1] = {42};

s32 x3_gDoorColonText[1] = {58};

s32 x3_gDoorSlashText[1] = {47};

/* .rodata of this file (0x53DC38-0x53DCB0): the (category, id) prize pairs of doorsPrizeOwnedCount. */
const s32 x3_gSegmentDoorPrizePairs[30] = {3,   10, 5, 16, 8, 4, 1,   56, 8, 2, 8,   3, 3,   32, 3,
                                        109, 8,  1, 2,  6, 3, 119, 1,  7, 3, 108, 3, 120, 1,  18};
