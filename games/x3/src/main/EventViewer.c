#include "common.h"
#include "main/sound_driver.h"
#include "main/xgl_font.h"

#include "main/xgl_2.h"
#include "main/xgl_pad.h"
#include "gs.h"
#include "main/xgl_render.h"
#include "main/nml_model_set.h"
#include "main/xenoActor.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "main/optionsSceneReturn.h"
#include "main/xgl_cd.h"
#include "main/XenoActorEvent.h"
#include "main/xglCdReadRing.h"
#include "x3_memory.h"
#include "main/poolBlock.h"
#include "main/filter.h"
#include "x3_frame.h"

/* The event viewer: the player of the event files, its developer file menu and its debug display.
 *
 * Port: the original used fixed places of the console's memory: the scratchpad for the texts it formats, the upper
 * memory at 0xE00000 for the pool and the menu's text, 0x1F97000 for the menu's line table, and 0x980000 to 0xA40000
 * for the four read buffers of the event file. Here they are the places of x3_memory.h that stand for them. The
 * event block and the memory cursors are byte pointers. */

/* The work area of the formatted texts (the start of the scratchpad). */
#define EV_SCRATCH ((char *)x3_memScratchpadAt(0))

typedef struct {
    u8 tagBytes[40];
} TagTableBytes;

const TagTableBytes x3_gPoolTagMasks = {{0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                                      0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
                                      0xf0, 0xff, 0xff, 0xff, 0xf0, 0xff, 0xff, 0xff, 0xf0, 0xff,
                                      0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00}};

const TagTableBytes x3_gPoolExpectedTags = {{0x00, 0x00, 0x01, 0xcf, 0x01, 0x00, 0x01, 0xcf, 0x00, 0x01,
                                          0x01, 0xcf, 0x01, 0x01, 0x01, 0xcf, 0x02, 0x01, 0x01, 0xcf,
                                          0x00, 0x02, 0x01, 0xcf, 0x10, 0x02, 0x01, 0xcf, 0x20, 0x02,
                                          0x01, 0xcf, 0x00, 0x03, 0x01, 0xcf, 0xff, 0xff, 0xff, 0xff}};

/* JP: メモリがたりないくさい
 * EN: Looks like we're short on memory. */
const char x3_gLowMemoryMessageJp[24] = "\xa5"
                                     "\xe1"
                                     "\xa5"
                                     "\xe2"
                                     "\xa5"
                                     "\xea"
                                     "\xa4"
                                     "\xac"
                                     "\xa4"
                                     "\xbf"
                                     "\xa4"
                                     "\xea"
                                     "\xa4"
                                     "\xca"
                                     "\xa4"
                                     "\xa4"
                                     "\xa4"
                                     "\xaf"
                                     "\xa4"
                                     "\xb5"
                                     "\xa4"
                                     "\xa4"
                                     "";

extern u32 x3_gEventHeapSize;
void x3_assertFailed(const char *message, const char *file, int line);

typedef int s32;


/* Frees pool tags, last table entry first, until poolBlockLargestFree reports at least
 * `limit` free; then returns poolBlockAlloc of that free amount (0 when limit is 0). */
u8 *x3_xenoActorEventAllocStreamPool(u32 limit) {
    s32 tagMasks[10];
    s32 expectedTags[10];
    s32 *expected;
    s32 *walk;
    s32 tagSlot;
    s32 tagCount;
    u8 *fitResult;
    s32 endTag;
    s32 tagOffset;

    /* kept: the expected pointer is a separate variable; the array name decides the register order. */
    expected = expectedTags;
    memcpy(tagMasks, &x3_gPoolTagMasks, sizeof(x3_gPoolTagMasks));
    memcpy(expected, &x3_gPoolExpectedTags, sizeof(x3_gPoolExpectedTags));
    fitResult = 0;
    if (limit != 0) {
        x3_gEventHeapSize = limit;
        tagCount = 0;
        if (expected[0] != -1) {
            endTag = -1;
            walk = expected;
            do {
                walk++;
                tagCount++;
            } while (*walk != endTag);
        }
        if (x3_poolBlockLargestFree() >= x3_gEventHeapSize) {
        emitResult:
            fitResult = x3_poolBlockAlloc(x3_poolBlockLargestFree());
        } else {
            tagSlot = tagCount;
            for (;;) {
                tagSlot--;
                tagOffset = tagSlot;
                x3_poolReleaseMatching(1, expected[tagOffset], tagMasks[tagOffset]);
                x3_poolBlockWalkReport();
                if (x3_poolBlockLargestFree() >= x3_gEventHeapSize) {
                    goto emitResult;
                }
                if (tagSlot == 0) {
                    break;
                }
            }
        }
        if (fitResult == 0) {
            if (&x3_gLowMemoryMessageJp != 0) {
                /* JP: メモリがたりないくさい
                 * EN: Looks like we're short on memory. */
                x3_assertFailed(
                    "nTop!=0 || "
                    "!\"\245\341\245\342\245\352\244\254\244\277\244\352\244\312\244\244\244\257\244\265\244\244\"",
                    "EventViewer.euc.c", 0x51);
            }
        }
    }
    return fitResult;
}

extern u8 *x3_gEventBlock;
u8 *x3_xevResourceStreamLoad(void);
void x3_eventViewerSilenceSound(void);

/* Silences the sound; when mode bit 0x1 (the game's own event files) is set and mode bit 0x8 is clear, loads the event
 * resource stream if the file has a size, then adds mode bit 0x8. */
void x3_eventViewerCdPoll(void) {
    x3_eventViewerSilenceSound();
    if ((x3_xevModeIsGame() != 0) && !(x3_xevGetMode() & 8)) {
        if (x3_xglCdGetSectorAlignedFileSize() > 0) {
            x3_gEventBlock = x3_xevResourceStreamLoad();
        }
        x3_xevAddModeBits(8);
    }
}

char *x3_captionLoadFile(char *captionFileBuffer, const char *prefix, const char *name);
void x3_XenoActorReleaseAll(void);
unsigned char *x3_XenoActorPoolInitDefault(void);
void x3_XenoActorInitHeap(void *memory, int heapSize);
void x3_xglStudioReset(void);
void x3_setCurrentStudio(s32 studio_index);
void x3_xglStudioMainCameraInit(void);
void x3_xglCameraSetPadPort(XglCamera *camera, int port);
s32 x3_xglCdServiceIfPending(void);
void x3_xenoActorPlayAdxSound(const char *fileName);
void x3_eventViewerCdPoll(void);

/* The four read buffers of the event file, one quarter of the read area each (0x980000 to 0xA40000). */
#define EV_READ_BUFFER(n) ((XevCluster *)(x3_xevReadArea() + (n) * XEV_RING_BUFFER_BYTES))

/* Size of the event area at gEventBlock. */
#define EVENT_AREA_BYTES 0x80000
/* Dedicated cutscene actor matrix heap (RG heap 5): expanded from EVENT_AREA_BYTES - heapUsed
 * to cover larger 64-bit RgHeapBlock headers and TiSolverState records without shifting the
 * payload offset at gEventBlock + EVENT_AREA_BYTES. */
static _Alignas(16) u8 eventActorHeapBuffer[0x100000];

/* Event-player boot: resets actors and the studio, sets camera 2 on pad port 1, then loads the event file into the
 * event block (sized by xenoActorEventAllocStreamPool when the files are loose, or after the CD poll otherwise) and
 * starts the actor heap after it, reads the first chunk and starts the event ADX track. */
void x3_eventViewerBoot(void) {
    XglCamera *camera;
    u8 *eventAreaBase;

    camera = x3_xglStudioGetCamera2(0);
    x3_XenoActorReleaseAll();
    x3_XenoActorPoolInitDefault();
    x3_xglStudioReset();
    x3_setCurrentStudio(0);
    x3_xglStudioMainCameraInit();
    camera->cameraState = 1;
    x3_xglCameraSetPadPort(camera, 1);
    x3_xglCdSetReadBuffers(EV_READ_BUFFER(0), EV_READ_BUFFER(1), EV_READ_BUFFER(2), EV_READ_BUFFER(3));
    if (x3_xevModeLooseFiles() != 0 || x3_xevModeIsGame() == 0) {
        x3_xenoActorEventPrefetchBlock();
        eventAreaBase = x3_xenoActorEventAllocStreamPool(x3_gEventHeapSize - 0xFF);
        x3_gEventBlock = eventAreaBase;
        if (eventAreaBase == 0) {
            x3_assertFailed("g_pEvAddrTop!=0", "EventViewer.euc.c", 0xA8);
        }
        (void)x3_captionLoadFile((char *)x3_gEventBlock, "evt/", x3_xenoActorEventGetBufferC());
        x3_XenoActorInitHeap(eventActorHeapBuffer, sizeof(eventActorHeapBuffer));
        x3_xenoActorEventReadDispatch(x3_gEventBlock + EVENT_AREA_BYTES);
    } else if (x3_xevModeIsGame() != 0) {
        x3_eventViewerCdPoll();
        do {
        } while (x3_xglCdServiceIfPending() != 0);
        x3_xenoActorEventPrefetchBlock();
        if (x3_xglCdGetCachedFileSize() > 0) {
            (void)x3_captionLoadFile((char *)x3_gEventBlock, "evt/", x3_xenoActorEventGetBufferC());
            x3_XenoActorInitHeap(eventActorHeapBuffer, sizeof(eventActorHeapBuffer));
            x3_xenoActorEventReadDispatch(x3_gEventBlock + EVENT_AREA_BYTES);
            x3_poolBlockWalkReport();
        }
    }
    x3_xenoActorEventReadNextChunk();
    x3_xenoActorPlayAdxSound(x3_xenoActorEventGetBufferA());
    do {
    } while (x3_xglCdServiceIfPending() != 0);
}

void x3_xglFontPrintDirect(const char *text);
void x3_xglFontPrint(int x, int y, unsigned int color, const char *text);

/* Loading caption: draws `caption` at (10, 30), then NOW LOADING... at (300, 350), each with its font style string. */
void x3_eventViewerDrawCaption(const char *caption) {
    x3_xglFontPrint(0xA, 0x1E, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col60c000;");
    x3_xglFontPrintDirect(caption);
    x3_xglFontPrint(0x12C, 0x15E, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col304070;");
    x3_xglFontPrintDirect("NOW LOADING...");
}

static char **gEventViewerLineTable;

/* The line table of the file menu in upper memory: 256 pointers, then 256 lines of 128 bytes from +0x400, in an area
 * of 0x19000 bytes. */
#define EV_LINE_TABLE_ADDRESS 0x01F97000u
#define EV_LINE_TABLE_BYTES 0x19000
#define EV_LINE_TEXT_OFFSET 0x400

/* Reads the text file `path` into buffer and splits it into 128-byte lines (CR LF or LF)
 * in the table at 0x1F97000; returns the line count, or -1 when the read fails. */
s32 x3_eventViewerLoadLineFile(char *fileBuffer, const char *path) {
    s32 fileSize;
    s32 i;
    s32 lineCount;
    s32 column;
    char **lineTable;
    char *lineBuffer;

    fileSize = x3_xglCdGetFileSize(path);
    memset(fileBuffer, 0, fileSize);
    if (x3_xglCdReadFile(path, fileBuffer, 0, 0) <= 0) {
        return -1;
    }
    memset(x3_memUpperAt(EV_LINE_TABLE_ADDRESS), 0, EV_LINE_TABLE_BYTES);
    lineTable = (char **)x3_memUpperAt(EV_LINE_TABLE_ADDRESS);
    gEventViewerLineTable = lineTable;
    /* The table holds 8-byte pointers here, 256 of them fill 0x800 bytes, so the lines start after them. The
     * original's 4-byte pointers filled the first 0x400 bytes. */
    lineBuffer = (char *)lineTable + 2 * EV_LINE_TEXT_OFFSET;
    for (i = 0; i < 256; i++) {
        lineTable[i] = lineBuffer;
        lineBuffer += 128;
    }
    lineCount = 0;
    column = 0;
    for (i = 0; i < fileSize; i++) {
        if (fileBuffer[i] == '\r' && fileBuffer[i + 1] == '\n') {
            lineTable[lineCount][column] = 0;
            lineCount++;
            column = 0;
            lineTable = gEventViewerLineTable;
        } else if (fileBuffer[i] != '\n') {
            lineTable[lineCount][column] = fileBuffer[i];
            column++;
            lineTable = gEventViewerLineTable;
        }
    }
    lineTable[lineCount][column] = 0;
    return lineCount;
}

extern PadRecord x3_PadData[2];
#include "main/mcSaveImage.h" /* the option bytes are bytes of the save image */
extern u8 *x3_gEventHeapTopAddress;
extern char *x3_gEventViewerTextBuffer;
void x3_xglSleep(void);
void x3_xglCameraSetWindow(XglCamera *camera, int left, int top, int right, int bottom);
XglCamera *x3_xglStudioSelectGetActiveCamera(int studio_index);
void x3_studioCameraAt(XglCamera **camera, int index);
void x3_pxyEnableFlag8(void);
unsigned int x3_soundWorkBufferSize(unsigned int entryCount);
void *x3_soundWorkSource(s32 soundSlotNumber, void *workBuffer, s32 workBufferSize);
void x3_eventViewerResetStart(const char *eventName);
void x3_eventViewerRunEvent(const char *eventName);

/* The places in upper memory of the file menu: the text of the list, the top of the event heap and the pool the
 * menu builds before it plays an event (0x11B0000 bytes from 0xE00000). */
#define EV_TEXT_BUFFER_ADDRESS 0x00E00000u
#define EV_HEAP_TOP_ADDRESS 0x01FB0000u
#define EV_POOL_BYTES 0x011B0000u

/* The text buffer of the menu; the original's variable started at 0xE00000. */
static char *eventViewerTextBuffer(void) {
    if (x3_gEventViewerTextBuffer == 0) {
        x3_gEventViewerTextBuffer = x3_memUpperAt(EV_TEXT_BUFFER_ADDRESS);
    }
    return x3_gEventViewerTextBuffer;
}

/* Event file menu: draws the lines of evt.flist (15 per page) with the selected one
 * highlighted, moves the selection with the pad, and on pressed & 0xA0 loads the chosen
 * event and calls eventViewerRunEvent with its name; returns to the actor reset at the end. */
void x3_eventViewerFileMenu(void) {
    XglCamera *camera;
    char *listText;
    char pathBuffer[0x100];
    s32 lineCount;
    s32 selectedLine;
    s32 pageIndex;
    s32 pageStart;
    s32 pageEnd;
    s32 lastLine;
    s32 line;
    u32 reservedSize;

    selectedLine = 0;
    camera = x3_xglStudioGetCamera2(0);
    listText = eventViewerTextBuffer();
    x3_xglSleep();
    x3_xglSleep();
    lineCount = x3_eventViewerLoadLineFile(listText, "evt\\.flist");
    if (lineCount >= 0) {
        x3_gSubtitlesOption[0] = 1;
        if ((x3_PadData[0].heldAndPressed & 0x08000100) != 0x08000100) {
            lastLine = lineCount - 1;
            do {
                x3_studioCameraAt(&camera, 0);
                x3_pxyEnableFlag8();
                x3_xglRenderIoBegin();
                pageIndex = selectedLine / 15;
                pageStart = pageIndex * 15;
                pageEnd = (pageIndex + 1) * 15;
                if (x3_PadData[0].directionRepeated & 0x1000) {
                    selectedLine--;
                    if (selectedLine < pageStart) {
                        selectedLine = pageStart + 14;
                    }
                    if (selectedLine >= lineCount) {
                        selectedLine = lastLine;
                    }
                }
                if (x3_PadData[0].directionRepeated & 0x4000) {
                    selectedLine++;
                    if (selectedLine >= pageEnd) {
                        selectedLine = pageStart;
                    }
                    if (selectedLine >= lineCount) {
                        selectedLine = pageStart;
                    }
                }
                if (x3_PadData[0].directionRepeated & 0x8000) {
                    selectedLine -= selectedLine % 15;
                    selectedLine -= 15;
                    if (selectedLine < 0) {
                        selectedLine = lastLine;
                    }
                }
                if (x3_PadData[0].directionRepeated & 0x2000) {
                    selectedLine -= selectedLine % 15;
                    selectedLine += 15;
                    if (selectedLine >= lineCount) {
                        selectedLine = 0;
                    }
                }
                line = pageStart;
                sprintf(EV_SCRATCH, "%2d / %2d", pageIndex + 1, lastLine / 15 + 1);
                x3_xglFontPrint(0xA, 5, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;");
                x3_xglFontPrintDirect(EV_SCRATCH);
                for (; line < pageEnd && line < lineCount; line++) {
                    if (line == selectedLine) {
                        x3_xglFontPrint(0xA, (selectedLine - pageStart) * 20 + 0x1E, 0xFFFFFF,
                                     "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col60c000;");
                    } else {
                        x3_xglFontPrint(0xA, (line - pageStart) * 0x14 + 0x1E, 0xFFFFFF,
                                     "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;");
                    }
                    x3_xglFontPrintDirect(gEventViewerLineTable[line]);
                }
                if (x3_PadData[0].pressed & 0xA0) {
                    sprintf(pathBuffer, "evt\\%s", gEventViewerLineTable[selectedLine]);
                    {
                        x3_gEventViewerTextBuffer = x3_memUpperAt(EV_TEXT_BUFFER_ADDRESS);
                        x3_gEventHeapTopAddress = x3_memUpperAt(EV_HEAP_TOP_ADDRESS);
                        x3_gEventHeapSize = EV_POOL_BYTES;
                        x3_poolInit(x3_memUpperAt(X3_UPPER_POOL), EV_POOL_BYTES);
                    }
                    reservedSize = x3_soundWorkBufferSize(8);
                    x3_soundWorkSource(1, x3_poolBlockAlloc(reservedSize), reservedSize);
                    x3_gEventHeapSize = x3_gEventHeapSize - reservedSize;
                    if (x3_PadData[0].pressed & 0x80) {
                        x3_xevSetMode(0x32);
                    } else if (x3_PadData[0].held & 1) {
                        x3_xevSetMode(0x13);
                    } else {
                        x3_xevSetMode(0x12);
                    }
                    x3_eventViewerDrawCaption(gEventViewerLineTable[selectedLine]);
                    x3_xglSleep();
                    x3_eventViewerDrawCaption(gEventViewerLineTable[selectedLine]);
                    x3_xglSleep();
                    x3_eventViewerDrawCaption(gEventViewerLineTable[selectedLine]);
                    x3_xglSleep();
                    x3_eventViewerResetStart(gEventViewerLineTable[selectedLine]);
                    x3_eventViewerCdPoll();
                    x3_eventViewerRunEvent(gEventViewerLineTable[selectedLine]);
                }
                camera->cameraState = 1;
                x3_xglRenderClearFrame();
                x3_xglCameraSetWindow(x3_xglStudioSelectGetActiveCamera(0), 0, 0x1C, 0x200, 0x15C);
                x3_xglSleep();
            } while ((x3_PadData[0].heldAndPressed & 0x08000100) != 0x08000100);
        }
        x3_XenoActorReleaseAll();
        x3_xglRenderClearFrame();
        x3_xglCameraSetWindow(x3_xglStudioSelectGetActiveCamera(0), 0, 0, 0x200, 0x1C0);
    }
}

typedef long long s64;

extern s32 x3_gEventViewerDisplayMode;
s32 x3_xenoActorEventGetCurrentRangeLength(void);
s32 x3_xevFrameStatusLowBitSet(void);
s32 x3_xevCurrentCut(void);
s32 x3_xenoActorEventGetCurrentDataBase(void);
s32 x3_xenoActorEventGetMemorySizeA(void);
s32 x3_xenoActorEventGetMemorySizeB(void);
s32 x3_xenoActorEventGetMemorySizeC(void);
s32 x3_xenoActorEventGetGameModeMemorySize(void);
s32 x3_xenoActorEventCountInactive(void);
s32 x3_xenoActorEventCountActive(void);
s32 x3_xenoActorEventGetEffectCapacity(void);
s32 x3_xenoActorEventGetCurrentField38(void);
s32 x3_xenoActorEventGetCurrentField18(void);
s32 x3_xenoActorEventGetCurrentField30(void);
s32 x3_xevGetDisplayCounter(void);
s32 x3_debugDrawStringShadow(const char *text, s32 x, s32 y, f32 weight, s32 kind, s32 count, s32 mode);

/* Two-digit BCD of frameNumber / 1800 (frames at 30 per second, so whole minutes): the first field of the debug TIME
 * line. */
static __inline__ s32 evBcdMinutes(s32 frameNumber) {
    s32 minuteField = frameNumber / 1800;
    return ((minuteField / 10) << 4) + (minuteField % 10);
}

/* Two-digit BCD of (frameNumber / 30) % modulus: the seconds field of the TIME line (the caller passes 60). */
static __inline__ s32 evBcdSeconds(s32 frameNumber, s32 modulus) {
    s32 secondField = (frameNumber / 30) % modulus;
    return ((secondField / 10) << 4) + (secondField % 10);
}

/* Two-digit BCD of frameNumber % 30: the frame field of the TIME line. */
static __inline__ s32 evBcdFrames(s32 frameNumber) {
    s32 remainder = frameNumber % 30;
    return ((remainder / 10) << 4) + (remainder % 10);
}

/* Reinterprets the 64-bit pattern `bits` as a double (through a union, no conversion). */
static __inline__ double dbits_to_f64(s64 bits) {
    union {
        double asDouble;
        s64 asBits;
    } u;
    u.asBits = bits;
    return u.asDouble;
}

/* Reinterprets the double `doubleValue` as its 64-bit pattern (through a union, no conversion). */
static __inline__ s64 f64_to_dbits(double doubleValue) {
    union {
        double asDouble;
        s64 asBits;
    } u;
    u.asDouble = doubleValue;
    return u.asBits;
}

s32 x3_xevGetGlobalFrame(void);

/* Event-viewer debug HUD: prints the frame, CUT, TIME, DISP and the MB figures of the
 * CD stream (memStat*) or of the heap (mapCount, objCount, effCount), each in a fixed screen
 * position; the warning line colours by the memory left under memLimitMB. */
void x3_eventViewerDebugHud(void) {
    s32 allCapacity;
    s32 frameNumber;
    s32 rangeLength;
    s32 readyBitSet;
    s32 driveBitSet;
    s32 cutCount;
    s32 streamDataBase;
    const char *eventBufferC;
    s32 mapCapacity;
    s32 objCapacity;
    s32 effCapacity;
    s32 mapUsed;
    s32 effUsed;
    s64 memBits;
    f32 memUsedMB;
    f32 textScale;
    f32 memStat248;
    f32 memStat244;
    f32 memStat240;
    f32 memStat23C;
    f32 memLimitMB;
    f32 roundHalf;
    const char *memFormat;

    frameNumber = x3_xevGetGlobalFrame();
    rangeLength = x3_xenoActorEventGetCurrentRangeLength();
    readyBitSet = x3_xevFrameStatusLowBitSet();
    driveBitSet = x3_xevModeIsGame();
    cutCount = x3_xevCurrentCut();
    streamDataBase = (s32)(f32)x3_xenoActorEventGetCurrentDataBase();
    roundHalf = 0.5f;
    memStat23C = (f32)x3_xenoActorEventGetMemorySizeA() * 9.5367431640625e-07f;
    memLimitMB = 17.6875f;
    memStat240 = (f32)x3_xenoActorEventGetMemorySizeB() * 9.5367431640625e-07f;
    memStat244 = (f32)x3_xenoActorEventGetMemorySizeC() * 9.5367431640625e-07f;
    memStat248 = (f32)x3_xenoActorEventGetGameModeMemorySize() * 9.5367431640625e-07f;
    eventBufferC = x3_xenoActorEventGetBufferC();
    sprintf(EV_SCRATCH, "%s", eventBufferC);
    x3_debugDrawStringShadow(EV_SCRATCH, 10, 2, 1.7f, 0xFFF06060, 0xFFFFFF, 1);
    if (cutCount < 0) {
        cutCount = 0;
    }
    if (cutCount >= 0) {
        sprintf(EV_SCRATCH, "CUT %d", cutCount);
        x3_debugDrawStringShadow(EV_SCRATCH, 10, 20, 1.2f, 0xFFF06060, 0xFFFFFF, 1);
    }
    memUsedMB = 1.2f;
    sprintf(EV_SCRATCH, "FRAME %4d / %4d", frameNumber, rangeLength);
    x3_debugDrawStringShadow(EV_SCRATCH, 100, 2, memUsedMB, -1, 0xFFFFFF, 1);
    sprintf(EV_SCRATCH, "TIME %2x/%2x/%2x", evBcdMinutes(frameNumber), evBcdSeconds(frameNumber, 60),
            evBcdFrames(frameNumber));
    x3_debugDrawStringShadow(EV_SCRATCH, 250, 15, memUsedMB, -1, 0xFFFFFF, 1);
    sprintf(EV_SCRATCH, "DISP   %3d / 30", 30 - x3_xevGetDisplayCounter());
    x3_debugDrawStringShadow(EV_SCRATCH, 100, 15, memUsedMB, -1, 0xFFFFFF, 1);
    if (x3_gEventViewerDisplayMode == 2) {
        if (readyBitSet != 0) {
            sprintf(EV_SCRATCH, "LIGHT EVENT");
        } else {
            sprintf(EV_SCRATCH, "LIGHT CF");
        }
        x3_debugDrawStringShadow(EV_SCRATCH, 330, 380, 1.2f, -1, 0xFFFFFF, 1);
        if (driveBitSet != 0) {
            sprintf(EV_SCRATCH, "READ VCD");
        } else {
            sprintf(EV_SCRATCH, "READ EV_EP3");
        }
        textScale = 1.2f;
        x3_debugDrawStringShadow(EV_SCRATCH, 330, 395, textScale, -1, 0xFFFFFF, 1);
        sprintf(EV_SCRATCH, "STREAM %6d Byte", streamDataBase);
        x3_debugDrawStringShadow(EV_SCRATCH, 330, 410, textScale, -1, 0xFFFFFF, 1);
        if (x3_xevModeIsGame() != 0) {
            memUsedMB = memStat248 + roundHalf;
            if (memLimitMB < memStat248 + 2.0f) {
                {
                    const char *allFormat = "ALL %2.2f / %2.2fMB";
                    sprintf(EV_SCRATCH, allFormat, memUsedMB, 17.6875);
                }
                x3_debugDrawStringShadow(EV_SCRATCH, 150, 380, textScale, 0xFF0000FF, 0xFFFFFF, 1);
            } else if (memLimitMB < memStat248 + 5.0f) {
                {
                    const char *allFormat = "ALL %2.2f / %2.2fMB";
                    sprintf(EV_SCRATCH, allFormat, memUsedMB, 17.6875);
                }
                x3_debugDrawStringShadow(EV_SCRATCH, 150, 380, textScale, 0xFF00FFFF, 0xFFFFFF, 1);
            } else {
                {
                    const char *allFormat = "ALL %2.2f / %2.2fMB";
                    sprintf(EV_SCRATCH, allFormat, memUsedMB, 17.6875);
                }
                x3_debugDrawStringShadow(EV_SCRATCH, 150, 380, textScale, -1, 0xFFFFFF, 1);
            }
            {
                const char *matFormat;
                matFormat = "MAT %2.2f / %2.2fMB";
                memBits = f64_to_dbits(memUsedMB);
                memUsedMB = 1.2f;
                sprintf(EV_SCRATCH, matFormat, 0.5, dbits_to_f64(memBits));
            }
            {
                const char *xepFormat = "XEP %2.2f / %2.2fMB";
                x3_debugDrawStringShadow(EV_SCRATCH, 150, 395, memUsedMB, -1, 0xFFFFFF, 1);
                sprintf(EV_SCRATCH, xepFormat, memStat248, dbits_to_f64(memBits));
            }
            x3_debugDrawStringShadow(EV_SCRATCH, 150, 410, memUsedMB, -1, 0xFFFFFF, 1);
        } else {
            s32 objUsed;
            mapCapacity = x3_xenoActorEventCountInactive();
            objCapacity = x3_xenoActorEventCountActive();
            effCapacity = x3_xenoActorEventGetEffectCapacity();
            allCapacity = mapCapacity + objCapacity + effCapacity;
            mapUsed = x3_xenoActorEventGetCurrentField38();
            objUsed = x3_xenoActorEventGetCurrentField18();
            effUsed = x3_xenoActorEventGetCurrentField30();
            memUsedMB = memStat23C + memStat240 + memStat244 + roundHalf;
            sprintf(EV_SCRATCH, "ALL %3d / %3d", objUsed + mapUsed + effUsed, allCapacity);
            x3_debugDrawStringShadow(EV_SCRATCH, 20, 380, textScale, -1, 0xFFFFFF, 1);
            sprintf(EV_SCRATCH, "OBJ %3d / %3d", objUsed, objCapacity);
            x3_debugDrawStringShadow(EV_SCRATCH, 20, 395, textScale, -1, 0xFFFFFF, 1);
            sprintf(EV_SCRATCH, "MAP %3d / %3d", mapUsed, mapCapacity);
            x3_debugDrawStringShadow(EV_SCRATCH, 20, 410, textScale, -1, 0xFFFFFF, 1);
            sprintf(EV_SCRATCH, "EFF %3d / %3d", effUsed, effCapacity);
            x3_debugDrawStringShadow(EV_SCRATCH, 20, 425, textScale, -1, 0xFFFFFF, 1);
            if (memLimitMB < memUsedMB + 2.0f) {
                double limitMB = 17.6875;
                memFormat = "MEM %2.2f / %2.2fMB";
                sprintf(EV_SCRATCH, memFormat, memUsedMB, limitMB);
                x3_debugDrawStringShadow(EV_SCRATCH, 150, 380, textScale, 0xFF0000FF, 0xFFFFFF, 1);
            } else if (memLimitMB < memUsedMB + 5.0f) {
                double limitMB = 17.6875;
                {
                    const char *memLineFormat = "MEM %2.2f / %2.2fMB";
                    memBits = f64_to_dbits(memUsedMB);
                    sprintf(EV_SCRATCH, memLineFormat, dbits_to_f64(memBits), limitMB);
                }
                x3_debugDrawStringShadow(EV_SCRATCH, 150, 380, textScale, 0xFF00FFFF, 0xFFFFFF, 1);
            } else {
                {
                    const char *memLineFormat = "MEM %2.2f / %2.2fMB";
                    memBits = f64_to_dbits(memUsedMB);
                    sprintf(EV_SCRATCH, memLineFormat, dbits_to_f64(memBits), 17.6875);
                }
                x3_debugDrawStringShadow(EV_SCRATCH, 150, 380, textScale, -1, 0xFFFFFF, 1);
            }
            {
                float lineScale;

                sprintf(EV_SCRATCH, "    %2.2f / %2.2fMB", (double)memStat23C, (double)memUsedMB);
                lineScale = 1.2f;
                x3_debugDrawStringShadow(EV_SCRATCH, 150, 395, lineScale, -1, 0xFFFFFF, 1);
                sprintf(EV_SCRATCH, "    %2.2f / %2.2fMB", memStat240, (double)memUsedMB);
                x3_debugDrawStringShadow(EV_SCRATCH, 150, 410, lineScale, -1, 0xFFFFFF, 1);
                sprintf(EV_SCRATCH, "    %2.2f / %2.2fMB", memStat244, (double)memUsedMB);
                x3_debugDrawStringShadow(EV_SCRATCH, 150, 425, lineScale, -1, 0xFFFFFF, 1);
            }
        }
    }
    if (x3_xevModeIsGame() != 0) {
        memUsedMB = memStat248 + roundHalf;
    } else {
        memUsedMB = memStat23C + memStat240 + memStat244 + roundHalf;
    }
    if (memLimitMB < memUsedMB + 2.0f) {
        sprintf(EV_SCRATCH, "WARNING BREAK CF MAP MEM");
        x3_debugDrawStringShadow(EV_SCRATCH, 100, 30, 1.2f, 0xFF0000FF, 0xFFFFFF, 1);
    } else if (memLimitMB < memUsedMB + 5.0f) {
        sprintf(EV_SCRATCH, "WARNING BREAK CF MEM");
        x3_debugDrawStringShadow(EV_SCRATCH, 100, 30, 1.2f, 0xFF00FFFF, 0xFFFFFF, 1);
    }
}

void x3_gameClearRuntimeFlag(void);
void x3_xglFontSelectFinalCallback(int mode);
void x3_captionStepText(int frame, unsigned char drawText);
extern s32 x3_gEventViewerPaused;
void x3_eventViewerFrameCallback(XglPacket *packet);

/* Frame callback of the event player: either selects the final font callback (paused outside display mode 2) or
 * clears the game runtime flag, steps the captions and flushes the font.
 *
 * Port: the original first wrote a packet that set the scissor of the first drawing context to the whole picture
 * (0..512 x 0..448). Every draw of the port carries its own scissor, and the draws after it set theirs, so the packet
 * has nothing to do here. */
void x3_eventViewerFrameCallback(XglPacket *packet) {
    (void)packet;
    if (x3_gEventViewerPaused != 0 && x3_gEventViewerDisplayMode != 2) {
        x3_xglFontSelectFinalCallback(1);
    } else {
        x3_gameClearRuntimeFlag();
    }
    x3_captionStepText(x3_xevGetGlobalFrame(), x3_gEventViewerDisplayMode != 2);
    x3_xglFontFlush();
}

extern s32 x3_gEventViewerWindowTop;

/* Resets the player: loads font 0, waits for the CD service, sets the window top to 0x37, resets the GIF
 * timings and the actor pool, resets the event mode word to the game mode, then clears the display mode, pause and
 * event block globals. */
void x3_eventViewerReset(void) {
    x3_xglFontLoad(0, 0);
    do {

    } while (x3_xglCdServiceIfPending() != 0);
    x3_gEventViewerWindowTop = 0x37;
    x3_gifStateResetTimings();
    x3_XenoActorPoolInitDefault();
    x3_xevResetGameMode();
    x3_gEventViewerDisplayMode = 0;
    x3_gEventViewerPaused = 0;
    x3_gEventBlock = 0;
}


/* Per-frame render: clears the frame, turns the state exchange on (display mode 0) or off, applies the state override,
 * then sets the window from gEventViewerWindowTop. */
void x3_eventViewerRender(void) {
    XglCamera *camera;
    s32 windowTop;
    x3_xglRenderClearFrame();
    if (x3_gEventViewerDisplayMode == 0) {
        x3_stateExchangeOn();
    } else {
        x3_stateExchangeOff();
    }
    x3_stateExchangeOverrideSet();
    camera = x3_xglStudioSelectGetActiveCamera(0);
    windowTop = x3_gEventViewerWindowTop;
    x3_xglCameraSetWindow(camera, 0, windowTop, 0x200, windowTop + 0x140);
}

/* Empty per-frame hook, called between eventViewerRender and eventViewerPauseToggle. */
void x3_eventViewerNoop(void) {}

extern signed char x3_gVsyncsPerFrame;
extern s32 x3_gEventViewerFrameAdvanced;

/* Runs the event frame update once or more per frame by the frame status word (bit 0x2 ends the frame early, bit 0x100
 * sets gEventViewerFrameAdvanced, bit 0x40 and frameStatusMask 0x24 gate the extra updates) and advances the event
 * counters (the original passed the pause state, which xenoActorEventAdvanceCounters does not take). gVsyncsPerFrame
 * becomes 4 in the four-blank pacing mode, else 2. */
void x3_eventViewerFrameStep(void) {
    s32 frameStatusMask = 0x24;
    s32 i;

    x3_gEventViewerFrameAdvanced = 0;
    if (x3_xevGetFrameStatus() & 2) {
        return;
    }
    x3_xenoActorEventFrameUpdate(x3_gEventViewerPaused);
    if (x3_xevGetFrameStatus() & 0x100) {
        x3_gEventViewerFrameAdvanced = 1;
    }
    if (x3_xevHalfRateMode()) {
        x3_gVsyncsPerFrame = 4;
        x3_xenoActorEventAdvanceCounters();
        if (x3_xevGetFrameStatus() & 2) {
            return;
        }
        x3_xenoActorEventFrameUpdate(x3_gEventViewerPaused);
        if (x3_xevGetFrameStatus() & 0x100) {
            x3_gEventViewerFrameAdvanced = 1;
        }
    } else {
        x3_gVsyncsPerFrame = 2;
    }
    if (x3_xevGetFrameStatus() & 0x40) {
        if (x3_xevGetFrameStatus() & 2) {
            return;
        }
        x3_xenoActorEventFrameUpdate(x3_gEventViewerPaused);
        if (x3_xevGetFrameStatus() & 0x100) {
            x3_gEventViewerFrameAdvanced = 1;
        }
        if (x3_xevHalfRateMode()) {
            x3_xenoActorEventAdvanceCounters();
            if (x3_xevGetFrameStatus() & 2) {
                return;
            }
            x3_xenoActorEventFrameUpdate(x3_gEventViewerPaused);
            if (x3_xevGetFrameStatus() & 0x100) {
                x3_gEventViewerFrameAdvanced = 1;
            }
        }
    }
    if ((x3_xevGetFrameStatus() & frameStatusMask) != frameStatusMask) {
        return;
    }
    for (i = 0; i < 3; i++) {
        if (x3_xevGetFrameStatus() & 2) {
            return;
        }
        x3_xenoActorEventFrameUpdate(x3_gEventViewerPaused);
        if (x3_xevGetFrameStatus() & 0x100) {
            x3_gEventViewerFrameAdvanced = 1;
        }
    }
}

void x3_XenoActorSetHoldFlag(void);
void x3_XenoActorClearHoldFlag(void);
s32 x3_seVoiceStartDriver(s32 voice);
void x3_soundSlotSetPause(int soundSlotNumber, int level);
void x3_xglRenderIoEnd(void);
extern s32 x3_gEventViewerHoldFlag;

/* Per-frame pause toggle: PAD pressed & 0x800 flips gEventViewerPaused between running (0) and
 * paused (1) with the sound pause; draws the render IO begin or end by that state. */
void x3_eventViewerPauseToggle(void) {
    if (x3_gEventViewerPaused != 0) {
        x3_XenoActorSetHoldFlag();
        x3_gEventViewerHoldFlag = 1;
    } else {
        x3_XenoActorClearHoldFlag();
        x3_gEventViewerHoldFlag = 0;
    }
    if (x3_gEventViewerFrameAdvanced == 0) {
        x3_XenoActorSetHoldFlag();
    }
    if (x3_gEventViewerPaused == 2) {
        x3_gEventViewerPaused = 1;
    }
    if (x3_PadData[0].pressed & 0x800) {
        x3_seVoiceStartDriver(26);
        if (x3_gEventViewerPaused == 1) {
            x3_gEventViewerPaused = 0;
            x3_xglClockShiftStartTime();
            x3_soundSlotSetPause(1, 0);
        } else {
            x3_gEventViewerPaused = 1;
            x3_xglClockSampleDayTime();
            x3_soundSlotSetPause(1, 1);
        }
    }
    if (x3_gEventViewerPaused == 0) {
        x3_xglRenderIoBegin();
    } else {
        x3_xglRenderIoEnd();
    }
}

void x3_caption_rewind(void);
void x3_xenoActorPlayBufferedAdx(void);

/* Returns 1 when the event is over (frame status bit 0x2 set and mode bit 0x2, the loop request, clear); with the loop
 * request it rewinds the captions and the read ring and restarts the event track. */
s32 x3_eventViewerIsFinished(void) {
    if (x3_xevGetFrameStatus() & 2) {
        if ((x3_xevGetMode() & 2) == 0) {
            return 1;
        }
        x3_caption_rewind();
        x3_xglCdInitReadRing();
        x3_xenoActorPlayBufferedAdx();
    }
    return 0;
}

/* The original had here eventViewerSendBitbltChain, a copy of the work buffer to the display buffer through a packet
 * of the graphics chip sent from the scratchpad. Nothing called it, and the port has no such buffers, so it is not
 * kept. */

/* The frame callback of the screen that runs: the final packet callback at +0x60 of the render state block
 * (gStateFrameCallbacks in the original). */
#define EV_FRAME_CALLBACK_SLOT ((0x60 - 0x1C) / 4)
#define gStateFrameCallback (x3_gRenderStateBlock.finalPacketCallbacks[EV_FRAME_CALLBACK_SLOT])

void x3_xglRenderLockSet(void);
void x3_xglRenderHoldSet(void);
void x3_xglRenderHoldClear(void);
void x3_xglRenderLockClear(void);
void x3_stateExchangeOverrideClear(void);


/* Leaves the event viewer: waits for the CD, releases the actors and resets the callbacks,
 * read buffers and studio state, then restores the lock, hold and exchange overrides. */
void x3_eventViewerStop(void) {
    do {
    } while (x3_xglCdServiceIfPending() != 0);
    x3_xglSleep();
    x3_XenoActorReleaseAll();
    x3_xevResetGameMode();
    x3_xglRenderClearFrame();
    gStateFrameCallback = 0;
    x3_xglCameraSetWindow(x3_xglStudioSelectGetActiveCamera(0), 0, 0, 0x200, 0x1C0);
    x3_slotSystemInit();
    x3_gifStateResetTimings();
    x3_gVsyncsPerFrame = 2;
    x3_eventViewerSilenceSound();
    x3_poolBlockFree(x3_gEventBlock);
    x3_gEventBlock = 0;
    x3_gameClearRuntimeFlag();
    x3_gEventHeapSize = EV_POOL_BYTES;
    x3_gEventViewerTextBuffer = x3_memUpperAt(EV_TEXT_BUFFER_ADDRESS);
    x3_gEventHeapTopAddress = x3_memUpperAt(EV_HEAP_TOP_ADDRESS);
    x3_xglFontFlush();
    x3_xglRenderLockSet();
    x3_xglRenderHoldSet();
    x3_xglRenderScaledModeSet(1);
    x3_xglRenderHoldClear();
    x3_xglRenderLockClear();
    x3_stateExchangeOverrideClear();
    x3_xglFontLoad(1, 0);
}

void x3_eventViewerReset(void);

/* Resets the viewer, then opens the event named by eventName (the file-list line the menu passed). */
void x3_eventViewerResetStart(const char *eventName) {
    x3_eventViewerReset();
    x3_xenoActorEventOpenFile(eventName);
}

void x3_sefResetEffectSystem(void);
void x3_sefSetSceneMode(s32 sceneMode);
void x3_sefResetEffectWorld(void);

/* Event player start: clears the render movie-active flag, installs eventViewerFrameCallback as the frame callback,
 * resets the effect world and system, sets scene mode 2 and the sound slot 1 volume. */
void x3_eventViewerInit(void) {
    x3_xglRenderScaledModeSet(0);
    gStateFrameCallback = x3_eventViewerFrameCallback;
    x3_gifStateResetTimings();
    x3_sefResetEffectWorld();
    x3_sefResetEffectSystem();
    x3_sefSetSceneMode(2);
    x3_soundSlotSetVolume(1, 0x7F, 0);
}

void exit(int status) __attribute__((noreturn));
void x3_gameAbortRequest(void);
void x3_XenoActorDoit(void);
void x3_XenoActorDisp(void);
void x3_sefFrameUpdate(void);

const char x3_gEventViewerInitText[16] = "$init;";

/*
 * PORT: a frame that holds no start of a logic frame draws the event scene again as the logic
 * frame before it left it, with no time gone by (x3_StepDrawRun): the cameras and the actors at
 * the part of the logic frame that the picture shows (whole on a camera cut), the settings of the
 * model library's frame that the logic frame gave, and in the render step what the logic frame's
 * hooks (captions, effects, filters) and text drew.
 */
static int eventViewerCutFrame;

static void eventViewerDrawRun(void) {
    const float shown = eventViewerCutFrame ? 1.0f : x3_StepReached;

    x3_StepDrawRun = 1;
    x3_StepShown = shown;
    x3_xglStudioStepShow(shown);
    x3_pxyFrameSettingsAgain();
    x3_XenoActorDrawAgainBegin();
    x3_XenoActorDisp();
    if (x3_gEventViewerHoldFlag != 1) {
        x3_sefFrameUpdate();
    }
    x3_xglSleepFrame();
    x3_StepDrawRun = 0;
}

/* Plays the event eventName. Unless mode bit 0x10 is set it exits when the name differs from buffer C of the event
 * descriptor; otherwise it starts the player and runs the frame loop until the event ends, START+SELECT soft-resets
 * or the pause button of the paused player ends it, then leaves through eventViewerStop.
 *
 * PORT: a frame shorter than a logic frame advances in pieces (zstep.h). The event player runs its logic frame on the
 * piece that starts one, and a frame that holds no start of a logic frame runs the draw code again
 * (eventViewerDrawRun). A camera cut frame shows whole (1.0f) so cameras and actors snap crisply across cuts. */
static int sEventViewerRunning = 0;

int x3_eventViewerIsRunning(void) {
    return sEventViewerRunning;
}

void x3_eventViewerRunEvent(const char *eventName) {
    XglCamera *camera;
    s32 syncFlag;
    s32 ranFrame;
    s32 prevCut;
    s32 cut;

    sEventViewerRunning = 1;
    camera = x3_xglStudioGetCamera2(0);
    x3_poolBlockWalkReport();
    do {
        if ((x3_xevGetMode() & 0x10) == 0 && strcmp(x3_xenoActorEventGetBufferC(), eventName) != 0) {
            exit(1);
            x3_gameAbortRequest();
        } else {
            syncFlag = 1;
            ranFrame = 0;
            prevCut = -2;
            eventViewerCutFrame = 0;
            x3_eventViewerInit();
            x3_eventViewerBoot();
            x3_xglStudioStepScene(1);
            for (;;) {
                if (!x3_xglStepFrameBegin()) {
                    eventViewerDrawRun();
                    continue;
                }
                if (ranFrame != 0 && x3_eventViewerIsFinished() != 0) {
                    break;
                }
                if ((x3_PadData[0].heldAndPressed & 0x0800010CULL) == 0x0800010CULL) {
                    x3_gameAbortRequest();
                    break;
                }
                if (x3_gEventViewerPaused != 0 && (x3_PadData[0].pressed & 0x10)) {
                    x3_xglClockShiftStartTime();
                    x3_seVoiceStartDriver(2);
                    break;
                }
                x3_eventViewerRender();
                x3_eventViewerNoop();
                /* The original passed camera, which eventViewerPauseToggle does not take. */
                x3_eventViewerPauseToggle();
                x3_xevStepCutBegin();
                x3_eventViewerFrameStep();
                cut = x3_xevEvaluatedCut();
                x3_XenoActorDoit();
                /* PORT: keep the logic frame's cameras before XenoActorDisp so model/map culling uses
                 * the exact picture camera that pxyFlush draws with, and detect unlisted cuts before
                 * choosing x3_StepShown. */
                x3_xglStudioStepKeep(x3_xglStepLogicFrame());
                eventViewerCutFrame = x3_xevStepCutHit() || (cut != prevCut) || x3_xglStudioStepCut(0);
                prevCut = cut;
                if (eventViewerCutFrame) {
                    x3_frame_camera_cut();
                }
                {
                    const float shown = eventViewerCutFrame ? 1.0f : x3_StepReached;

                    x3_StepShown = shown;
                    /* PORT: keep the model library's pre-draw frame settings before XenoActorDisp so drawFlags
                     * bits set during model submission are not leaked into the start of draw runs. */
                    if (zstep_active()) {
                        x3_pxyFrameSettingsKeep();
                    }
                    x3_xglStudioStepShow(shown);
                    x3_XenoActorDisp();
                    if (x3_gEventViewerHoldFlag != syncFlag) {
                        /* PORT: sefRunEffectStep reads the active camera for camera-drift / emitters, so
                         * restore the logic camera around the logic-frame effect step, then re-apply the
                         * picture camera for x3_xglSleepFrame's render pass. */
                        x3_xglStudioStepRestore();
                        x3_sefFrameUpdate();
                        x3_xglStudioStepShow(shown);
                    }
                }
                ranFrame = 1;
                x3_xglSleepFrame();
            }
            x3_xglStudioStepScene(0);
            x3_StepShown = 1.0f;
            eventViewerCutFrame = 0;
        }
        x3_eventViewerStop();
    } while (0);
    sEventViewerRunning = 0;
    x3_xglFontPrintDirect(x3_gEventViewerInitText);
    x3_poolBlockWalkReport();
}

u8 *x3_gEventBlock = 0;
s32 x3_gEventViewerDisplayMode = 1;
s32 x3_gEventViewerPaused = 0;
s32 x3_gEventViewerHoldFlag = 0;
s32 x3_gEventViewerFrameAdvanced = 0;
s32 x3_gEventViewerWindowTop = 0x37;
u32 x3_gEventHeapSize = 0x011B0000;
/* The menu's text buffer and the event heap top, at 0xE00000 and 0x1FB0000 of upper memory in the original. They are
 * set from upper memory when the menu first needs them. */
char *x3_gEventViewerTextBuffer = 0;
u8 *x3_gEventHeapTopAddress = 0;
