#include "common.h"
#include "shared.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "main/runtime.h"
#include "main/gameLoop.h"
#include "main/xc_decode.h"
#include "main/databaseContext.h"
#include "main/njString.h"
#include "main/njPlane.h"
#include "main/listFrame.h"
#include "main/planeHost.h"
#include "main/fontQueue.h"
#include "main/xglFontDraw.h"
#include "main/xgl_font.h"
#include "main/xgl_pad.h"
#include "main/menuStatusWindows.h"
#include "main/menuPad.h"
#include "main/sineWaves.h"
#include "main/xglDirectQueueRecords.h"
#include "main/xglCdReadQueue.h"
#include "main/poolBlock.h"
#include "main/xenoActor.h"
#include "main/xeno_actor_motion.h"
#include "main/sefEffectRuntime.h"
#include "main/srs.h"
#include "main/sv_get_image_item.h"
#include "main/nml_model_set.h"
#include "main/m_math.h"
#include "main/xgl_2.h"
#include "main/modelViewer.h"
#include "main/playerSpawner.h"
#include "ov04/main_calls.h"
#include "main/listCursor.h"

/* .rodata: read by modelViewerCameraInit and modelViewerEnter. */
const float x3_modelViewerTransformFactors[4] = {0.0f, 0.200000003f, 7.0f, 1.0f};

const char x3_modelViewerWallJpgName[16] = "wall.jpg";

/* The bit of the game loop flags that is cleared while the model viewer runs and set again when it is left. */
#define MODEL_VIEWER_LOOP_FLAG 0x400

/* The three lists of models (characters, machines and enemies), the records each of them can hold and the rows of the
 * list window. */
#define MODEL_LIST_COUNT 3
#define MODEL_LIST_CAPACITY 100
#define MODEL_LIST_ROWS 15

/* Key of the file that holds the texts (MVtext.bin) and of the backdrop picture (wall.jpg), and the size of the texts
 * buffer. */
#define MODEL_TEXT_FILE_KEY 0x0900000B
#define MODEL_WALL_FILE_KEY 0x0900000C
#define MODEL_TEXT_FILE_SIZE 0xC800

/* The backdrop picture is 512 by 448 pixels of four bytes. */
#define MODEL_WALL_WIDTH 0x200
#define MODEL_WALL_HEIGHT 0x1C0
#define MODEL_WALL_BYTES 0xE0000

/* Model key table at gModelViewerKeyTable: rows of five words (model key, motion key, face key, distance factor, base
 * Y); a zero key ends the table. The two factors are floats stored as their bit patterns. */
#define MODEL_KEY_ROW_WORDS 5
extern u32 x3_gModelViewerKeyTable[];

/* Reads the float stored in word wordIndex of a row of the model key table. */
static float modelKeyRowFloat(const u32 *row, s32 wordIndex) {
    float value;

    memcpy(&value, &row[wordIndex], sizeof(value));
    return value;
}

/* Finds the row of the model key table gModelViewerKeyTable whose model key is key; returns the zero-key terminator row
 * when none matches. */
u32 *x3_modelViewerFindKeyRow(s32 key) {
    s32 row = 0;

    while (x3_gModelViewerKeyTable[row * MODEL_KEY_ROW_WORDS] != 0 &&
           (u32)key != x3_gModelViewerKeyTable[row * MODEL_KEY_ROW_WORDS]) {
        row++;
    }
    return &x3_gModelViewerKeyTable[row * MODEL_KEY_ROW_WORDS];
}

extern unsigned int x3_gModelViewerFaceModels[];

/* Returns 1 when id is in gModelViewerFaceModels, the zero-terminated list of the models that have their own face
 * motion. */
int x3_modelViewerHasFaceMotion(unsigned int id) {
    int found;
    int index;

    found = 0;
    for (index = 0; x3_gModelViewerFaceModels[index] != 0; index++) {
        if (id == x3_gModelViewerFaceModels[index]) {
            found = 1;
            break;
        }
    }
    return found;
}

/* The list cursor of listCursor.c: a window of visible rows over a list, with the cursor row inside the window. */

/* The menu pad snapshot of menuPad.c: the pad masks of the frame and the two sticks. */
typedef struct ModelViewerPad {
    u16 held;
    u16 pressed;
    u16 repeated;
    u16 previousPressed;
    u16 groupPressed;
    u16 groupRepeated;
    s8 rightStickX;
    s8 rightStickY;
    s8 leftStickX;
    s8 leftStickY;
} ModelViewerPad;

ModelViewerPad *x3_menuPadGet(void);

/* The window API of njString.c and the counter of lines of a text. */
void x3_njStringResetWindow(NjString *string);
void x3_njStringDrawWindow(NjString *string);
s32 x3_njStringCountLines(unsigned char *text);

/* Parses an effect file name into an effect key, and the vector helpers of xgl_2.c. */
s32 x3_srsParseEffectFileName(char *fileName);
void x3_xglVectorInner(float *dotProduct, const Vector4 *left, const Vector4 *right);

void x3_sefResetEffectSystem(void);
void x3_sefSetSceneMode(s32 sceneMode);
void x3_sefFrameUpdate(void);
void x3_XenoActorReleaseAll(void);
void x3_pxyEnableFlag800000(void);
void x3_cfeDirectionFromAngles(float *direction, const float *angles);
void x3_sdvStoreValue(s32 storedValue);
XglCamera *x3_xglStudioGetActiveCamera(void);
s32 x3_partyOwnsItem(s32 category, s32 itemId);

/* A model record of MVtext.bin read into real members: 48 bytes of twelve words on the disc, of which the words 1 to
 * 8 are read. The two texts are resolved to pointers. */
typedef struct ModelRecord {
    u8 tag[4];               /* word 0: "MVD" and one more byte */
    s32 flagIndex;           /* word 1: index of the seen flag of the model */
    s32 number;              /* word 2: the model number of the header strip */
    const char *name;        /* word 3 */
    const char *description; /* word 4 */
    s32 mode;                /* word 5: the threshold, 512 asks for an item */
    s32 key;                 /* word 6: the model key */
    s32 category;            /* word 7: item category for the threshold 512 */
    s32 itemId;              /* word 8: item number for the threshold 512 */
} ModelRecord;

/* Bytes of a model record on the disc and the threshold that asks for an item. */
#define MODEL_RECORD_BYTES 48
#define MODEL_RECORD_ITEM_MODE 512

/* The state of the model viewer: the list window with its fifteen name strings, the description window, the cursor of
 * the model lists, the lists of record numbers, the files and the model that is shown, the camera of the viewer and
 * the saved studio camera. */
typedef struct ModelViewerState {
    LinedPanel listPlane;
    NjString slotText[MODEL_LIST_ROWS];
    LinedPanel sidePlane;
    NjString descriptionText;
    ListCursor modelCursor;
    s32 cursorRow; /* the row, the position and the window start of the cursor, copied every frame */
    s32 cursorPosition;
    s32 cursorWindowStart;
    s32 shownPosition;                                       /* the position of the model that is shown or loading */
    s32 slotRow;                                             /* the model list that is open */
    s32 listEntries[MODEL_LIST_COUNT * MODEL_LIST_CAPACITY]; /* record numbers kept per list, -1 for none */
    s32 recordCounts[MODEL_LIST_COUNT];
    s32 currentNumber; /* the number and the name of the model shown in the header strip */
    const char *currentName;
    void *textFile;  /* MVtext.bin */
    s32 titlesShown; /* the help panels are shown */
    XenoActor *modelActor;
    void *modelPack;      /* 0x190000 bytes for the model pack */
    void *motionPack;     /* 0x214000 bytes for the motion pack */
    void *effectResource; /* the effect file of the motion pack */
    void *facePack;       /* 0x7800 bytes for the face motion */
    s32 modelKey;         /* the model key of the record that is shown */
    s32 motionKey;
    s32 faceKey;
    s32 motionRequested;
    s32 motionApplied;
    s32 motionStep;
    Vector4 bounds; /* the extent of the model */
    float modelHeight;
    float modelOffset; /* distance factor of the key row */
    float modelBaseY;
    s32 hasFaceMotion;
    s32 motionIsFile;  /* the motion key names a file of jpg\ and not a motion pack */
    void *wallPicture; /* the decoded backdrop */
    ImageUploadRequest wallUpload;
    XglCamera *activeCamera;
    float stickScale;   /* camera units per unit of stick */
    float distance;     /* distance of the camera to the model */
    float heightOffset; /* height of the camera */
    float startDistance;
    Vector4 zeroVector;
    XglCamera savedCamera;
    XcLoadCommand loadCommand;
    s32 loadStage; /* 0 nothing, 1 model, 2 face, 3 motion, 4 everything loaded */
    s32 started;
    s32 ready;
    float scaleRatio;
    float transform[3];
    s32 savedArg; /* the progress value that unlocks models */
    XglLightSet light;
} ModelViewerState;

static ModelViewerState gViewer;

/* The kept record counts of the three lists, read by modelViewerListCountGet. */
extern s32 x3_gModelViewerListCounts[];

/* Returns the model viewer status word: 1 while a model is ready to show. */
s32 x3_modelViewerStatusGet(void) {
    return gViewer.ready;
}

void x3_modelViewerTextFileOpen(void);
void x3_modelViewerBuffersAlloc(void);
void x3_modelViewerRecordsCount(void);
void x3_modelViewerBuildLists(void);

/* Resets the model viewer state, loads MVtext.bin, starts the wall.jpg JPEG decode and builds the three model lists.
 * The result carries no information. */
s32 x3_modelViewerEnter(s32 savedArg) {
    JpegDecodeRequest wallRequest;

    memset(&gViewer, 0, sizeof(gViewer));
    GAME_LOOP_BLOCK->loopFlags &= ~MODEL_VIEWER_LOOP_FLAG;
    x3_modelViewerTextFileOpen();
    x3_modelViewerBuffersAlloc();
    gViewer.wallPicture = x3_poolBlockAlloc(MODEL_WALL_BYTES);
    wallRequest.fileName = x3_modelViewerWallJpgName;
    wallRequest.decoderSource = MODEL_WALL_FILE_KEY;
    wallRequest.imageDestination = gViewer.wallPicture;
    wallRequest.width = MODEL_WALL_WIDTH;
    wallRequest.height = MODEL_WALL_HEIGHT;
    x3_xglJpegLoadDecode(&wallRequest);
    gViewer.wallUpload.imageData = gViewer.wallPicture;
    gViewer.wallUpload.width = MODEL_WALL_WIDTH;
    gViewer.wallUpload.height = MODEL_WALL_HEIGHT;
    gViewer.titlesShown = 0;
    x3_modelViewerRecordsCount();
    gViewer.savedArg = savedArg;
    x3_modelViewerBuildLists();
    return 0;
}

void x3_modelViewerTextFileClose(void);
void x3_modelViewerBuffersFree(void);

/* Sets the 0x400 loop flag, frees MVtext.bin, frees the model viewer buffers and the backdrop and reports the pool
 * blocks. */
void x3_modelViewerShutdown(void) {
    GAME_LOOP_BLOCK->loopFlags |= MODEL_VIEWER_LOOP_FLAG;
    x3_modelViewerTextFileClose();
    x3_modelViewerBuffersFree();
    x3_poolBlockFree(gViewer.wallPicture);
    x3_poolBlockWalkReport();
}

/* Allocates the 0xC800-byte MVtext.bin buffer, loads the file with key 0x0900000B into it and waits for the CD queue to
 * drain. */
void x3_modelViewerTextFileOpen(void) {
    XcLoadCommand commandBuffer;

    gViewer.textFile = x3_poolBlockAlloc(MODEL_TEXT_FILE_SIZE);
    x3_xcBlockClear(&commandBuffer);
    commandBuffer.buffer = gViewer.textFile;
    commandBuffer.key = MODEL_TEXT_FILE_KEY;
    x3_xcLoadFile(&commandBuffer);
    x3_xglCdWaitQueueDrain(0, 0, 0);
}

/* Frees the MVtext.bin buffer when one is loaded and clears the text file handle. */
void x3_modelViewerTextFileClose(void) {
    if (gViewer.textFile != 0) {
        x3_poolBlockFree(gViewer.textFile);
    }
    gViewer.textFile = 0;
}

/* Counts the MVD (model) records of each of the three model lists. */
void x3_modelViewerRecordsCount(void) {
    s32 tableEntry;
    s32 tableOffset;
    s32 recordCount;
    const u8 *mvdRecord;

    for (tableEntry = 0; tableEntry < MODEL_LIST_COUNT; tableEntry++) {
        tableOffset = x3_tableGetWord(gViewer.textFile, tableEntry * 2 + 1);
        recordCount = 0;
        mvdRecord = (const u8 *)gViewer.textFile + tableOffset;
        for (;;) {
            if (mvdRecord[0] != 'M') {
                break;
            }
            if (mvdRecord[1] != 'V') {
                break;
            }
            if (mvdRecord[2] == 'D') {
                recordCount++;
                mvdRecord += MODEL_RECORD_BYTES;
            } else {
                mvdRecord += MODEL_RECORD_BYTES;
                break;
            }
        }
        gViewer.recordCounts[tableEntry] = recordCount;
    }
}

/* Reads MVD record recordIndex of the model list row into record; returns 0 when the record is not MVD. */
s32 x3_modelViewerRecordRead(ModelRecord *record, s32 row, s32 recordIndex) {
    const u8 *tableBase;
    const u8 *mvdRecord;
    s32 wordIndex;

    if (gViewer.textFile == 0) {
        return 0;
    }
    if (recordIndex < 0) {
        return 0;
    }
    tableBase = (const u8 *)gViewer.textFile + x3_tableGetWord(gViewer.textFile, row * 2 + 1);
    mvdRecord = tableBase + MODEL_RECORD_BYTES * recordIndex;
    record->tag[0] = mvdRecord[0];
    record->tag[1] = mvdRecord[1];
    record->tag[2] = mvdRecord[2];
    record->tag[3] = mvdRecord[3];
    if (record->tag[0] != 'M' || record->tag[1] != 'V' || record->tag[2] != 'D') {
        return 0;
    }
    wordIndex = recordIndex * 12 + 1;
    record->flagIndex = x3_tableGetWord(tableBase, wordIndex++);
    record->number = x3_tableGetWord(tableBase, wordIndex++);
    record->name = x3_tableResolveEntry(tableBase, wordIndex++);
    record->description = x3_tableResolveEntry(tableBase, wordIndex++);
    record->mode = x3_tableGetWord(tableBase, wordIndex++);
    record->key = x3_tableGetWord(tableBase, wordIndex++);
    record->category = x3_tableGetWord(tableBase, wordIndex++);
    record->itemId = x3_tableGetWord(tableBase, wordIndex);
    return 1;
}

/* Looks up text lookupIndex in the text table named by word 7 of MVtext.bin; returns 0 when MVtext.bin is not loaded.
 */
const char *x3_modelViewerTextGet(s32 lookupIndex) {
    s32 tableOffset;

    if (gViewer.textFile == 0) {
        return 0;
    }
    tableOffset = x3_tableGetWord(gViewer.textFile, 7);
    return x3_tableResolveEntry((const u8 *)gViewer.textFile + tableOffset, lookupIndex);
}

extern s32 x3_modelViewerLastListRow;
extern f32 x3_modelViewerLayout[];

/* Sets the current slot row; when it changes, clears the 15 slot texts and resets the model cursor. */
void x3_modelViewerListSet(s32 row) {
    s32 slotIndex;

    gViewer.slotRow = row;
    if (x3_modelViewerLastListRow != row) {
        for (slotIndex = 0; slotIndex < MODEL_LIST_ROWS; slotIndex++) {
            x3_njStringSetLineText(&gViewer.slotText[slotIndex], 0);
        }
        x3_listCursorSet(&gViewer.modelCursor, 0, 0, MODEL_LIST_ROWS);
    }
    x3_modelViewerLastListRow = gViewer.slotRow;
}

/* Sets up the two windows of the model viewer: the list window of 15 name strings and the description window with the
 * model cursor and its title text. */
void x3_modelViewerPlanesSetup(void) {
    f32 *layout;
    s32 slotIndex;
    s32 yOffset;

    layout = x3_modelViewerLayout;
    x3_linedPanelInit(&gViewer.listPlane);
    x3_linedPanelSetTitle(&gViewer.listPlane, x3_modelViewerTextGet(0));
    x3_linedPanelSetLastRow(&gViewer.listPlane, 0xF);
    x3_linedPanelSetWidth(&gViewer.listPlane, 290.0f);
    x3_linedPanelSetOffset(&gViewer.listPlane, layout[0], layout[1]);
    x3_linedPanelSetMargin(&gViewer.listPlane, 0x10);
    x3_linedPanelSetRowSpacing(&gViewer.listPlane, 0x16);
    x3_listFrameSetPosition(&gViewer.listPlane, 14.0f, 4.0f);
    yOffset = 0;
    for (slotIndex = 0; slotIndex < MODEL_LIST_ROWS; slotIndex++) {
        x3_njStringReset(&gViewer.slotText[slotIndex]);
        x3_njStringSetPosition(&gViewer.slotText[slotIndex], x3_modelViewerLayout[4],
                               x3_modelViewerLayout[5] + (f32)yOffset);
        yOffset += 0x16;
        x3_njStringSetFlags(&gViewer.slotText[slotIndex], 0xC);
        x3_njStringSetZoom(&gViewer.slotText[slotIndex], 0xF, 0xF);
    }
    x3_linedPanelInit(&gViewer.sidePlane);
    x3_linedPanelSetTitle(&gViewer.sidePlane, x3_modelViewerTextGet(1));
    x3_linedPanelSetLastRow(&gViewer.sidePlane, 7);
    x3_linedPanelSetWidth(&gViewer.sidePlane, 172.0f);
    x3_linedPanelSetOffset(&gViewer.sidePlane, x3_modelViewerLayout[6], x3_modelViewerLayout[7]);
    x3_linedPanelSetMargin(&gViewer.sidePlane, 0x10);
    x3_linedPanelSetRowSpacing(&gViewer.sidePlane, 0x16);
    x3_listFrameSetPosition(&gViewer.sidePlane, 9.0f, 4.0f);
    x3_njStringResetWindow(&gViewer.descriptionText);
    x3_njStringSetPositionB(&gViewer.descriptionText, x3_modelViewerLayout[8], x3_modelViewerLayout[9]);
    x3_njStringSetZoomB(&gViewer.descriptionText, 0xD, 0xD);
    x3_njStringSetFlagsB(&gViewer.descriptionText, 0x64);
    x3_njStringSetColorB(&gViewer.descriptionText, 0xC4, 0xC4, 0xC4);
    x3_njStringSetVisibleLineSpan(&gViewer.descriptionText, 7);
    x3_njStringSetWordFC(&gViewer.descriptionText, 0x9D);
    x3_listCursorClear(&gViewer.modelCursor);
    x3_listCursorSetWrapMode(&gViewer.modelCursor, 2);
    x3_listCursorSet(&gViewer.modelCursor, 0, 0, 0xF);
    x3_listCursorSetButtonPair(&gViewer.modelCursor, 0);
    x3_listCursorSetPageJumpSource(&gViewer.modelCursor, 1);
    x3_listCursorSetWindowStart(&gViewer.modelCursor, gViewer.cursorWindowStart);
    x3_listCursorSetRow(&gViewer.modelCursor, gViewer.cursorRow);
    x3_sineWavesReset();
    gViewer.slotRow = 0;
}

/* Clears the model cursor (start and row) to zero. */
void x3_modelViewerCursorReset(void) {
    x3_listCursorSetWindowStart(&gViewer.modelCursor, 0);
    x3_listCursorSetRow(&gViewer.modelCursor, 0);
}

/* Refreshes the model cursor for the current slot row, then sets the list texts from the records of the list. */
void x3_modelViewerListRefresh(void) {
    ModelRecord record;
    s32 keptCount;
    s32 i;

    keptCount = x3_gModelViewerListCounts[gViewer.slotRow];
    if (keptCount < 0xF) {
        x3_listCursorSetWindowSize(&gViewer.modelCursor, keptCount);
    }
    i = 0;
    x3_listCursorSetItemCount(&gViewer.modelCursor, keptCount);
    x3_listCursorUpdate(&gViewer.modelCursor);
    gViewer.cursorPosition = x3_listCursorGetPosition(&gViewer.modelCursor);
    gViewer.cursorRow = x3_listCursorGetRow(&gViewer.modelCursor);
    gViewer.cursorWindowStart = x3_listCursorGetWindowStart(&gViewer.modelCursor);
    for (; i < MODEL_LIST_ROWS; i++) {
        if (x3_modelViewerRecordRead(
                &record, gViewer.slotRow,
                gViewer.listEntries[MODEL_LIST_CAPACITY * gViewer.slotRow + (gViewer.cursorWindowStart + i)]) != 0) {
            x3_njStringSetLineText(&gViewer.slotText[i], record.name);
            if (i == gViewer.cursorRow) {
                x3_njStringSetColor(&gViewer.slotText[i], 0xBA, 0xF7, 0xEC);
                gViewer.descriptionText.layoutFirstVisibleLine = -1;
                x3_njStringSetText(&gViewer.descriptionText, (unsigned char *)record.description);
                gViewer.currentName = record.name;
                gViewer.currentNumber = record.number;
            } else {
                x3_njStringSetColor(&gViewer.slotText[i], 0x65, 0x65, 0x65);
            }
        }
    }
    x3_listFrameSetPlane(&gViewer.listPlane);
    x3_listFrameSetPlane(&gViewer.sidePlane);
}

/* Converts a grid value to the font coordinate: 16 units per cell, offset 0x6FF8. */
static __inline__ s32 fontCoord(s32 value) {
    return value * 16 + 0x6FF8;
}

/* The colour of the pulsing bar of the list: its alpha follows the middle sine wave. */
static u32 highlightPulseColour(void) {
    return (u32)(((x3_sineWaveMidGet() >> 1) & 0xFF) + 42) << 24 | 0xE3FF5F;
}

/* Draws the model viewer: the list window, the highlight bar, the description window and its scroll bar. */
void x3_modelViewerDraw(void) {
    f32 *layout;
    FontRect rect;
    FontRect sideRect;
    s32 savedColorIndex;
    s32 textX;
    s32 textY;
    s32 progressEnd;
    s32 rowY;
    s32 i;

    x3_listFrameDraw(&gViewer.listPlane);
    progressEnd = x3_listCursorGetRow(&gViewer.modelCursor);
    layout = x3_modelViewerLayout;
    savedColorIndex = x3_xglFontGetDepthIndex();
    x3_fontQueueDepthTest(0);
    textX = (s32)layout[0];
    textY = (s32)layout[5];
    rect.left = fontCoord(textX);
    rowY = textY + 22 * progressEnd;
    rect.top = fontCoord(rowY + 32);
    rect.right = fontCoord(textX + 80);
    rect.bottom = fontCoord(rowY + 54);
    x3_xglFontSetDepthIndex(0x00FFFFF0);
    x3_fontQueueRectTwoColors(&rect, 0xE3FF5F, highlightPulseColour(), 257);
    rect.left = fontCoord((s32)layout[0] + 80);
    rect.right = fontCoord((s32)layout[0] + 290);
    x3_fontQueueRectTwoColors(&rect, highlightPulseColour(), 0xE3FF5F, 257);
    x3_xglFontSetDepthIndex(savedColorIndex);
    for (i = 0; i < MODEL_LIST_ROWS; i++) {
        x3_njStringDraw(&gViewer.slotText[i]);
    }
    x3_listFrameDraw(&gViewer.sidePlane);
    x3_njStringDrawWindow(&gViewer.descriptionText);
    sideRect.left = fontCoord((s32)x3_modelViewerLayout[10]);
    sideRect.top = fontCoord((s32)x3_modelViewerLayout[11] + 32);
    sideRect.right = fontCoord((s32)x3_modelViewerLayout[10] + 16);
    sideRect.bottom = fontCoord((s32)x3_modelViewerLayout[11] + 394);
    x3_scrollBarDraw(&sideRect, x3_gModelViewerListCounts[gViewer.slotRow], MODEL_LIST_ROWS, gViewer.cursorWindowStart);
    x3_xglFontFlush();
}

/* Does nothing. */
void x3_modelViewerNoop(void) {}

void x3_modelViewerModelLoad(void);
void x3_modelViewerCameraSave(void);
void x3_modelViewerCameraInit(void);
void x3_modelViewerCameraUpdate(void);
void x3_modelViewerCameraRestore(void);
void x3_modelViewerTryStart(void);

/* Initializes the model viewer state: allocates the model actor, marks it ready, saves the camera, reads the MVD record
 * of the current slot, loads the model files, sets the model cursor buttons and the scene mode 2. */
void x3_modelViewerShowInit(void) {
    ModelRecord record;

    memset(&record, 0, sizeof(record));
    gViewer.modelActor = x3_XenoActorAlloc();
    gViewer.ready = 1;
    gViewer.loadStage = 0;
    x3_modelViewerCameraSave();
    x3_modelViewerCameraInit();
    x3_modelViewerRecordRead(&record, gViewer.slotRow,
                             gViewer.listEntries[gViewer.slotRow * MODEL_LIST_CAPACITY + gViewer.cursorPosition]);
    gViewer.modelKey = record.key;
    x3_modelViewerModelLoad();
    x3_listCursorSetButtonPair(&gViewer.modelCursor, 2);
    x3_listCursorSetPageJumpSource(&gViewer.modelCursor, 0);
    x3_sefResetEffectSystem();
    x3_sefSetSceneMode(2);
}

/* Rebuilds the model actor and loads the next model when the cursor has moved to another one. */
void x3_modelViewerActorRefresh(void) {
    ModelRecord record;
    s32 position;

    memset(&record, 0, sizeof(record));
    x3_listCursorUpdate(&gViewer.modelCursor);
    position = x3_listCursorGetPosition(&gViewer.modelCursor);
    if (gViewer.shownPosition == position) {
        return;
    }
    x3_srsReleaseEffectRecordsByResource(gViewer.effectResource, 1);
    x3_XenoActorRelease(gViewer.modelActor);
    gViewer.modelActor = x3_XenoActorAlloc();
    position = x3_listCursorGetPosition(&gViewer.modelCursor);
    x3_modelViewerRecordRead(&record, gViewer.slotRow,
                             gViewer.listEntries[gViewer.slotRow * MODEL_LIST_CAPACITY + position]);
    gViewer.modelKey = record.key;
    gViewer.currentName = record.name;
    gViewer.currentNumber = record.number;
    x3_modelViewerModelLoad();
}

/* Per-frame refresh: draws the backdrop, then when a model is started runs the viewer camera, the effects and the
 * actor, otherwise tries to start it. Then it copies the window start, the row and the position of the cursor. */
void x3_modelViewerRefresh(void) {
    x3_xglImageUploadHalves(&gViewer.wallUpload);
    if (gViewer.started != 0) {
        x3_modelViewerCameraUpdate();
        x3_modelViewerActorRefresh();
        gViewer.motionApplied = gViewer.motionRequested;
        x3_sefFrameUpdate();
        x3_pxyEnableFlag800000();
        x3_pxyEnableFlag8();
        x3_XenoActorDoit();
        x3_XenoActorDisp();
    } else {
        x3_modelViewerTryStart();
    }
    gViewer.cursorWindowStart = x3_listCursorGetWindowStart(&gViewer.modelCursor);
    gViewer.cursorRow = x3_listCursorGetRow(&gViewer.modelCursor);
    gViewer.shownPosition = x3_listCursorGetPosition(&gViewer.modelCursor);
}

/* Draws the actor when a model is started. */
void x3_modelViewerActorDrawOnFlag(void) {
    if (gViewer.started != 0) {
        x3_XenoActorDisp();
    }
}

void x3_modelViewerCountersDraw(void);
void x3_modelViewerTitlesDraw(void);

/* Draws the header strip, and the help panels when they are shown. */
void x3_modelViewerUpdate(void) {
    x3_modelViewerCountersDraw();
    if (gViewer.titlesShown != 0) {
        x3_modelViewerTitlesDraw();
    }
}

/* Releases the effect records and actor, clears the started and ready flags and resets the camera. */
void x3_modelViewerActorRelease(void) {
    x3_srsReleaseEffectRecordsByResource(gViewer.effectResource, 1);
    x3_XenoActorRelease(gViewer.modelActor);
    x3_XenoActorDoit();
    gViewer.started = 0;
    gViewer.ready = 0;
    x3_modelViewerCameraRestore();
    x3_gVsyncsPerFrame = 1;
}

/* Allocates the three model viewer pool buffers (0x190000, 0x214000 and 0x7800 bytes). */
void x3_modelViewerBuffersAlloc(void) {
    gViewer.modelPack = x3_poolBlockAlloc(0x190000);
    gViewer.motionPack = x3_poolBlockAlloc(0x214000);
    gViewer.facePack = x3_poolBlockAlloc(0x7800);
}

/* Frees the three model viewer pool buffers in reverse order, then releases all actors. */
void x3_modelViewerBuffersFree(void) {
    x3_poolBlockFree(gViewer.facePack);
    x3_poolBlockFree(gViewer.motionPack);
    x3_poolBlockFree(gViewer.modelPack);
    x3_XenoActorReleaseAll();
}

/* The completion callbacks of the loads receive the read request. The state of the viewer is the one static block, so
 * they do not need to find their owner through the request. */

/* Sets the load stage to 2 when the face key is set, else 3 when the motion key is set, else 4 (nothing left to load).
 */
void x3_modelViewerOnModelLoaded(void *request) {
    (void)request;
    if (gViewer.faceKey != 0) {
        gViewer.loadStage = 2;
        return;
    }
    if (gViewer.motionKey != 0) {
        gViewer.loadStage = 3;
        return;
    }
    gViewer.loadStage = 4;
}

/* Sets the load stage to 3 when the motion key is set, else 4. */
void x3_modelViewerOnFaceLoaded(void *request) {
    (void)request;
    if (gViewer.motionKey != 0) {
        gViewer.loadStage = 3;
        return;
    }
    gViewer.loadStage = 4;
}

/* Sets the load stage to 4 (loaded) when CD read queue channel 0 holds exactly one queued read. */
void x3_modelViewerLoadCheckDone(void *request) {
    (void)request;
    if (x3_xglCdReadQueuedCount(0) == 1) {
        gViewer.loadStage = 4;
    }
}

/* Clears the model actor resources and loads the model files for the current record. */
void x3_modelViewerModelLoad(void) {
    XenoActor *actor;
    const u32 *keyRow;

    actor = gViewer.modelActor;
    gViewer.started = 0;
    gViewer.motionIsFile = 0;
    gViewer.loadStage = 0;
    actor->rsrc[XAct_Rsrc_MDL] = 0;
    actor->rsrc[XAct_Rsrc_TEX] = 0;
    actor->rsrc[XAct_Rsrc_XHR] = 0;
    actor->rsrc[XAct_Rsrc_EntryTableC] = 0;
    actor->rsrc[XAct_Rsrc_SlotTableB] = 0;
    actor->rsrc[XAct_Rsrc_XAP] = 0;
    if (gViewer.modelKey < 0) {
        gViewer.modelKey = 0;
        gViewer.motionKey = 0;
        gViewer.faceKey = 0;
        return;
    }
    keyRow = x3_modelViewerFindKeyRow(gViewer.modelKey);
    gViewer.motionKey = (s32)keyRow[1];
    gViewer.modelBaseY = modelKeyRowFloat(keyRow, 4);
    gViewer.faceKey = (s32)keyRow[2];
    gViewer.modelOffset = modelKeyRowFloat(keyRow, 3);
    if (gViewer.modelKey == 0) {
        return;
    }
    x3_xcBlockClear(&gViewer.loadCommand);
    gViewer.loadStage = 1;
    gViewer.loadCommand.key = gViewer.modelKey;
    gViewer.loadCommand.buffer = gViewer.modelPack;
    gViewer.loadCommand.completionCallback = x3_modelViewerOnModelLoaded;
    if (x3_xcLoadFile(&gViewer.loadCommand) != 0) {
        gViewer.hasFaceMotion = x3_modelViewerHasFaceMotion(gViewer.modelKey);
    } else {
        gViewer.loadStage = 4;
        return;
    }
    if (gViewer.hasFaceMotion != 0) {
        if (gViewer.faceKey != 0) {
            gViewer.loadCommand.key = gViewer.faceKey;
            gViewer.loadCommand.buffer = gViewer.facePack;
            gViewer.loadCommand.completionCallback = x3_modelViewerOnFaceLoaded;
            if (x3_xcLoadFile(&gViewer.loadCommand) == 0) {
                gViewer.faceKey = 0;
                actor->rsrc[XAct_Rsrc_SlotTableB] = 0;
            }
        } else {
            actor->rsrc[XAct_Rsrc_SlotTableB] = 0;
        }
    } else {
        gViewer.faceKey = 0;
    }
    if (gViewer.motionKey != 0) {
        if (gViewer.motionKey > 0x09FFFFFF) {
            gViewer.motionIsFile = 1;
        } else {
            gViewer.motionIsFile = 0;
        }
        gViewer.loadCommand.key = gViewer.motionKey;
        gViewer.loadCommand.buffer = gViewer.motionPack;
        gViewer.loadCommand.completionCallback = x3_modelViewerLoadCheckDone;
        if (x3_xcLoadFile(&gViewer.loadCommand) != 0) {
            return;
        }
        gViewer.motionKey = 0;
        actor->rsrc[XAct_Rsrc_XAP] = 0;
        return;
    }
    actor->rsrc[XAct_Rsrc_XAP] = 0;
}

void x3_modelViewerStart(void);
void x3_modelViewerResourcesLink(void);

/* Starts the model display when loadStage is 4: clears started, then links the resources, sets started and calls
 * modelViewerStart. */
void x3_modelViewerTryStart(void) {
    gViewer.started = 0;
    if (gViewer.loadStage != 4) {
        return;
    }
    x3_modelViewerResourcesLink();
    gViewer.started = 1;
    x3_modelViewerStart();
}

void x3_modelViewerActorSetup(void);

/* Sets up the model actor, runs its update, sets gVsyncsPerFrame to 2 and initializes the viewer camera and its update.
 */
void x3_modelViewerStart(void) {
    x3_modelViewerActorSetup();
    x3_XenoActorDoit();
    x3_gVsyncsPerFrame = 2;
    x3_modelViewerCameraInit();
    x3_modelViewerCameraUpdate();
}

/* The extent of the model sits at +0xA0 of its pack header, as the four floats the viewer reads (x, the unmodeled
 * height and z). */
_Static_assert(offsetof(PxyModelHeader, maxX) == 0xA0, "the extent of the model lies at +0xA0 of the pack header");

/* Points the model actor at the loaded resources and spawns the effect for the side resource. */
void x3_modelViewerResourcesLink(void) {
    SefSpawnRequest effectRequest;
    XcPayloadLinks *mainPayload;
    XcPayloadLinks *sidePayload;
    XenoActor *actor;

    actor = gViewer.modelActor;
    if (gViewer.modelKey != 0) {
        x3_xcLocatePayload(&mainPayload, gViewer.modelPack);
        actor->rsrc[XAct_Rsrc_MDL] = (u8 *)mainPayload + mainPayload->firstOffset;
        actor->rsrc[XAct_Rsrc_TEX] = (u8 *)mainPayload + mainPayload->secondOffset;
        actor->rsrc[XAct_Rsrc_XHR] = (u8 *)mainPayload + mainPayload->thirdOffset;
        actor->rsrc[XAct_Rsrc_EntryTableC] = (u8 *)mainPayload + mainPayload->fourthOffset;
        if (gViewer.hasFaceMotion != 0 && gViewer.faceKey != 0) {
            actor->rsrc[XAct_Rsrc_SlotTableB] = gViewer.facePack;
        } else {
            actor->rsrc[XAct_Rsrc_SlotTableB] = x3_gCharacterFaceTable;
        }
        memcpy(&gViewer.bounds, (u8 *)actor->rsrc[XAct_Rsrc_MDL] + offsetof(PxyModelHeader, maxX),
               sizeof(gViewer.bounds));
        gViewer.modelHeight = gViewer.bounds.y;
        if (gViewer.bounds.y < gViewer.bounds.z) {
            gViewer.modelHeight = gViewer.bounds.z;
        }
        if (gViewer.modelHeight < gViewer.bounds.x) {
            gViewer.modelHeight = gViewer.bounds.x;
        }
    }

    if (gViewer.motionKey != 0) {
        if (gViewer.motionIsFile != 0) {
            actor->rsrc[XAct_Rsrc_XAP] = gViewer.motionPack;
        } else {
            x3_xcLocatePayload(&sidePayload, gViewer.motionPack);
            actor->rsrc[XAct_Rsrc_XAP] = (u8 *)sidePayload + sidePayload->firstOffset;
            gViewer.effectResource = (u8 *)sidePayload + sidePayload->secondOffset;
            x3_srsStartResourceLoad(gViewer.effectResource, 0);
            x3_sefRequestInitAttached(&effectRequest);
            effectRequest.sourceActor = actor;
            effectRequest.effectKey = x3_srsParseEffectFileName(x3_srsFileBufferName(gViewer.effectResource)) | 8;
            x3_sefSpawnEffectFromRequest(&effectRequest);
        }
    } else {
        actor->rsrc[XAct_Rsrc_XAP] = 0;
    }
}

void x3_modelViewerLightSetLoad(s32 scene);

/* Sets the light and the start position of the model actor, then resets its mode and buffers. */
void x3_modelViewerActorSetup(void) {
    float zeroCoord;
    XenoActor *actor;

    if (gViewer.slotRow == 0) {
        x3_modelViewerLightSetLoad(0);
    } else {
        x3_modelViewerLightSetLoad(1);
    }
    actor = gViewer.modelActor;
    _Static_assert(sizeof(actor->light) == sizeof(gViewer.light), "the light set of an actor");
    memcpy(&actor->light, &gViewer.light, sizeof(actor->light));
    zeroCoord = 0.0f;
    actor->position.z = zeroCoord;
    actor->position.x = zeroCoord;
    actor->position.y = -gViewer.modelHeight * 0.5f - gViewer.modelBaseY;
    x3_XenoActorSetBlendFrames(actor, zeroCoord);
    x3_XenoActorPushMatrix(actor);
    actor->shadowKind = 0;
    actor->selectedEntry = 0;
    actor->drawFlags |= 0x80000008;
    gViewer.motionStep = 0;
    x3_XenoActorSetMode(actor, 0);
    x3_XenoActorRebuildBuffers(actor);
    x3_XenoActorResetSolverBodies(actor);
}

/* Steps motionStep (0..11) up or down from the pad bits 0x1000 and 0x4000; a motion selector that nothing else uses. */
void x3_modelViewerMotionStep(void) {
    s32 stepUp;
    s32 stepDown;

    if (x3_menuPadPressedTest(0x1000) != 0) {
        stepUp = gViewer.motionStep + 1;
        gViewer.motionStep = stepUp;
        if (stepUp >= 12) {
            gViewer.motionStep = 0;
        }
    }
    if (x3_menuPadPressedTest(0x4000) == 0) {
        return;
    }
    stepDown = gViewer.motionStep - 1;
    gViewer.motionStep = stepDown;
    if (stepDown >= 0) {
        return;
    }
    gViewer.motionStep = 11;
}

/* Copies motionStep into motionRequested while pad bit 0x20 is set; re-arms the model actor when the value changes. */
void x3_modelViewerMotionApply(void) {
    if (x3_menuPadPressedTest(0x20) != 0) {
        gViewer.motionRequested = gViewer.motionStep;
    }
    if (x3_XenoActorIsDone(gViewer.modelActor) != 0) {
        gViewer.motionRequested = 0;
    }
    if (gViewer.motionApplied == gViewer.motionRequested) {
        return;
    }
    x3_XenoActorSetBlendFrames(gViewer.modelActor, 0.0f);
    x3_XenoActorRequestLocalBlend(gViewer.modelActor);
    x3_XenoActorSetMode(gViewer.modelActor, gViewer.motionRequested);
}

/* Ray-sphere hit test: origin on the ray, direction (normalized here), sphere center and radius.
 * Writes the nearer hit point and returns 1, or returns 0 when the ray misses. */
int x3_raySphereHit(Vector4 *hitPoint, const Vector4 *origin, const Vector4 *direction, const Vector4 *center,
                    float radius) {
    Vector4 offset;
    Vector4 normal;
    float dot;
    float radiusSquared;
    float discriminant;
    float root;
    float tMinus;
    float tPlus;
    double absMinus;
    double absPlus;
    float hitDistance;

    x3_xglVectorNormal(&normal, direction);
    Vu0SubVectorXYZ(&offset, origin, center);
    x3_xglVectorInner(&dot, &offset, &normal);
    radiusSquared = radius * radius;
    discriminant = dot * dot - (x3_MMathCalcLengthSquared(&offset) - radiusSquared);
    if (discriminant >= 0.0f) {
        root = zgs_console_sqrt(discriminant);
        tMinus = -dot - root;
        absMinus = tMinus;
        if (absMinus < 0.0) {
            absMinus = -absMinus;
        }
        tPlus = root - dot;
        absPlus = tPlus;
        if (absPlus < 0.0) {
            absPlus = -absPlus;
        }
        hitDistance = (absMinus <= absPlus) ? tMinus : tPlus;
        hitPoint->x = origin->x + normal.x * hitDistance;
        hitPoint->y = origin->y + normal.y * hitDistance;
        hitPoint->z = origin->z + normal.z * hitDistance;
        hitPoint->w = 1.0f;
        return 1;
    }
    return 0;
}

/* Saves the active camera, sets its state and pad port to 0 and stores 1 through sdvStoreValue. */
void x3_modelViewerCameraSave(void) {
    gViewer.activeCamera = x3_xglStudioGetActiveCamera();
    gViewer.savedCamera = *gViewer.activeCamera;
    gViewer.activeCamera->cameraState = 0;
    x3_xglCameraSetPadPort(gViewer.activeCamera, 0);
    x3_sdvStoreValue(1);
}

/* Derives the scale and the three transform values from the model height and resets the viewer camera. */
void x3_modelViewerCameraInit(void) {
    CameraTravel *travel;

    gViewer.scaleRatio = gViewer.modelHeight / 1.7f;
    if (gViewer.modelOffset == 0.0f) {
        gViewer.modelOffset = 1.0f;
    }
    gViewer.transform[0] = x3_modelViewerTransformFactors[0] * gViewer.scaleRatio;
    gViewer.transform[1] = x3_modelViewerTransformFactors[1] * gViewer.scaleRatio;
    gViewer.transform[2] = x3_modelViewerTransformFactors[2] * gViewer.scaleRatio * gViewer.modelOffset;
    travel = &gViewer.activeCamera->travel;
    travel->rotation.x = 0.0f;
    travel->rotation.y = 0.0f;
    travel->rotation.z = 0.0f;
    travel->position.x = gViewer.transform[0];
    travel->position.y = gViewer.transform[1];
    travel->position.z = gViewer.transform[2];
    travel->chase_position.x = 0.0f;
    travel->chase_position.y = 0.0f;
    travel->chase_position.z = 0.0f;
    travel->fov = 0.34906587f;
    gViewer.distance = gViewer.transform[2];
    gViewer.heightOffset = gViewer.transform[1];
    gViewer.startDistance = x3_MMathCalcDist(&travel->chase_position, &travel->position);
    QuadwordZero(&gViewer.zeroVector);
    gViewer.stickScale = gViewer.scaleRatio * 0.001f;
}

/* Viewer camera update: applies the pad to the rotation and travel, clamps the vertical travel and keeps the camera out
 * of the model sphere. */
void x3_modelViewerCameraUpdate(void) {
    Vector4 originVector;
    Matrix4 rotation;
    Vector4 rotatedTravel;
    Vector4 travel;
    Vector4 hitVector;
    ModelViewerPad *padInput;
    CameraTravel *view;
    float stepSize;
    float halfReach;
    float travelLength;
    float savedHeight;
    float nextDistance;

    view = &gViewer.activeCamera->travel;
    stepSize = gViewer.scaleRatio * 0.7f;
    memset(&originVector, 0, sizeof(Vector4));
    originVector.w = 1.0f;
    savedHeight = gViewer.heightOffset;
    padInput = x3_menuPadGet();
    if (padInput->pressed & 0x100) {
        view->rotation.x = 0.0f;
        view->rotation.y = 0.0f;
        view->rotation.z = 0.0f;
        view->position.x = gViewer.transform[0];
        view->position.y = gViewer.transform[1];
        view->position.z = gViewer.transform[2];
        view->chase_position.x = 0.0f;
        view->chase_position.y = 0.0f;
        view->chase_position.z = 0.0f;
        gViewer.distance = gViewer.transform[2];
        gViewer.heightOffset = gViewer.transform[1];
    }
    halfReach = (gViewer.modelHeight + stepSize) * 0.5f;
    view->position.y = 0.0f;
    view->rotation.y += padInput->leftStickX * 0.001f;
    view->rotation.x += padInput->leftStickY * 0.001f;
    if (view->rotation.y < 0.0f) {
        view->rotation.y = 6.2831855f;
    }
    if (6.2831855f < view->rotation.y) {
        view->rotation.y = 0.0f;
    }
    if (view->rotation.x < 0.0f) {
        view->rotation.x = 6.2831855f;
    }
    if (6.2831855f < view->rotation.x) {
        view->rotation.x = 0.0f;
    }
    if (gViewer.slotRow == 0) {
        if (0.69813174f < view->rotation.x && view->rotation.x < 2.443461f) {
            if (0.0f < (float)padInput->leftStickY) {
                view->rotation.x = 0.69813174f;
            }
        }
        if (view->rotation.x < 2.443461f && 0.69813174f < view->rotation.x) {
            if ((float)padInput->leftStickY < 0.0f) {
                view->rotation.x = 2.443461f;
            }
        }
    }
    nextDistance = gViewer.distance + padInput->rightStickY * gViewer.stickScale;
    travel.x = 0.0f;
    travel.y = 0.0f;
    travel.z = nextDistance;
    travel.w = 1.0f;
    memcpy(rotation, x3_MMathUnitMatrix, sizeof(rotation));
    rotatedTravel = travel;
    gViewer.distance = nextDistance;
    x3_MMathRotateMatrixY(&rotation, &rotation, view->rotation.y);
    x3_MMathRotateMatrixX(&rotation, &rotation, view->rotation.x);
    x3_MMathApplyMatrix(&rotatedTravel, &rotation, &rotatedTravel);
    Vu0SefAddVectorXYZ(&view->position, &rotatedTravel, &originVector);
    if ((float)padInput->rightStickY == 0.0f) {
        gViewer.heightOffset -= x3_padGetPortData(0)->verticalPressure * gViewer.stickScale;
        if (gViewer.bounds.y * 0.5f < gViewer.heightOffset) {
            gViewer.heightOffset = gViewer.bounds.y * 0.5f;
        }
        if (gViewer.heightOffset < -gViewer.bounds.y * 0.5f) {
            gViewer.heightOffset = -gViewer.bounds.y * 0.5f;
        }
    }
    view->position.y += gViewer.heightOffset;
    travel = view->position;
    travelLength = x3_MMathCalcLength(&travel);
    travel.y -= gViewer.heightOffset;
    if (travelLength < halfReach) {
        x3_raySphereHit(&hitVector, &view->position, &travel, &originVector, halfReach);
        view->position = hitVector;
        Vu0SefScaleVectorXYZ(&view->position, &view->position, 1.005f);
        gViewer.heightOffset = savedHeight;
        travel = view->position;
        travel.y -= savedHeight;
        gViewer.distance = x3_MMathCalcLength(&travel);
    }
    gViewer.modelActor->position.y = 0.0f - gViewer.modelBaseY;
    view->position.y += gViewer.bounds.y * 0.5f;
    view->chase_position.y += gViewer.bounds.y * 0.5f;
}

/* Restores the active camera from the copy saved by modelViewerCameraSave. */
void x3_modelViewerCameraRestore(void) {
    *gViewer.activeCamera = gViewer.savedCamera;
}

extern char x3_modelViewerNumberFormat[];

/* Draws the two counter planes (model name and number) with their texts and the frame rectangle. */
void x3_modelViewerCountersDraw(void) {
    NjPlaneWithTail counterPlane;
    NjPlaneWithTail labelPlane;
    NjString counterText;
    NjString labelText;
    FontRect rect;
    char numberText[12];
    char labelString[64];
    float *layout;
    float textX;
    float textY;

    memset(numberText, 0, sizeof(numberText));
    memset(labelString, 0, sizeof(labelString));
    x3_njPlaneInit(&counterPlane.plane);
    x3_njPlaneSetSize(&counterPlane.plane, 417.0f, 47.0f);
    x3_njPlaneSetTint(&counterPlane.plane, 27.0f, 28.0f, 32.0f);
    x3_njPlaneSetLevel(&counterPlane.plane, 115.0f);
    x3_njStringReset(&counterText);
    x3_njStringSetFlags(&counterText, 12);
    x3_njStringSetLineText(&counterText, gViewer.currentName);
    x3_njPlaneInit(&labelPlane.plane);
    x3_njPlaneSetSize(&labelPlane.plane, 74.0f, 47.0f);
    x3_njPlaneSetTint(&labelPlane.plane, 27.0f, 28.0f, 32.0f);
    x3_njPlaneSetLevel(&labelPlane.plane, 115.0f);
    x3_njStringReset(&labelText);
    x3_njStringSetZoom(&labelText, 14, 16);
    x3_njStringSetFlags(&labelText, 12);
    snprintf(numberText, sizeof(numberText), x3_modelViewerNumberFormat, gViewer.currentNumber);
    snprintf(labelString, sizeof(labelString), "%s%s", x3_modelViewerTextGet(2), numberText);
    x3_njStringSetLineText(&labelText, labelString);
    layout = x3_modelViewerLayout;
    x3_njPlaneSetOffset(&counterPlane.plane, layout[2], layout[3]);
    x3_njPlaneSetOffset(&labelPlane.plane, layout[2] + 413.0f, layout[3]);
    x3_njStringSetPosition(&counterText, layout[2] + 9.0f, layout[3] + 22.0f);
    x3_njStringSetPosition(&labelText, layout[2] + 424.0f, layout[3] + 13.0f);
    x3_njPlaneDrawBoxBlend(&counterPlane.plane, 34, 0x73201C1B, 0);
    x3_njPlaneDrawBoxBlend(&labelPlane.plane, 34, 0x73201C1B, 0);
    textX = layout[2] + 4.0f;
    textY = layout[3] + 4.0f;
    rect.left = fontCoord((s32)textX);
    rect.top = (s16)(((s32)textY << 4) + 29176);
    rect.right = fontCoord((s32)(textX + 406.0f));
    rect.bottom = (s16)(((s32)(textY + 18.0f) << 4) + 29176);
    x3_fontQueueRectTwoColors(&rect, 0x73402C2C, 0x00402C2C, 257);
    x3_xglFontBindAtlas();
    x3_fontQueueColorState(0x80562E2D);
    x3_xglFontDrawStringScaled((((s32)layout[2] << 4) + 28792) & 0xFFF8, (((s32)layout[3] << 4) + 29272) & 0xFFF8,
                               (const s8 *)x3_modelViewerTextGet(gViewer.slotRow + 14), 16);
    x3_njStringDraw(&counterText);
    x3_njStringDraw(&labelText);
}

/* Fills the light set for the scene (scene 0 selects the second set), normalises the seven direction angles and loads
 * it into the render state. */
void x3_modelViewerLightSetLoad(s32 scene) {
    XglLightSet *lightView;
    s32 i;

    lightView = &gViewer.light;
    if (scene != 0) {
        f32 zeroValue = 0.0f;
        f32 unitValue = 1.0f;
        f32 colorRow0 = 0.93f;
        f32 colorRow1 = 0.32f;
        f32 colorRow2 = 0.3f;
        f32 ambientColor = 0.16f;
        f32 ambientColorLower = 0.19f;
        f32 dirAngle00 = 5.6636f;
        f32 dirAngle01 = 0.643195f;
        f32 dirAngle10 = 4.90137291f;
        f32 dirAngle11 = 0.258952f;
        f32 dirAngle20 = 5.585045815f;
        f32 dirAngle21 = 4.037010193f;
        f32 viewAngle = 1.5707964f;
        lightView->colors[0][0] = lightView->colors[0][1] = lightView->colors[0][2] = colorRow0;
        lightView->colors[1][0] = lightView->colors[1][1] = lightView->colors[1][2] = colorRow1;
        lightView->colors[2][0] = lightView->colors[2][1] = lightView->colors[2][2] = colorRow2;
        lightView->colors[3][2] = lightView->colors[4][2] = lightView->colors[5][2] = zeroValue;
        lightView->colors[3][1] = lightView->colors[4][1] = lightView->colors[5][1] = zeroValue;
        lightView->colors[3][0] = lightView->colors[4][0] = lightView->colors[5][0] = zeroValue;
        lightView->ambientColor.x = lightView->ambientColor.y = lightView->ambientColor.z = ambientColor;
        lightView->ambientColorLower.x = lightView->ambientColorLower.y = lightView->ambientColorLower.z =
            ambientColorLower;
        lightView->directions[0][0] = dirAngle00;
        lightView->directions[0][1] = dirAngle01;
        lightView->directions[0][2] = unitValue;
        lightView->directions[0][3] = unitValue;
        lightView->directions[1][0] = dirAngle10;
        lightView->directions[1][1] = dirAngle11;
        lightView->directions[1][2] = unitValue;
        lightView->directions[1][3] = unitValue;
        lightView->directions[2][0] = dirAngle20;
        lightView->directions[2][1] = dirAngle21;
        lightView->directions[2][2] = unitValue;
        lightView->directions[2][3] = unitValue;
        lightView->directions[3][0] = lightView->directions[4][0] = lightView->directions[5][0] = zeroValue;
        lightView->directions[3][1] = lightView->directions[4][1] = lightView->directions[5][1] = zeroValue;
        lightView->directions[3][2] = lightView->directions[4][2] = lightView->directions[5][2] = unitValue;
        lightView->directions[3][3] = lightView->directions[4][3] = lightView->directions[5][3] = unitValue;
        lightView->viewDirection.x = viewAngle;
        lightView->viewDirection.y = zeroValue;
        lightView->viewDirection.z = unitValue;
        lightView->viewDirection.w = unitValue;
    } else {
        f32 unitValue = 1.0f;
        f32 zeroValue = 0.0f;
        f32 colorRow0 = 0.71f;
        f32 colorRow1 = 0.5f;
        f32 colorRow2 = 0.37f;
        f32 colorRow3 = 0.15f;
        f32 ambientColor = 0.2f;
        f32 ambientColorLower = 0.22f;
        f32 dirAngle00 = 6.060427189f;
        f32 dirAngle01 = 0.1948080063f;
        f32 dirAngle10 = 2.356194019f;
        f32 dirAngle11 = 1.303755045f;
        f32 dirAngle20 = 0.2962659895f;
        f32 dirAngle21 = 3.786631107f;
        f32 dirAngle31 = 5.683983803f;
        f32 viewAngle = 1.5707964f;
        lightView->colors[0][0] = lightView->colors[0][1] = lightView->colors[0][2] = colorRow0;
        lightView->colors[1][0] = lightView->colors[1][1] = lightView->colors[1][2] = colorRow1;
        lightView->colors[2][0] = lightView->colors[2][1] = lightView->colors[2][2] = colorRow2;
        lightView->colors[3][0] = lightView->colors[3][1] = lightView->colors[3][2] = colorRow3;
        lightView->colors[4][2] = lightView->colors[5][2] = zeroValue;
        lightView->colors[4][1] = lightView->colors[5][1] = zeroValue;
        lightView->colors[4][0] = lightView->colors[5][0] = zeroValue;
        lightView->ambientColor.x = lightView->ambientColor.y = lightView->ambientColor.z = ambientColor;
        lightView->ambientColorLower.x = lightView->ambientColorLower.y = lightView->ambientColorLower.z =
            ambientColorLower;
        lightView->directions[0][0] = dirAngle00;
        lightView->directions[0][1] = dirAngle01;
        lightView->directions[0][2] = unitValue;
        lightView->directions[0][3] = unitValue;
        lightView->directions[1][0] = dirAngle10;
        lightView->directions[1][1] = dirAngle11;
        lightView->directions[1][2] = unitValue;
        lightView->directions[1][3] = unitValue;
        lightView->directions[2][0] = dirAngle20;
        lightView->directions[2][1] = dirAngle21;
        lightView->directions[2][2] = unitValue;
        lightView->directions[2][3] = unitValue;
        lightView->directions[3][0] = zeroValue;
        lightView->directions[3][1] = dirAngle31;
        lightView->directions[3][2] = unitValue;
        lightView->directions[3][3] = unitValue;
        lightView->directions[4][0] = zeroValue;
        lightView->directions[4][1] = zeroValue;
        lightView->directions[4][2] = unitValue;
        lightView->directions[4][3] = unitValue;
        lightView->directions[5][0] = zeroValue;
        lightView->directions[5][1] = zeroValue;
        lightView->directions[5][2] = unitValue;
        lightView->directions[5][3] = unitValue;
        lightView->viewDirection.x = viewAngle;
        lightView->viewDirection.y = zeroValue;
        lightView->viewDirection.z = unitValue;
        lightView->viewDirection.w = unitValue;
    }
    for (i = 0; i < 6; i++) {
        x3_cfeDirectionFromAngles(lightView->directions[i], lightView->directions[i]);
    }
    x3_cfeDirectionFromAngles((float *)&lightView->viewDirection, (float *)&lightView->viewDirection);
    for (i = 0; i < 3; i++) {
        lightView->pointPositions[i][0] = 0.0f;
        lightView->pointPositions[i][1] = 0.0f;
        lightView->pointPositions[i][2] = 0.0f;
        lightView->pointPositions[i][3] = 0.0f;
    }
    for (i = 0; i < 3; i++) {
        lightView->pointColors[i][0] = 0.0f;
        lightView->pointColors[i][1] = 0.0f;
        lightView->pointColors[i][2] = 0.0f;
        lightView->pointColors[i][3] = 0.0f;
    }
    x3_pxyModelRenderStateLoadLight(lightView);
}

/* Stores newTitlesFlag, the flag that modelViewerUpdate reads to draw the help panels. */
void x3_modelViewerTitlesFlagSet(s32 newTitlesFlag) {
    gViewer.titlesShown = newTitlesFlag;
}

/* Sets up and draws the four help panels with their title and label texts in the right-hand column. */
void x3_modelViewerTitlesDraw(void) {
    LinedPanel planeHosts[4];
    NjString titleStrings[4];
    NjString labelStrings[4];
    float *layout;
    s32 yOffset;
    s32 hostIndex;

    layout = x3_modelViewerLayout;
    yOffset = 0;
    for (hostIndex = 0; hostIndex < 4; hostIndex++) {
        x3_njStringReset(&titleStrings[hostIndex]);
        x3_njStringSetFlags(&titleStrings[hostIndex], 12);
        x3_njStringSetLineText(&titleStrings[hostIndex], x3_modelViewerTextGet(hostIndex + 6));
        x3_njStringReset(&labelStrings[hostIndex]);
        x3_njStringSetFlags(&labelStrings[hostIndex], 12);
        x3_njStringSetLineText(&labelStrings[hostIndex], x3_modelViewerTextGet(hostIndex + 10));
        x3_linedPanelInit(&planeHosts[hostIndex]);
        x3_linedPanelSetLastRow(&planeHosts[hostIndex],
                                x3_njStringCountLines((unsigned char *)x3_modelViewerTextGet(hostIndex + 10)) + 1);
        x3_linedPanelSetWidth(&planeHosts[hostIndex], layout[12] + layout[13]);
        x3_linedPanelSetOffset(&planeHosts[hostIndex], layout[14], layout[15] + (float)yOffset);
        yOffset += 60;
        x3_linedPanelSetMargin(&planeHosts[hostIndex], 8);
        x3_linedPanelSetRowSpacing(&planeHosts[hostIndex], 22);
        x3_njStringSetPosition(&titleStrings[hostIndex], planeHosts[hostIndex].offsetX + 10.0f,
                               planeHosts[hostIndex].offsetY + 8.0f);
        x3_njStringSetPosition(&labelStrings[hostIndex], planeHosts[hostIndex].offsetX + 10.0f,
                               planeHosts[hostIndex].offsetY + 8.0f + 22.0f);
    }
    for (hostIndex = 0; hostIndex < 4; hostIndex++) {
        x3_listFrameSetPlane(&planeHosts[hostIndex]);
    }
    for (hostIndex = 0; hostIndex < 4; hostIndex++) {
        x3_listFrameDraw(&planeHosts[hostIndex]);
        x3_njStringDraw(&titleStrings[hostIndex]);
        x3_njStringDraw(&labelStrings[hostIndex]);
    }
}

extern u8 x3_gModelViewerSeenFlags[];

/* Builds the three model lists (listEntries): for each of the three tables, keeps the records whose threshold is
 * reached by savedArg, or that ask for an item (512) the party owns or that was seen before. */
void x3_modelViewerBuildLists(void) {
    ModelRecord modelRecord;
    s32 tableIndex;
    s32 recordIndex;
    s32 keptCount;

    memset(gViewer.listEntries, -1, sizeof(gViewer.listEntries));
    for (tableIndex = 0; tableIndex < MODEL_LIST_COUNT; tableIndex++) {
        keptCount = 0;
        for (recordIndex = 0; recordIndex < gViewer.recordCounts[tableIndex]; recordIndex++) {
            x3_modelViewerRecordRead(&modelRecord, tableIndex, recordIndex);
            if (modelRecord.mode >= 0 && modelRecord.mode <= gViewer.savedArg) {
                x3_gModelViewerSeenFlags[modelRecord.flagIndex] |= 2;
                gViewer.listEntries[MODEL_LIST_CAPACITY * tableIndex + keptCount] = recordIndex;
                keptCount++;
            } else if (modelRecord.mode == MODEL_RECORD_ITEM_MODE) {
                if (x3_partyOwnsItem(modelRecord.category, modelRecord.itemId) != 0) {
                    gViewer.listEntries[MODEL_LIST_CAPACITY * tableIndex + keptCount] = recordIndex;
                    keptCount++;
                    x3_gModelViewerSeenFlags[modelRecord.flagIndex] |= 2;
                } else if ((x3_gModelViewerSeenFlags[modelRecord.flagIndex] & 2) != 0) {
                    gViewer.listEntries[MODEL_LIST_CAPACITY * tableIndex + keptCount] = recordIndex;
                    keptCount++;
                }
            }
        }
        x3_gModelViewerListCounts[tableIndex] = keptCount;
    }
}

/* .data: the model key table (rows of five words) and the models that have a face motion. */
u32 x3_gModelViewerKeyTable[3596] = {0x2000001u, 0x3000001u, 0,          0,           0,
                                     0x2000002u, 0x3000001u, 0,          0,           0,
                                     0x2000003u, 0x3000001u, 0,          0,           0,
                                     0x2000004u, 0x3000001u, 0,          0,           0,
                                     0x2000005u, 0x3000001u, 0,          0,           0,
                                     0x2000006u, 0x3000001u, 0,          0,           0,
                                     0x2000007u, 0x3000001u, 0,          0,           0,
                                     0x2000008u, 0x3000001u, 0,          0,           0,
                                     0x2000009u, 0x3000001u, 0,          0,           0,
                                     0x200000Au, 0x3000001u, 0,          0,           0,
                                     0x200000Bu, 0x3000001u, 0,          0,           0,
                                     0x200000Cu, 0x3000001u, 0,          0,           0,
                                     0x200000Du, 0x3000001u, 0,          0,           0,
                                     0x200000Eu, 0x3000001u, 0,          0,           0,
                                     0x200000Fu, 0x3000004u, 0,          0,           0,
                                     0x2000010u, 0x3000008u, 0,          0,           0,
                                     0x2000011u, 0x3000008u, 0,          0,           0,
                                     0x2000012u, 0x3000008u, 0,          0,           0,
                                     0x2000013u, 0x3000008u, 0,          0,           0,
                                     0x2000014u, 0x3000008u, 0,          0,           0,
                                     0x2000015u, 0x3000008u, 0,          0,           0,
                                     0x2000016u, 0x3000008u, 0,          0,           0,
                                     0x2000017u, 0x3000008u, 0,          0,           0,
                                     0x2000018u, 0x3000006u, 0,          0,           0,
                                     0x2000019u, 0x3000006u, 0,          0,           0,
                                     0x200001Au, 0x300000Bu, 0,          0,           0,
                                     0x200001Bu, 0x300000Bu, 0,          0,           0,
                                     0x200001Cu, 0x300000Bu, 0,          0,           0,
                                     0x200001Du, 0x300000Cu, 0,          0,           0,
                                     0x200001Eu, 0x3000005u, 0,          0,           0,
                                     0x200001Fu, 0x3000005u, 0,          0,           0,
                                     0x2000020u, 0x3000005u, 0,          0,           0,
                                     0x2000021u, 0x300000Au, 0,          0,           0,
                                     0x2000022u, 0x300000Au, 0,          0,           0,
                                     0x2000023u, 0x300000Au, 0,          0,           0,
                                     0x2000024u, 0x3000007u, 0,          0,           0,
                                     0x2000025u, 0x3000007u, 0,          0,           0,
                                     0x2000026u, 0x300000Du, 0,          0,           0,
                                     0x2000027u, 0x300000Du, 0,          0,           0,
                                     0x2000028u, 0x300000Du, 0,          0,           0,
                                     0x2000029u, 0x300000Eu, 0,          0,           0,
                                     0x200002Au, 0x300000Fu, 0,          0,           0,
                                     0x200002Bu, 0x300000Fu, 0,          0,           0,
                                     0x200002Cu, 0x3000001u, 0xA000027u, 0,           0,
                                     0x200002Du, 0x3000001u, 0xA000027u, 0,           0,
                                     0x200002Eu, 0x3000001u, 0xA000027u, 0,           0,
                                     0x200002Fu, 0x3000001u, 0xA000027u, 0,           0,
                                     0x2000030u, 0x3000004u, 0,          0,           0,
                                     0x2000031u, 0x3000008u, 0xA000024u, 0,           0,
                                     0x2000032u, 0x3000008u, 0xA000024u, 0,           0,
                                     0x2000033u, 0x3000008u, 0xA000024u, 0,           0,
                                     0x2000034u, 0x3000008u, 0xA000024u, 0,           0,
                                     0x2000035u, 0x3000008u, 0xA000024u, 0,           0,
                                     0x2000036u, 0x3000008u, 0xA000024u, 0,           0,
                                     0x2000037u, 0x300000Bu, 0xA000021u, 0,           0,
                                     0x2000038u, 0x300000Bu, 0xA000021u, 0,           0,
                                     0x2000039u, 0x300000Bu, 0xA000021u, 0,           0,
                                     0x200003Au, 0x3000005u, 0xA000020u, 0,           0,
                                     0x200003Bu, 0x3000005u, 0xA000020u, 0,           0,
                                     0x200003Cu, 0x3000005u, 0xA000020u, 0,           0,
                                     0x200003Du, 0x300000Au, 0xA00001Du, 0,           0,
                                     0x200003Eu, 0x300000Au, 0xA00001Du, 0,           0,
                                     0x200003Fu, 0x300000Au, 0xA00001Du, 0,           0,
                                     0x2000040u, 0x3000007u, 0xA00002Cu, 0,           0,
                                     0x2000041u, 0x3000007u, 0xA00002Cu, 0,           0,
                                     0x2000042u, 0x300000Du, 0xA00001Cu, 0,           0,
                                     0x2000043u, 0x300000Du, 0xA00001Cu, 0,           0,
                                     0x2000044u, 0x300000Du, 0xA00001Cu, 0,           0,
                                     0x2000045u, 0x300000Du, 0,          0,           0,
                                     0x2000046u, 0x3000006u, 0xA000026u, 0,           0,
                                     0x2000047u, 0x3000006u, 0xA000026u, 0,           0,
                                     0x2000048u, 0x3000008u, 0xA000024u, 0,           0,
                                     0x2010001u, 0x300001Fu, 0,          0,           0,
                                     0x2010002u, 0x300001Fu, 0,          0,           0,
                                     0x2010003u, 0x300001Fu, 0,          0,           0,
                                     0x2010004u, 0x300001Fu, 0,          0,           0,
                                     0x2010005u, 0x300001Fu, 0,          0,           0,
                                     0x2010006u, 0x300001Fu, 0,          0,           0,
                                     0x2010007u, 0x300001Fu, 0,          0,           0,
                                     0x2010008u, 0x300001Fu, 0,          0,           0,
                                     0x2010009u, 0,          0,          0,           0,
                                     0x201000Au, 0,          0,          0,           0,
                                     0x201000Bu, 0x3000020u, 0,          0,           0,
                                     0x201000Cu, 0x3000020u, 0,          0,           0,
                                     0x201000Du, 0x3000015u, 0,          0,           0,
                                     0x201000Eu, 0x3000015u, 0,          0,           0,
                                     0x201000Fu, 0x3000031u, 0,          0,           0,
                                     0x2010010u, 0x3000031u, 0,          0,           0,
                                     0x2010011u, 0x3000031u, 0,          0,           0,
                                     0x2010012u, 0x3000031u, 0,          0,           0,
                                     0x2010013u, 0x3000031u, 0,          0,           0,
                                     0x2010014u, 0x300002Eu, 0,          0,           0,
                                     0x2010015u, 0x3000032u, 0,          0,           0,
                                     0x2010016u, 0x3000032u, 0,          0,           0,
                                     0x2010017u, 0x3000017u, 0,          0,           0,
                                     0x2010018u, 0x3000026u, 0,          0,           0,
                                     0x2010019u, 0x3000026u, 0,          0,           0,
                                     0x201001Au, 0x3000014u, 0,          0,           0,
                                     0x201001Bu, 0x3000014u, 0,          0,           0,
                                     0x201001Cu, 0x3000014u, 0,          0,           0,
                                     0x201001Du, 0x3000022u, 0,          0,           0,
                                     0x201001Eu, 0x3000022u, 0,          0,           0,
                                     0x201001Fu, 0x3000027u, 0,          0,           0,
                                     0x2010020u, 0x3000027u, 0,          0,           0,
                                     0x2010021u, 0,          0,          0,           0,
                                     0x2010022u, 0,          0,          0,           0,
                                     0x2010023u, 0x300002Au, 0,          0,           0,
                                     0x2010024u, 0x300001Du, 0,          0,           0,
                                     0x2010025u, 0x3000021u, 0,          0,           0,
                                     0x2010026u, 0x300002Fu, 0,          0,           0,
                                     0x2010027u, 0x3000033u, 0,          0,           0,
                                     0x2010028u, 0x300001Eu, 0,          0,           0,
                                     0x2010029u, 0x300001Eu, 0,          0,           0,
                                     0x201002Au, 0x3000019u, 0,          0,           0,
                                     0x201002Bu, 0x3000019u, 0,          0,           0,
                                     0x201002Cu, 0x3000019u, 0,          0,           0,
                                     0x201002Du, 0x3000019u, 0,          0,           0,
                                     0x201002Eu, 0x3000034u, 0,          0,           0,
                                     0x201002Fu, 0x3000034u, 0,          0,           0,
                                     0x2010030u, 0x3000024u, 0,          0,           0,
                                     0x2010031u, 0x300002Bu, 0,          0,           0,
                                     0x2010032u, 0x3000016u, 0,          0,           0,
                                     0x2010033u, 0x3000028u, 0,          0,           0,
                                     0x2010034u, 0x3000030u, 0,          0,           0,
                                     0x2010035u, 0x300001Cu, 0,          0,           0,
                                     0x2010036u, 0x3000025u, 0,          0,           0,
                                     0x2010037u, 0x3000018u, 0,          0,           0,
                                     0x2010038u, 0x3000018u, 0,          0,           0,
                                     0x2010039u, 0xA00000Eu, 0,          0,           0,
                                     0x201003Au, 0x300001Bu, 0,          0,           0,
                                     0x201003Bu, 0x3000029u, 0,          0,           0,
                                     0x201003Cu, 0x300002Cu, 0,          0,           0,
                                     0x201003Du, 0x300002Du, 0,          0,           0,
                                     0x201003Eu, 0x3000035u, 0,          0,           0,
                                     0x201003Fu, 0x3000036u, 0,          0,           0,
                                     0x2010040u, 0x3000037u, 0,          0,           0,
                                     0x2010041u, 0x3000032u, 0xA00002Bu, 0,           0,
                                     0x2010042u, 0x3000020u, 0,          0,           0,
                                     0x2010043u, 0x3000015u, 0xA00001Bu, 0,           0,
                                     0x2010044u, 0x3000019u, 0xA00001Fu, 0,           0,
                                     0x2010045u, 0x3000019u, 0xA00001Fu, 0,           0,
                                     0x2010046u, 0x3000019u, 0xA00001Eu, 0,           0,
                                     0x2010047u, 0x300001Fu, 0xA000022u, 0,           0,
                                     0x2010048u, 0x300001Fu, 0xA000023u, 0,           0,
                                     0x2010049u, 0x300001Fu, 0,          0,           0,
                                     0x201004Au, 0x300001Fu, 0xA000022u, 0,           0,
                                     0x201004Bu, 0x3000034u, 0xA00001Fu, 0,           0,
                                     0x201004Cu, 0x3000034u, 0xA00001Fu, 0,           0,
                                     0x201004Du, 0x300002Eu, 0xA000028u, 0,           0,
                                     0x201004Eu, 0x3000018u, 0,          0,           0,
                                     0x201004Fu, 0x3000022u, 0xA000025u, 0,           0,
                                     0x2010050u, 0x3000031u, 0xA000029u, 0,           0,
                                     0x2010051u, 0x3000031u, 0xA00002Au, 0,           0,
                                     0x2010052u, 0x3000031u, 0xA00002Au, 0,           0,
                                     0x2010053u, 0x3000031u, 0xA000029u, 0,           0,
                                     0x2060001u, 0x3000012u, 0,          0x3F4CCCCDu, 0,
                                     0x2060002u, 0x3000010u, 0,          0,           0,
                                     0x2060003u, 0x3000010u, 0,          0,           0,
                                     0x2060004u, 0x3000011u, 0,          0,           0,
                                     0x2060005u, 0x3000013u, 0,          0,           0,
                                     0x2060006u, 0x3000013u, 0,          0,           0,
                                     0x2070001u, 0xA00000Fu, 0,          0,           0,
                                     0x2070002u, 0xA000010u, 0,          0,           0,
                                     0x2070003u, 0xA000011u, 0,          0,           0,
                                     0x2070004u, 0xA000012u, 0,          0,           0,
                                     0x2070005u, 0xA000013u, 0,          0,           0,
                                     0x2070006u, 0xA000014u, 0,          0,           0,
                                     0x2050001u, 0x301000Fu, 0,          0,           0,
                                     0x2050002u, 0x3010010u, 0,          0,           0,
                                     0x2050003u, 0x3010011u, 0,          0,           0,
                                     0x2050004u, 0x3010012u, 0,          0,           0,
                                     0x2050005u, 0x3010013u, 0,          0,           0,
                                     0x2050006u, 0x3010014u, 0,          0,           0,
                                     0x2050007u, 0x3010015u, 0,          0,           0,
                                     0x2050008u, 0x3010016u, 0,          0x3FB33333u, 0x3F800000u,
                                     0x2050009u, 0x3010017u, 0,          0,           0,
                                     0x205000Au, 0x3010018u, 0,          0,           0,
                                     0x205000Bu, 0x3010019u, 0,          0,           0,
                                     0x205000Cu, 0x301001Au, 0,          0,           0,
                                     0x205000Du, 0x301001Bu, 0,          0,           0,
                                     0x205000Eu, 0x301001Cu, 0,          0,           0,
                                     0x205000Fu, 0x301001Du, 0,          0,           0,
                                     0x2050010u, 0x301001Eu, 0,          0,           0,
                                     0x2050011u, 0x301001Fu, 0,          0,           0,
                                     0x2050012u, 0x3010020u, 0,          0,           0,
                                     0x2050013u, 0x3010021u, 0,          0,           0,
                                     0x2050014u, 0x3010022u, 0,          0,           0,
                                     0x2050015u, 0x3010023u, 0,          0,           0,
                                     0x2050016u, 0x3010024u, 0,          0,           0,
                                     0x2050017u, 0x3010025u, 0,          0,           0,
                                     0x2050018u, 0x3010026u, 0,          0,           0,
                                     0x2050019u, 0x3010027u, 0,          0,           0,
                                     0x205001Au, 0x3010028u, 0,          0,           0,
                                     0x205001Bu, 0x3010029u, 0,          0,           0,
                                     0x205001Cu, 0x301002Au, 0,          0,           0,
                                     0x205001Du, 0x301002Bu, 0,          0,           0,
                                     0x205001Eu, 0x301002Cu, 0,          0,           0,
                                     0x205001Fu, 0x301002Du, 0,          0,           0,
                                     0x2050020u, 0x301002Eu, 0,          0,           0,
                                     0x2050021u, 0x301002Fu, 0,          0,           0,
                                     0x2050022u, 0x3010030u, 0,          0,           0,
                                     0x2050023u, 0x3010031u, 0,          0,           0,
                                     0x2050024u, 0x3010032u, 0,          0,           0,
                                     0x2050025u, 0x3010033u, 0,          0,           0,
                                     0x2050026u, 0x3010034u, 0,          0,           0,
                                     0x2050027u, 0x3010035u, 0,          0,           0,
                                     0x2050028u, 0x3010036u, 0,          0,           0,
                                     0x2050029u, 0x3010037u, 0,          0,           0,
                                     0x205002Au, 0x3010038u, 0,          0,           0,
                                     0x205002Bu, 0x3010039u, 0,          0,           0x3F800000u,
                                     0x205002Cu, 0x301003Au, 0,          0,           0,
                                     0x205002Du, 0x301003Bu, 0,          0,           0,
                                     0x205002Eu, 0x301003Cu, 0,          0,           0,
                                     0x205002Fu, 0x301003Du, 0,          0,           0,
                                     0x2050030u, 0x301003Eu, 0,          0,           0,
                                     0x2050031u, 0x301003Fu, 0,          0,           0,
                                     0x2050032u, 0x3010040u, 0,          0,           0,
                                     0x2050033u, 0x3010041u, 0,          0,           0,
                                     0x2050034u, 0x3010042u, 0,          0,           0,
                                     0x2050035u, 0x3010043u, 0,          0,           0,
                                     0x2050036u, 0x3010044u, 0,          0,           0,
                                     0x2050037u, 0x3010045u, 0,          0,           0x3F800000u,
                                     0x2050038u, 0x3010046u, 0,          0,           0,
                                     0x2050039u, 0x3010047u, 0,          0,           0,
                                     0x205003Au, 0x3010048u, 0,          0,           0,
                                     0x205003Bu, 0x3010049u, 0,          0,           0,
                                     0x205003Cu, 0x301004Au, 0,          0,           0,
                                     0x205003Du, 0x301004Bu, 0,          0,           0,
                                     0x205003Eu, 0x301004Cu, 0,          0,           0,
                                     0x205003Fu, 0x301004Du, 0,          0,           0,
                                     0x2050040u, 0x301004Eu, 0,          0,           0,
                                     0x2050041u, 0x301004Fu, 0,          0,           0,
                                     0x2050042u, 0x3010050u, 0,          0,           0,
                                     0x2050043u, 0x3010051u, 0,          0,           0,
                                     0x2050044u, 0x3010052u, 0,          0,           0,
                                     0x2050045u, 0x3010053u, 0,          0,           0,
                                     0x2050046u, 0x3010054u, 0,          0,           0,
                                     0x2050047u, 0x3010055u, 0,          0,           0,
                                     0x2050048u, 0x3010056u, 0,          0x3FC00000u, 0,
                                     0x2050049u, 0x3010057u, 0,          0,           0,
                                     0x205004Au, 0x3010058u, 0,          0,           0x41500000u,
                                     0x205004Bu, 0x3010059u, 0,          0,           0,
                                     0x205004Cu, 0x301005Au, 0,          0x3FC00000u, 0,
                                     0x205004Du, 0x301005Bu, 0,          0,           0,
                                     0x205004Eu, 0x301005Cu, 0,          0,           0,
                                     0x205004Fu, 0x301005Du, 0,          0,           0,
                                     0x2050050u, 0x301005Eu, 0,          0,           0,
                                     0x2050051u, 0x301005Fu, 0,          0,           0,
                                     0x2050052u, 0x3010060u, 0,          0,           0,
                                     0x2050053u, 0x3010061u, 0,          0,           0,
                                     0x2050054u, 0x3010062u, 0,          0,           0,
                                     0x2050055u, 0x3010063u, 0,          0,           0x3F000000u,
                                     0x2050056u, 0x3010064u, 0,          0,           0,
                                     0x2050057u, 0x3010065u, 0,          0,           0x3F000000u,
                                     0x2050058u, 0x3010066u, 0,          0,           0,
                                     0x2050059u, 0x3010067u, 0,          0,           0,
                                     0x205005Au, 0x3010068u, 0,          0,           0,
                                     0x205005Bu, 0x3010069u, 0,          0,           0,
                                     0x205005Cu, 0x301006Au, 0,          0,           0,
                                     0x205005Du, 0x301006Bu, 0,          0,           0,
                                     0x205005Eu, 0x301006Cu, 0,          0,           0,
                                     0x205005Fu, 0x301006Du, 0,          0,           0,
                                     0x2050060u, 0x301006Eu, 0,          0,           0,
                                     0x2050061u, 0x301006Fu, 0,          0,           0,
                                     0x2050062u, 0x3010070u, 0,          0,           0,
                                     0x2050063u, 0x3010071u, 0,          0,           0,
                                     0x2050064u, 0x3010072u, 0,          0,           0,
                                     0x2050065u, 0x3010073u, 0,          0,           0,
                                     0x2050066u, 0x3010074u, 0,          0,           0,
                                     0x2050067u, 0x3010075u, 0,          0,           0,
                                     0x2050068u, 0x3010076u, 0,          0,           0,
                                     0x2050069u, 0x3010077u, 0,          0,           0,
                                     0x205006Au, 0x3010078u, 0,          0,           0,
                                     0x205006Bu, 0x3010079u, 0,          0,           0,
                                     0x205006Cu, 0x301007Au, 0,          0,           0,
                                     0x205006Du, 0x301007Bu, 0,          0,           0,
                                     0x205006Eu, 0x301007Cu, 0,          0,           0,
                                     0x205006Fu, 0x301007Du, 0,          0,           0,
                                     0x2050070u, 0x301007Eu, 0,          0,           0,
                                     0x2050071u, 0x301007Fu, 0,          0,           0,
                                     0x2050072u, 0x3010080u, 0,          0,           0,
                                     0x2050073u, 0x3010081u, 0,          0,           0,
                                     0x2050074u, 0x3010082u, 0,          0,           0,
                                     0x2050075u, 0x3010083u, 0,          0,           0x41500000u,
                                     0x2050076u, 0x3010084u, 0,          0,           0x41500000u,
                                     0x2050077u, 0x3010085u, 0,          0,           0,
                                     0x2050078u, 0x3010086u, 0,          0,           0,
                                     0x2050079u, 0x3010087u, 0,          0,           0,
                                     0x205007Au, 0x3010088u, 0,          0,           0,
                                     0x205007Bu, 0x3010089u, 0,          0,           0,
                                     0x205007Cu, 0x301008Au, 0,          0x3F4CCCCDu, 0xBF800000u,
                                     0x205007Du, 0x301008Bu, 0,          0,           0,
                                     0x205007Eu, 0x301008Cu, 0,          0,           0,
                                     0x205007Fu, 0x301008Du, 0,          0x3F4CCCCDu, 0,
                                     0x2050080u, 0x301008Eu, 0,          0,           0,
                                     0x2050081u, 0x301008Fu, 0,          0,           0,
                                     0x2050082u, 0x3010090u, 0,          0,           0,
                                     0x2050083u, 0xA000019u, 0,          0,           0,
                                     0x2050084u, 0x3010092u, 0,          0,           0,
                                     0x2050085u, 0x3010093u, 0,          0,           0,
                                     0x2050086u, 0x3010094u, 0,          0,           0,
                                     0x2050087u, 0x3010095u, 0,          0,           0,
                                     0x2050088u, 0x3010096u, 0,          0,           0,
                                     0x2050089u, 0x3010097u, 0,          0,           0,
                                     0x205008Au, 0x3010098u, 0,          0,           0,
                                     0x205008Bu, 0x3010099u, 0,          0,           0,
                                     0x205008Cu, 0x301009Au, 0,          0,           0,
                                     0x205008Du, 0x301009Bu, 0,          0,           0,
                                     0x205008Eu, 0x301009Cu, 0,          0,           0,
                                     0x205008Fu, 0x301009Du, 0,          0x3F19999Au, 0xC1200000u,
                                     0x2050090u, 0x301009Eu, 0,          0,           0,
                                     0x2050091u, 0x301009Fu, 0,          0,           0,
                                     0x2050092u, 0x30100A0u, 0,          0,           0,
                                     0x2050093u, 0x30100A1u, 0,          0x3FC00000u, 0x41200000u,
                                     0x2050094u, 0x30100A2u, 0,          0,           0,
                                     0x2050095u, 0x30100A3u, 0,          0,           0,
                                     0x2050096u, 0x30100A4u, 0,          0,           0,
                                     0x2050097u, 0x30100A5u, 0,          0,           0,
                                     0x2050098u, 0x30100A6u, 0,          0,           0,
                                     0x2050099u, 0x30100A7u, 0,          0,           0,
                                     0x205009Au, 0x30100A8u, 0,          0,           0,
                                     0x205009Bu, 0x30100A9u, 0,          0,           0,
                                     0x205009Cu, 0x30100AAu, 0,          0,           0,
                                     0x205009Du, 0x30100ABu, 0,          0,           0,
                                     0x205009Eu, 0x30100ACu, 0,          0,           0,
                                     0x2040001u, 0,          0,          0,           0,
                                     0x2040002u, 0,          0,          0,           0,
                                     0x2040003u, 0xA000001u, 0,          0,           0,
                                     0x2040004u, 0xA000002u, 0,          0,           0,
                                     0x2040005u, 0xA000003u, 0,          0,           0,
                                     0x2040006u, 0xA000004u, 0,          0,           0,
                                     0x2040007u, 0xA000005u, 0,          0,           0,
                                     0x2040008u, 0,          0,          0,           0,
                                     0x2040009u, 0,          0,          0,           0,
                                     0x204000Au, 0,          0,          0,           0,
                                     0x204000Bu, 0,          0,          0,           0,
                                     0x204000Cu, 0,          0,          0,           0,
                                     0x204000Du, 0,          0,          0,           0,
                                     0x204000Eu, 0,          0,          0,           0,
                                     0x204000Fu, 0,          0,          0,           0,
                                     0x2040010u, 0,          0,          0,           0,
                                     0x2040011u, 0,          0,          0,           0,
                                     0x2040012u, 0,          0,          0,           0,
                                     0x2040013u, 0,          0,          0,           0,
                                     0x2040014u, 0,          0,          0,           0,
                                     0x2040015u, 0,          0,          0,           0,
                                     0x2040016u, 0,          0,          0,           0,
                                     0x2040017u, 0,          0,          0,           0,
                                     0x2040018u, 0,          0,          0,           0,
                                     0x2040019u, 0,          0,          0,           0,
                                     0x204001Au, 0,          0,          0,           0,
                                     0x204001Bu, 0xA000006u, 0,          0,           0,
                                     0x204001Cu, 0xA000007u, 0,          0,           0,
                                     0x204001Du, 0xA000008u, 0,          0,           0,
                                     0x204001Eu, 0,          0,          0,           0,
                                     0x204001Fu, 0,          0,          0,           0,
                                     0x2040020u, 0,          0,          0,           0,
                                     0x2040021u, 0,          0,          0,           0,
                                     0x2040022u, 0xA000009u, 0,          0,           0,
                                     0x2040023u, 0,          0,          0,           0,
                                     0x2040024u, 0,          0,          0,           0,
                                     0x2040025u, 0,          0,          0,           0,
                                     0x2040026u, 0,          0,          0,           0,
                                     0x2040027u, 0,          0,          0,           0,
                                     0x2040028u, 0,          0,          0,           0,
                                     0x2040029u, 0,          0,          0,           0,
                                     0x204002Au, 0,          0,          0,           0,
                                     0x204002Bu, 0,          0,          0,           0,
                                     0x204002Cu, 0,          0,          0,           0,
                                     0x204002Du, 0,          0,          0,           0,
                                     0x204002Eu, 0,          0,          0,           0,
                                     0x204002Fu, 0,          0,          0,           0,
                                     0x2040030u, 0,          0,          0,           0,
                                     0x2040031u, 0,          0,          0,           0,
                                     0x2040032u, 0,          0,          0,           0,
                                     0x2040033u, 0,          0,          0,           0,
                                     0x2040034u, 0,          0,          0,           0,
                                     0x2040035u, 0,          0,          0,           0,
                                     0x2040036u, 0,          0,          0,           0,
                                     0x2040037u, 0,          0,          0,           0,
                                     0x2040038u, 0,          0,          0,           0,
                                     0x2040039u, 0,          0,          0,           0,
                                     0x204003Au, 0,          0,          0,           0,
                                     0x204003Bu, 0,          0,          0,           0,
                                     0x204003Cu, 0,          0,          0,           0,
                                     0x204003Du, 0,          0,          0,           0,
                                     0x204003Eu, 0,          0,          0,           0,
                                     0x204003Fu, 0,          0,          0,           0,
                                     0x2040040u, 0,          0,          0,           0,
                                     0x2040041u, 0,          0,          0,           0,
                                     0x2040042u, 0,          0,          0,           0,
                                     0x2040043u, 0,          0,          0,           0,
                                     0x2040044u, 0,          0,          0,           0,
                                     0x2040045u, 0,          0,          0,           0,
                                     0x2040046u, 0,          0,          0,           0,
                                     0x2040047u, 0,          0,          0,           0,
                                     0x2040048u, 0,          0,          0,           0,
                                     0x2040049u, 0,          0,          0,           0,
                                     0x204004Au, 0,          0,          0,           0,
                                     0x204004Bu, 0,          0,          0,           0,
                                     0x204004Cu, 0,          0,          0,           0,
                                     0x204004Du, 0,          0,          0,           0,
                                     0x204004Eu, 0,          0,          0,           0,
                                     0x204004Fu, 0,          0,          0,           0,
                                     0x2040050u, 0,          0,          0,           0,
                                     0x2040051u, 0,          0,          0,           0,
                                     0x2040052u, 0,          0,          0,           0,
                                     0x2040053u, 0,          0,          0,           0,
                                     0x2040054u, 0,          0,          0,           0,
                                     0x2040055u, 0,          0,          0,           0,
                                     0x2040056u, 0,          0,          0,           0,
                                     0x2040057u, 0,          0,          0,           0,
                                     0x2040058u, 0,          0,          0,           0,
                                     0x2040059u, 0,          0,          0,           0,
                                     0x204005Au, 0,          0,          0,           0,
                                     0x204005Bu, 0,          0,          0,           0,
                                     0x204005Cu, 0,          0,          0,           0,
                                     0x204005Du, 0,          0,          0,           0,
                                     0x204005Eu, 0,          0,          0,           0,
                                     0x204005Fu, 0,          0,          0,           0,
                                     0x2040060u, 0,          0,          0,           0,
                                     0x2040061u, 0,          0,          0,           0,
                                     0x2040062u, 0,          0,          0,           0,
                                     0x2040063u, 0,          0,          0,           0,
                                     0x2040064u, 0,          0,          0,           0,
                                     0x2040065u, 0,          0,          0,           0,
                                     0x2040066u, 0,          0,          0,           0,
                                     0x2040067u, 0,          0,          0,           0,
                                     0x2040068u, 0,          0,          0,           0,
                                     0x2040069u, 0,          0,          0,           0,
                                     0x204006Au, 0,          0,          0,           0,
                                     0x204006Bu, 0xA00000Au, 0,          0,           0,
                                     0x204006Cu, 0,          0,          0,           0,
                                     0x204006Du, 0,          0,          0,           0,
                                     0x204006Eu, 0,          0,          0,           0,
                                     0x204006Fu, 0,          0,          0,           0,
                                     0x2040070u, 0,          0,          0,           0,
                                     0x2040071u, 0,          0,          0,           0,
                                     0x2040072u, 0,          0,          0,           0,
                                     0x2040073u, 0,          0,          0,           0,
                                     0x2040074u, 0,          0,          0,           0,
                                     0x2040075u, 0,          0,          0,           0,
                                     0x2040076u, 0,          0,          0,           0,
                                     0x2040077u, 0,          0,          0,           0,
                                     0x2040078u, 0,          0,          0,           0,
                                     0x2040079u, 0,          0,          0,           0,
                                     0x204007Au, 0,          0,          0,           0,
                                     0x204007Bu, 0,          0,          0,           0,
                                     0x204007Cu, 0,          0,          0,           0,
                                     0x204007Du, 0,          0,          0,           0,
                                     0x204007Eu, 0,          0,          0,           0,
                                     0x204007Fu, 0,          0,          0,           0,
                                     0x2040080u, 0,          0,          0,           0,
                                     0x2040081u, 0,          0,          0,           0,
                                     0x2040082u, 0,          0,          0,           0,
                                     0x2040083u, 0,          0,          0,           0,
                                     0x2040084u, 0,          0,          0,           0,
                                     0x2040085u, 0,          0,          0,           0,
                                     0x2040086u, 0,          0,          0,           0,
                                     0x2040087u, 0,          0,          0,           0,
                                     0x2040088u, 0,          0,          0,           0,
                                     0x2040089u, 0,          0,          0,           0,
                                     0x204008Au, 0,          0,          0,           0,
                                     0x204008Bu, 0,          0,          0,           0,
                                     0x204008Cu, 0,          0,          0,           0,
                                     0x204008Du, 0,          0,          0,           0,
                                     0x204008Eu, 0,          0,          0,           0,
                                     0x204008Fu, 0,          0,          0,           0,
                                     0x2040090u, 0,          0,          0,           0,
                                     0x2040091u, 0,          0,          0,           0,
                                     0x2040092u, 0,          0,          0,           0,
                                     0x2040093u, 0,          0,          0,           0,
                                     0x2040094u, 0,          0,          0,           0,
                                     0x2040095u, 0,          0,          0,           0,
                                     0x2040096u, 0,          0,          0,           0,
                                     0x2040097u, 0,          0,          0,           0,
                                     0x2040098u, 0,          0,          0,           0,
                                     0x2040099u, 0,          0,          0,           0,
                                     0x204009Au, 0,          0,          0,           0,
                                     0x204009Bu, 0,          0,          0,           0,
                                     0x204009Cu, 0,          0,          0,           0,
                                     0x204009Du, 0,          0,          0,           0,
                                     0x204009Eu, 0,          0,          0,           0,
                                     0x204009Fu, 0,          0,          0,           0,
                                     0x20400A0u, 0,          0,          0,           0,
                                     0x20400A1u, 0,          0,          0,           0,
                                     0x20400A2u, 0,          0,          0,           0,
                                     0x20400A3u, 0,          0,          0,           0,
                                     0x20400A4u, 0,          0,          0,           0,
                                     0x20400A5u, 0xA00000Bu, 0,          0,           0,
                                     0x20400A6u, 0,          0,          0,           0,
                                     0x20400A7u, 0,          0,          0,           0,
                                     0x20400A8u, 0,          0,          0,           0,
                                     0x20400A9u, 0,          0,          0,           0,
                                     0x20400AAu, 0,          0,          0,           0,
                                     0x20400ABu, 0,          0,          0,           0,
                                     0x20400ACu, 0,          0,          0,           0,
                                     0x20400ADu, 0,          0,          0,           0,
                                     0x20400AEu, 0,          0,          0,           0,
                                     0x20400AFu, 0,          0,          0,           0,
                                     0x20400B0u, 0,          0,          0,           0,
                                     0x20400B1u, 0,          0,          0,           0,
                                     0x20400B2u, 0,          0,          0,           0,
                                     0x20400B3u, 0,          0,          0,           0,
                                     0x20400B4u, 0,          0,          0,           0,
                                     0x20400B5u, 0,          0,          0,           0,
                                     0x20400B6u, 0xA00000Cu, 0,          0,           0,
                                     0x20400B7u, 0,          0,          0,           0,
                                     0x20400B8u, 0,          0,          0,           0,
                                     0x20400B9u, 0,          0,          0,           0,
                                     0x20400BAu, 0,          0,          0,           0,
                                     0x20400BBu, 0,          0,          0,           0,
                                     0x20400BCu, 0,          0,          0,           0,
                                     0x20400BDu, 0,          0,          0,           0,
                                     0x20400BEu, 0,          0,          0,           0,
                                     0x20400BFu, 0,          0,          0,           0,
                                     0x20400C0u, 0,          0,          0,           0,
                                     0x20400C1u, 0,          0,          0,           0,
                                     0x20400C2u, 0,          0,          0,           0,
                                     0x20400C3u, 0,          0,          0,           0,
                                     0x20400C4u, 0,          0,          0,           0,
                                     0x20400C5u, 0,          0,          0,           0,
                                     0x20400C6u, 0,          0,          0,           0,
                                     0x20400C7u, 0,          0,          0,           0,
                                     0x20400C8u, 0,          0,          0,           0,
                                     0x20400C9u, 0,          0,          0,           0,
                                     0x20400CAu, 0,          0,          0,           0,
                                     0x20400CBu, 0,          0,          0,           0,
                                     0x20400CCu, 0,          0,          0,           0,
                                     0x20400CDu, 0,          0,          0,           0,
                                     0x20400CEu, 0,          0,          0,           0,
                                     0x20400CFu, 0,          0,          0,           0,
                                     0x20400D0u, 0,          0,          0,           0,
                                     0x20400D1u, 0,          0,          0,           0,
                                     0x20400D2u, 0,          0,          0,           0,
                                     0x20400D3u, 0,          0,          0,           0,
                                     0x20400D4u, 0,          0,          0,           0,
                                     0x20400D5u, 0,          0,          0,           0,
                                     0x20400D6u, 0,          0,          0,           0,
                                     0x20400D7u, 0,          0,          0,           0,
                                     0x20400D8u, 0,          0,          0,           0,
                                     0x20400D9u, 0,          0,          0,           0,
                                     0x20400DAu, 0,          0,          0,           0,
                                     0x20400DBu, 0,          0,          0,           0,
                                     0x20400DCu, 0,          0,          0,           0,
                                     0x20400DDu, 0,          0,          0,           0,
                                     0x20400DEu, 0,          0,          0,           0,
                                     0x20400DFu, 0,          0,          0,           0,
                                     0x20400E0u, 0,          0,          0,           0,
                                     0x20400E1u, 0,          0,          0,           0,
                                     0x20400E2u, 0,          0,          0,           0,
                                     0x20400E3u, 0,          0,          0,           0,
                                     0x20400E4u, 0,          0,          0,           0,
                                     0x20400E5u, 0,          0,          0,           0,
                                     0x20400E6u, 0,          0,          0,           0,
                                     0x20400E7u, 0,          0,          0,           0,
                                     0x20400E8u, 0,          0,          0,           0,
                                     0x20400E9u, 0,          0,          0,           0,
                                     0x20400EAu, 0,          0,          0,           0,
                                     0x20400EBu, 0,          0,          0,           0,
                                     0x20400ECu, 0,          0,          0,           0,
                                     0x20400EDu, 0,          0,          0,           0,
                                     0x20400EEu, 0,          0,          0,           0,
                                     0x20400EFu, 0,          0,          0,           0,
                                     0x20400F0u, 0,          0,          0,           0,
                                     0x20400F1u, 0,          0,          0,           0,
                                     0x20400F2u, 0,          0,          0,           0,
                                     0x20400F3u, 0,          0,          0,           0,
                                     0x20400F4u, 0,          0,          0,           0,
                                     0x20400F5u, 0,          0,          0,           0,
                                     0x20400F6u, 0,          0,          0,           0,
                                     0x20400F7u, 0,          0,          0,           0,
                                     0x20400F8u, 0,          0,          0,           0,
                                     0x20400F9u, 0,          0,          0,           0,
                                     0x20400FAu, 0,          0,          0,           0,
                                     0x20400FBu, 0,          0,          0,           0,
                                     0x20400FCu, 0,          0,          0,           0,
                                     0x20400FDu, 0,          0,          0,           0,
                                     0x20400FEu, 0,          0,          0,           0,
                                     0x20400FFu, 0,          0,          0,           0,
                                     0x2040100u, 0,          0,          0,           0,
                                     0x2040101u, 0xA00000Du, 0,          0,           0,
                                     0x2040102u, 0,          0,          0,           0,
                                     0x2040103u, 0,          0,          0,           0,
                                     0x2040104u, 0,          0,          0,           0,
                                     0x2040105u, 0,          0,          0,           0,
                                     0x2040106u, 0,          0,          0,           0,
                                     0x2040107u, 0,          0,          0,           0,
                                     0x2040108u, 0,          0,          0,           0,
                                     0x2040109u, 0,          0,          0,           0,
                                     0x204010Au, 0,          0,          0,           0,
                                     0x204010Bu, 0,          0,          0,           0,
                                     0x204010Cu, 0,          0,          0,           0,
                                     0x204010Du, 0,          0,          0,           0,
                                     0x204010Eu, 0,          0,          0,           0,
                                     0x204010Fu, 0,          0,          0,           0,
                                     0x2040110u, 0,          0,          0,           0,
                                     0x2040111u, 0,          0,          0,           0,
                                     0x2040112u, 0,          0,          0,           0,
                                     0x2040113u, 0,          0,          0,           0,
                                     0x2040114u, 0,          0,          0,           0,
                                     0x2040115u, 0,          0,          0,           0,
                                     0x2040116u, 0,          0,          0,           0,
                                     0x2040117u, 0,          0,          0,           0,
                                     0x2040118u, 0,          0,          0,           0,
                                     0x2040119u, 0,          0,          0,           0,
                                     0x204011Au, 0,          0,          0,           0,
                                     0x204011Bu, 0,          0,          0,           0,
                                     0x204011Cu, 0,          0,          0,           0,
                                     0x204011Du, 0,          0,          0,           0,
                                     0x204011Eu, 0,          0,          0,           0,
                                     0x204011Fu, 0,          0,          0,           0,
                                     0x2040120u, 0,          0,          0,           0,
                                     0x2040121u, 0,          0,          0,           0,
                                     0x2040122u, 0,          0,          0,           0,
                                     0x2040123u, 0,          0,          0,           0,
                                     0x2040124u, 0,          0,          0,           0,
                                     0x2040125u, 0,          0,          0,           0,
                                     0x2040126u, 0,          0,          0,           0,
                                     0x2040127u, 0,          0,          0,           0,
                                     0x2040128u, 0,          0,          0,           0,
                                     0x2040129u, 0,          0,          0,           0,
                                     0x204012Au, 0,          0,          0,           0,
                                     0x204012Bu, 0,          0,          0,           0,
                                     0x204012Cu, 0,          0,          0,           0,
                                     0x204012Du, 0,          0,          0,           0,
                                     0x204012Eu, 0,          0,          0,           0,
                                     0x204012Fu, 0,          0,          0,           0,
                                     0x2040130u, 0,          0,          0,           0,
                                     0x2040131u, 0,          0,          0,           0,
                                     0x2040132u, 0,          0,          0,           0,
                                     0x2040133u, 0,          0,          0,           0,
                                     0x2040134u, 0,          0,          0,           0,
                                     0x2040135u, 0,          0,          0,           0,
                                     0x2040136u, 0,          0,          0,           0,
                                     0x2040137u, 0,          0,          0,           0,
                                     0x2040138u, 0,          0,          0,           0,
                                     0x2040139u, 0,          0,          0,           0,
                                     0x204013Au, 0,          0,          0,           0,
                                     0x204013Bu, 0,          0,          0,           0,
                                     0x204013Cu, 0,          0,          0,           0,
                                     0x204013Du, 0,          0,          0,           0,
                                     0x204013Eu, 0,          0,          0,           0,
                                     0x204013Fu, 0,          0,          0,           0,
                                     0x2040140u, 0,          0,          0,           0,
                                     0x2040141u, 0,          0,          0,           0,
                                     0x2040142u, 0,          0,          0,           0,
                                     0x2040143u, 0,          0,          0,           0,
                                     0x2040144u, 0,          0,          0,           0,
                                     0x2040145u, 0,          0,          0,           0,
                                     0x2040146u, 0,          0,          0,           0,
                                     0x2040147u, 0,          0,          0,           0,
                                     0x2040148u, 0,          0,          0,           0,
                                     0x2040149u, 0,          0,          0,           0,
                                     0x204014Au, 0,          0,          0,           0,
                                     0x204014Bu, 0,          0,          0,           0,
                                     0x204014Cu, 0,          0,          0,           0,
                                     0x204014Du, 0,          0,          0,           0,
                                     0x204014Eu, 0,          0,          0,           0,
                                     0x204014Fu, 0,          0,          0,           0,
                                     0x2040150u, 0,          0,          0,           0,
                                     0x2040151u, 0,          0,          0,           0,
                                     0x2040152u, 0,          0,          0,           0,
                                     0x2040153u, 0,          0,          0,           0,
                                     0x2040154u, 0,          0,          0,           0,
                                     0x2040155u, 0,          0,          0,           0,
                                     0x2040156u, 0,          0,          0,           0,
                                     0x2040157u, 0,          0,          0,           0,
                                     0x2040158u, 0,          0,          0,           0,
                                     0x2040159u, 0,          0,          0,           0,
                                     0x204015Au, 0,          0,          0,           0,
                                     0x204015Bu, 0,          0,          0,           0,
                                     0x204015Cu, 0,          0,          0,           0,
                                     0x204015Du, 0,          0,          0,           0,
                                     0x204015Eu, 0,          0,          0,           0,
                                     0x204015Fu, 0,          0,          0,           0,
                                     0x2040160u, 0,          0,          0,           0,
                                     0x2040161u, 0,          0,          0,           0,
                                     0x2040162u, 0,          0,          0,           0,
                                     0x2040163u, 0,          0,          0,           0,
                                     0x2040164u, 0,          0,          0,           0,
                                     0x2040165u, 0,          0,          0,           0,
                                     0x2040166u, 0,          0,          0,           0,
                                     0x2040167u, 0,          0,          0,           0,
                                     0x2040168u, 0,          0,          0,           0,
                                     0x2040169u, 0,          0,          0,           0,
                                     0x204016Au, 0,          0,          0,           0,
                                     0x204016Bu, 0,          0,          0,           0,
                                     0x204016Cu, 0,          0,          0,           0,
                                     0x204016Du, 0,          0,          0,           0,
                                     0x204016Eu, 0,          0,          0,           0,
                                     0x204016Fu, 0,          0,          0,           0,
                                     0x2040170u, 0,          0,          0,           0,
                                     0x2040171u, 0,          0,          0,           0,
                                     0x2040172u, 0,          0,          0,           0,
                                     0x2040173u, 0,          0,          0,           0,
                                     0x2040174u, 0,          0,          0,           0,
                                     0x2040175u, 0,          0,          0,           0,
                                     0x2040176u, 0,          0,          0,           0,
                                     0x2040177u, 0,          0,          0,           0,
                                     0x2040178u, 0,          0,          0,           0,
                                     0x2040179u, 0,          0,          0,           0,
                                     0x204017Au, 0,          0,          0,           0,
                                     0x204017Bu, 0,          0,          0,           0,
                                     0x204017Cu, 0,          0,          0,           0,
                                     0x204017Du, 0,          0,          0,           0,
                                     0x204017Eu, 0,          0,          0,           0,
                                     0x204017Fu, 0,          0,          0,           0,
                                     0x2040180u, 0,          0,          0,           0,
                                     0x2040181u, 0,          0,          0,           0,
                                     0x2040182u, 0,          0,          0,           0,
                                     0x2040183u, 0,          0,          0,           0,
                                     0x2040184u, 0,          0,          0,           0,
                                     0x2040185u, 0,          0,          0,           0,
                                     0x2080001u, 0xA000015u, 0,          0,           0,
                                     0x2080002u, 0xA000016u, 0,          0,           0,
                                     0x2080003u, 0xA000017u, 0,          0,           0,
                                     0x2080004u, 0xA000018u, 0,          0,           0,
                                     0,          0,          0,          0,           0,
                                     0};

u32 x3_gModelViewerFaceModels[48] = {0x200002Cu, 0x200002Du, 0x200002Eu, 0x200002Fu, 0x2000030u, 0x2000031u, 0x2000032u,
                                     0x2000033u, 0x2000034u, 0x2000035u, 0x2000036u, 0x2000037u, 0x2000038u, 0x2000039u,
                                     0x200003Au, 0x200003Bu, 0x200003Cu, 0x200003Du, 0x200003Eu, 0x200003Fu, 0x2000040u,
                                     0x2000041u, 0x2000042u, 0x2000043u, 0x2000044u, 0x2000046u, 0x2000047u, 0x2010041u,
                                     0x2010042u, 0x2010043u, 0x2010044u, 0x2010045u, 0x2010046u, 0x2010047u, 0x2010048u,
                                     0x2010049u, 0x201004Au, 0x201004Bu, 0x201004Cu, 0x201004Du, 0x201004Eu, 0x201004Fu,
                                     0x2010050u, 0x2010051u, 0x2010052u, 0x2010053u, 0x2060006u, 0};

float x3_modelViewerLayout[20] = {13.0f,  47.0f, 13.0f,  47.0f,  27.0f, 64.0f, 327.0f, 47.0f, 336.0f, 64.0f,
                                  303.0f, 47.0f, 160.0f, 327.0f, 13.0f, 94.0f, 173.0f, 94.0f, 0.0f,   0.0f};

/* .sdata */
s32 x3_modelViewerLastListRow = 0;

char x3_modelViewerNumberFormat[4] = "%d";
