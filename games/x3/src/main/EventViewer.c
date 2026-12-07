#include "common.h"
#include "main/sound_driver.h"
#include "main/xgl_font.h"

#include "main/xgl_2.h"
#include "main/xgl_pad.h"
#include "gs.h"
#include "main/xgl_render.h"
#include "main/optionsSceneReturn.h"

/* One value of the scratchpad block at 0x70000000 (the effect work area). */
#define SEF_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))
typedef unsigned char u8;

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

s32 x3_poolReleaseMatching(s32 fieldNumber, s32 expected, s32 mask);
void x3_poolBlockWalkReport();
u32 x3_poolBlockLargestFree(void);
s32 x3_poolBlockAlloc(u32);

/* Frees pool tags, last table entry first, until poolBlockLargestFree reports at least
 * `limit` free; then returns poolBlockAlloc of that free amount (0 when limit is 0). */
s32 x3_xenoActorEventAllocStreamPool(u32 limit) {
    s32 tagMasks[10];
    s32 expectedTags[10];
    s32 *expected;
    s32 *walk;
    s32 tagSlot;
    s32 tagCount;
    s32 fitResult;
    s32 endTag;
    s32 tagOffset;

    /* kept: the expected pointer is a separate variable; the array name decides the register order. */
    expected = expectedTags;
    *(TagTableBytes *)tagMasks = x3_gPoolTagMasks;
    *(TagTableBytes *)expected = x3_gPoolExpectedTags;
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
                tagOffset = tagSlot * 4;
                x3_poolReleaseMatching(1, *(s32 *)((u8 *)expected + tagOffset), *(s32 *)((u8 *)tagMasks + tagOffset));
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

extern s32 x3_gEventBlock;
s32 x3_xevAddModeBits(s32);
s32 x3_xevGetMode();
s32 x3_xglCdGetSectorAlignedFileSize();
s32 x3_xevModeIsGame();
s32 x3_xevResourceStreamLoad();
s32 x3_eventViewerSilenceSound();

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

s32 x3_xenoActorEventGetBufferA(void);
s32 x3_xenoActorEventGetBufferC(void);
s32 x3_captionLoadFile(s32, u8 *, s32);
void x3_XenoActorReleaseAll(void);
s32 x3_XenoActorPoolInitDefault();
void x3_XenoActorInitHeap(s32, s32);
void x3_xglStudioReset(void);
void x3_setCurrentStudio(s32);
void x3_xglStudioMainCameraInit(void);
void x3_xglCameraSetPadPort(XglCamera *camera, s32 port);
void x3_xglCdSetReadBuffers(u32, u32, u32, u32);
s32 x3_xevModeLooseFiles(void);
s32 x3_xglCdGetCachedFileSize(void);
s32 x3_xglCdServiceIfPending();
void x3_xenoActorEventPrefetchBlock(void);
void x3_xenoActorEventReadDispatch(s32);
void x3_xenoActorEventReadNextChunk(void);
void x3_xenoActorPlayAdxSound(s32);
void x3_eventViewerCdPoll(void);

/* Size of the event area at gEventBlock. */
#define EVENT_AREA_BYTES 0x80000

/* Event-player boot: resets actors and the studio, sets camera 2 on pad port 1, then loads the event file into the
 * event block (sized by xenoActorEventAllocStreamPool when the files are loose, or after the CD poll otherwise) and
 * starts the actor heap after it, reads the first chunk and starts the event ADX track. */
void x3_eventViewerBoot(void) {
    XglCamera *camera;
    s32 eventAreaBase;
    s32 heapBase;
    s32 heapUsed;

    camera = x3_xglStudioGetCamera2(0);
    x3_XenoActorReleaseAll();
    x3_XenoActorPoolInitDefault();
    x3_xglStudioReset();
    x3_setCurrentStudio(0);
    x3_xglStudioMainCameraInit();
    camera->cameraState = 1;
    x3_xglCameraSetPadPort(camera, 1);
    x3_xglCdSetReadBuffers(0x980000, 0x9C0000, 0xA00000, 0xA40000);
    if (x3_xevModeLooseFiles() != 0 || x3_xevModeIsGame() == 0) {
        x3_xenoActorEventPrefetchBlock();
        eventAreaBase = x3_xenoActorEventAllocStreamPool(x3_gEventHeapSize - 0xFF);
        x3_gEventBlock = eventAreaBase;
        if (eventAreaBase == 0) {
            x3_assertFailed("g_pEvAddrTop!=0", "EventViewer.euc.c", 0xA8);
        }
        heapBase = x3_captionLoadFile(x3_gEventBlock, "evt/", x3_xenoActorEventGetBufferC());
        heapUsed = heapBase - x3_gEventBlock;
        x3_XenoActorInitHeap(heapBase, EVENT_AREA_BYTES - heapUsed);
        x3_xenoActorEventReadDispatch(x3_gEventBlock + EVENT_AREA_BYTES);
    } else if (x3_xevModeIsGame() != 0) {
        x3_eventViewerCdPoll();
        do {
        } while (x3_xglCdServiceIfPending() != 0);
        x3_xenoActorEventPrefetchBlock();
        if (x3_xglCdGetCachedFileSize() > 0) {
            heapBase = x3_captionLoadFile(x3_gEventBlock, "evt/", x3_xenoActorEventGetBufferC());
            heapUsed = heapBase - x3_gEventBlock;
            x3_XenoActorInitHeap(heapBase, EVENT_AREA_BYTES - heapUsed);
            x3_xenoActorEventReadDispatch(x3_gEventBlock + EVENT_AREA_BYTES);
            x3_poolBlockWalkReport();
        }
    }
    x3_xenoActorEventReadNextChunk();
    x3_xenoActorPlayAdxSound(x3_xenoActorEventGetBufferA());
    do {
    } while (x3_xglCdServiceIfPending() != 0);
}

s32 x3_xglFontPrintDirect();
s32 x3_xglFontPrint();

/* Loading caption: draws `caption` at (10, 30), then NOW LOADING... at (300, 350), each with its font style string. */
void x3_eventViewerDrawCaption(u8 *caption) {
    x3_xglFontPrint(0xA, 0x1E, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col60c000;");
    x3_xglFontPrintDirect(caption);
    x3_xglFontPrint(0x12C, 0x15E, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col304070;");
    x3_xglFontPrintDirect("NOW LOADING...");
}

static char **gEventViewerLineTable;
s32 x3_xglCdGetFileSize(const char *);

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
    memset((void *)0x1F97000, 0, 0x19000);
    lineTable = (char **)0x1F97000;
    gEventViewerLineTable = lineTable;
    lineBuffer = (char *)0x1F97400;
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
extern u8 x3_gSubtitlesOption[];
extern s32 x3_gEventHeapTopAddress;
extern char *x3_gEventViewerTextBuffer;
void x3_xglSleep();
void x3_xglRenderClearFrame();
void x3_xglCameraSetWindow(s32, s32, s32, s32, s32);
s32 x3_xglStudioSelectGetActiveCamera(s32);
void x3_studioCameraAt();
void x3_pxyEnableFlag8();
void x3_xglRenderIoBegin();
u32 x3_soundWorkBufferSize();
void x3_poolInit(s32, s32);
void x3_soundWorkSource();
void x3_xevSetMode();
void x3_eventViewerResetStart(s32 eventName);
void x3_eventViewerRunEvent(void *arg);

/* Event file menu: draws the lines of evt.flist (15 per page) with the selected one
 * highlighted, moves the selection with the pad, and on pressed & 0xA0 loads the chosen
 * event and calls eventViewerRunEvent with its name; returns to the actor reset at the end. */
void x3_eventViewerFileMenu(void) {
    XglCamera *camera;
    char *listText;
    s32 pathBuffer[0x40];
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
    listText = x3_gEventViewerTextBuffer;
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
                sprintf(&SEF_SCRATCHPAD(void, 0x0), "%2d / %2d", pageIndex + 1, lastLine / 15 + 1, pageStart);
                x3_xglFontPrint(0xA, 5, 0xFFFFFF, "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;");
                /* kept: the cast matches the unprototyped xglFontPrintDirect call of the original. */
                ((void (*)())x3_xglFontPrintDirect)(&SEF_SCRATCHPAD(char, 0x0));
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
                        x3_gEventViewerTextBuffer = (char *)0xE00000;
                        x3_gEventHeapTopAddress = 0x01FB0000;
                        x3_gEventHeapSize = 0x011B0000;
                        x3_poolInit(0xE00000, 0x011B0000);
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
                    x3_eventViewerResetStart((s32)gEventViewerLineTable[selectedLine]);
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
s64 x3_xenoActorEventGetCurrentRangeLength(void);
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

#define EV_SCRATCH (&SEF_SCRATCHPAD(char, 0x0))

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
    s64 rangeLength;
    s32 readyBitSet;
    s32 driveBitSet;
    s32 cutCount;
    s32 streamDataBase;
    s32 eventBufferC;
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

void sceVif1PkCnt(void *packet, unsigned int count);
void sceVif1PkOpenDirectHLCode(void *packet, unsigned int count);
void sceVif1PkCloseDirectHLCode(void *packet);
void x3_gifStateReset(void);
void x3_gifStateAddReg(int gifAddress, u64 gifData);
void x3_gifStateFlush(void);
void x3_gameClearRuntimeFlag(void);
void x3_xglFontSelectFinalCallback(s32 flag);
void x3_captionStepText(s32 status, s32 flag);
void x3_xglFontFlush(void);
extern s32 x3_gEventViewerPaused;
void x3_eventViewerFrameCallback(void *packet);

/* Frame callback of the event player: writes one GIF packet that sets the scissor to 0..512 x 0..448, then either
 * selects the final font callback (paused outside display mode 2) or clears the game runtime flag, steps the captions
 * and flushes the font. */
void x3_eventViewerFrameCallback(void *packet) {
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_SCISSOR_1, GS_SET_SCISSOR(0, 512, 0, 448));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
    if (x3_gEventViewerPaused != 0 && x3_gEventViewerDisplayMode != 2) {
        x3_xglFontSelectFinalCallback(1);
    } else {
        x3_gameClearRuntimeFlag();
    }
    x3_captionStepText(x3_xevGetGlobalFrame(), x3_gEventViewerDisplayMode != 2);
    x3_xglFontFlush();
}

extern s32 x3_gEventViewerWindowTop;
s32 x3_xevResetGameMode();
s32 x3_gifStateResetTimings();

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

void x3_stateExchangeOff();
void x3_stateExchangeOn();
void x3_stateExchangeOverrideSet();

/* Per-frame render: clears the frame, turns the state exchange on (display mode 0) or off, applies the state override,
 * then sets the window from gEventViewerWindowTop. */
void x3_eventViewerRender(void) {
    s32 camera;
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

s32 x3_xevHalfRateMode(void);
void x3_xenoActorEventAdvanceCounters(s32);
void x3_xenoActorEventFrameUpdate(s32);
extern signed char x3_gVsyncsPerFrame;
extern s32 x3_gEventViewerFrameAdvanced;
s32 x3_xevGetFrameStatus();

/* Runs the event frame update once or more per frame by the frame status word (bit 0x2 ends the frame early, bit 0x100
 * sets gEventViewerFrameAdvanced, bit 0x40 and frameStatusMask 0x24 gate the extra updates) and advances the event
 * counters; gVsyncsPerFrame becomes 4 in the four-blank pacing mode, else 2. */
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
        x3_xenoActorEventAdvanceCounters(x3_gEventViewerPaused);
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
            x3_xenoActorEventAdvanceCounters(x3_gEventViewerPaused);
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

void x3_caption_rewind();
void x3_xglCdInitReadRing();
void x3_xenoActorPlayBufferedAdx();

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

extern XglRenderStateBlock x3_gRenderStateBlock;
s32 FlushCache(s32);
void x3_xglDmaDirectNormal(u32, u32, u32);

/* One 64-bit GIF/GS word of a quadword in the scratchpad (value at [0], register at [1]). */
typedef union {
    u64 bits;
} GsDoubleword;

/* Sends a GIF DMA chain from the scratchpad: a tag, TEXFLUSH, a BITBLTBUF for the
 * work buffer, TRXPOS/TRXREG/TRXDIR, then the sync and the DMA at 0x70000000. */
void x3_eventViewerSendBitbltChain(void) {
    GsDoubleword *gifTag;
    GsDoubleword *texFlushQword;
    GsDoubleword *bitbltQword;
    GsDoubleword *trxPosQword;
    GsDoubleword *trxRegQword;
    GsDoubleword *trxDirQword;
    u64 bitbltValue;

    gifTag = &SEF_SCRATCHPAD(GsDoubleword, 0x0);
    gifTag[1].bits = GIF_AD;
    texFlushQword = &SEF_SCRATCHPAD(GsDoubleword, 0x10);
    texFlushQword[1].bits = GS_TEXFLUSH;
    texFlushQword[0].bits = 0;
    bitbltValue = (((s32)x3_gRenderStateBlock.work_buffer_base << 5) | 0x80000) |
                  ((u64)x3_gRenderStateBlock.display_buffer_base << 37) | (1ULL << 51) |
                  ((u64)(s16)x3_gRenderStateBlock.psm << 24) | ((u64)(s16)x3_gRenderStateBlock.psm << 56);
    bitbltQword = &SEF_SCRATCHPAD(GsDoubleword, 0x20);
    bitbltQword[0].bits = bitbltValue;
    bitbltQword[1].bits = GS_BITBLTBUF;
    trxPosQword = &SEF_SCRATCHPAD(GsDoubleword, 0x30);
    trxPosQword[1].bits = GS_TRXPOS;
    trxPosQword[0].bits = 0;
    trxRegQword = &SEF_SCRATCHPAD(GsDoubleword, 0x40);
    trxRegQword[0].bits = GS_SET_TRXREG(0x200, 448);
    trxRegQword[1].bits = GS_TRXREG;
    trxDirQword = &SEF_SCRATCHPAD(GsDoubleword, 0x50);
    trxDirQword[0].bits = 2;
    trxDirQword[1].bits = GS_TRXDIR;
    gifTag[0].bits = 0x1000000000008005ULL;
    /* sync: wait until the GS bitbltValue stores above reach memory before the DMA reads them */
    __asm__ volatile("sync" ::: "memory");
    FlushCache(0);
    x3_xglDmaDirectNormal(2, 0x70000000, 6);
}

extern unsigned char gStateFrameCallbacks[];

#define gStateFrameCallback (*(u8 **)gStateFrameCallbacks)

void x3_slotSystemInit(void);
void x3_poolBlockFree(s32);
void x3_xglRenderLockSet(void);
void x3_xglRenderHoldSet(void);
void x3_xglRenderHoldClear(void);
void x3_xglRenderLockClear(void);
void x3_stateExchangeOverrideClear(void);
s32 x3_xglRenderScaledModeSet();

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
    /* kept: the cast calls gifStateResetTimings through a void pointer (the original shape). */
    ((void (*)())x3_gifStateResetTimings)();
    x3_gVsyncsPerFrame = 2;
    x3_eventViewerSilenceSound();
    x3_poolBlockFree(x3_gEventBlock);
    x3_gEventBlock = 0;
    x3_gameClearRuntimeFlag();
    x3_gEventHeapSize = 0x011B0000;
    x3_gEventViewerTextBuffer = 0x00E00000;
    x3_gEventHeapTopAddress = 0x01FB0000;
    /* kept: the empty do/while(0) is needed by the match (removing it changes the code). */
    do {
    } while (0);
    x3_xglFontFlush();
    x3_xglRenderLockSet();
    x3_xglRenderHoldSet();
    x3_xglRenderScaledModeSet(1);
    x3_xglRenderHoldClear();
    x3_xglRenderLockClear();
    x3_stateExchangeOverrideClear();
    x3_xglFontLoad(1, 0);
}

void x3_eventViewerReset();
s32 x3_xenoActorEventOpenFile(s32);

/* Resets the viewer, then opens the event named by eventName (the file-list line the menu passed). */
void x3_eventViewerResetStart(s32 eventName) {
    x3_eventViewerReset();
    x3_xenoActorEventOpenFile(eventName);
}

s32 x3_sefResetEffectSystem();
s32 x3_sefSetSceneMode();
s32 x3_sefResetEffectWorld();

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

/* Plays the event eventName. Unless mode bit 0x10 is set it exits when the name differs from buffer C of the event
 * descriptor; otherwise it starts the player and runs the frame loop until the event ends, START+SELECT soft-resets
 * or the pause button of the paused player ends it, then leaves through eventViewerStop. */
void x3_eventViewerRunEvent(void *eventName) {
    void *camera;
    s32 syncFlag;

    camera = x3_xglStudioGetCamera2(0);
    x3_poolBlockWalkReport();
    do {
        if ((x3_xevGetMode() & 0x10) == 0 && strcmp((void *)x3_xenoActorEventGetBufferC(), eventName) != 0) {
            exit(1);
            x3_gameAbortRequest();
        } else {
            syncFlag = 1;
            x3_eventViewerInit();
            x3_eventViewerBoot();
            for (;;) {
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
                /* kept: the call passes camera although eventViewerPauseToggle takes no argument. */
                ((void (*)(void *camera))x3_eventViewerPauseToggle)(camera);
                x3_eventViewerFrameStep();
                x3_XenoActorDoit();
                x3_XenoActorDisp();
                if (x3_gEventViewerHoldFlag != syncFlag) {
                    x3_sefFrameUpdate();
                }
                x3_xglSleep();
                if (x3_eventViewerIsFinished() != 0) {
                    break;
                }
            }
        }
        x3_eventViewerStop();
    } while (0);
    x3_xglFontPrintDirect(x3_gEventViewerInitText);
    x3_poolBlockWalkReport();
}

s32 x3_gEventBlock = 0;
s32 x3_gEventViewerDisplayMode = 1;
s32 x3_gEventViewerPaused = 0;
s32 x3_gEventViewerHoldFlag = 0;
s32 x3_gEventViewerFrameAdvanced = 0;
s32 x3_gEventViewerWindowTop = 0x37;
u32 x3_gEventHeapSize = 0x011B0000;
char *x3_gEventViewerTextBuffer = (char *)0x00E00000;
s32 x3_gEventHeapTopAddress = 0x01FB0000;
