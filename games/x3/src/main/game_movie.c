#include "common.h"
#include "main/runtime.h"
#include "shared.h"
#include "main/xglDebugFile.h"
#include "main/xgl_cd.h"
#include "main/pxy_packet_state.h"
#include "main/xgl_font.h"
#include "main/gameLoop.h"
#include "main/sound_driver.h"
#include "main/mcSaveImage.h"
#include "main/poolBlock.h"
#include "main/gameLoopRuntime.h"
#include "main/xgl_jpeg.h"
#include "main/moviePlayer.h"
#include "gs.h"
#include "main/optionsSceneReturn.h"

/* Callees no header declares for this TU. */
void x3_soundSlotPlayPlaylist(int a0, const char *a1, const char *a2, int a3);
int x3_saveScreenRun(int a0);
void sceVif1PkCall(int packet, int dma_address, int flags);
s32 x3_seVoiceStartDriver(s32 voice);
void x3_xglFontPrint(int x, int y, unsigned int color, const char *text);
void FlushCache(int operation);
int x3_soundSlotStatus(int soundSlotNumber);
void x3_soundSlotStartMemory(s32 soundSlotNumber, s32 driverValue);
void x3_xglCdArcReset(void);
int x3_xglCdDiskCheck(void);
void *x3_soundWorkSource(s32 soundSlotNumber, void *packetData, s32 packetSize);
void x3_xglRenderGlobalFadeValueSet(s32 fadeValue);
s32 x3_xglRenderGlobalFadeValueGet(void);
void x3_xglRenderClearDepth(void);
int x3_xglCdServiceIfPending(void);
void x3_xglFontPrintDirect(const char *text);

/* The owner takes a callback pointer as the last argument; the calls here pass 0 or 1. */
/* Buffers and offsets of the screen images this file loads. */
#define SCREEN_BUFFER_SIZE 0x140000       /* decoded 512x448 picture plus the file read area */
#define SCREEN_JPEG_OFFSET 0xE0000        /* game over screen: the jpeg file is read here */
#define INTERMISSION_FILE_OFFSET 0x100000 /* intermission: the jpeg file, then the caption table */
#define FRAME_HALF_BYTES 0x70000          /* one of the two transfers of a 512x448x32 frame */
#define FRAME_HALF_QWC 0x7000
#define CAPTION_SLICE_BYTES 0x28000 /* one of the four transfers of a caption image */
#define CAPTION_SLICE_QWC 0x2800
#define CAPTION_IMAGE_BYTES (4 * CAPTION_SLICE_BYTES)
#define CAPTION_PNG_WORK_ADDRESS 0x980000 /* fixed address of the caption png decode work area */
#define SYNOPSIS_BLEND_PIXELS 0x10000

#define CAPTION_MAGIC_MONO 0x6F6E6F6D    /* "mono" read as a little-endian word */
#define CAPTION_MODE_MONO 1              /* captionPlayMode.scriptFormat of a "mono" script */
#define SYNOPSIS_TABLE_ADDRESS 0x1F00000 /* the synopsis screen is built here */

#define SYNOPSIS_IMAGE_OFFSET 0x1FE00 /* decoded background */
#define SYNOPSIS_BLEND_OFFSET 0xA0000 /* from the image: where the overlay png is blended */

#define SYNOPSIS_PANEL_OFFSET 0xC0000 /* from the image: the overlay panel */

#define SYNOPSIS_PNG_PIXELS_ADDRESS 0xA40000 /* fixed address the overlay png is decoded to */
#define SYNOPSIS_TEXT_OFFSET 0xFFF00         /* the two 0x100-byte text blocks end here */
/* Disc change screen work area. */
#define DISC_CHANGE_FIXED_WORK_ADDRESS 0xE00000
#define MOVIE_CLEAR_BYTES 0x40000

#define DISC_CHANGE_NAMES_BYTES 0x400   /* the text pointers loaded by screenTextTableLoad */
#define DISC_CHANGE_TABLE_BYTES 0x3FC00 /* diskchg.bin */
/* xglCdDiskCheck results the screen tests, and the one it substitutes while a disc is being removed. */
#define DISC_CHECK_RETRY (-2)
#define DISC_CHECK_REMOVED (-3)
/* Synopsis story progress: from this value on, with the skip limit set, the picture is chosen for the fallback value.
 */
#define SYNOPSIS_PROGRESS_LIMIT 0x186
#define SYNOPSIS_PROGRESS_FALLBACK 0x16E
/* The saved inventory count (category 8, item 0x31) that is the skip limit. */
#define SYNOPSIS_SKIP_ITEM_CATEGORY 8
#define SYNOPSIS_SKIP_ITEM_ID 0x31
/* The overlay panel image of the synopsis screen. */
#define SYNOPSIS_PANEL_WIDTH 512
#define SYNOPSIS_PANEL_HEIGHT 64
#define SYNOPSIS_PANEL_PIXELS (SYNOPSIS_PANEL_WIDTH * SYNOPSIS_PANEL_HEIGHT)
#define MOVIE_ICON_RGB 0x80

char *x3_caption_nextline(char *cursor);
struct XglPacket;

#include "main/Packet.h"
#include "main/xgl_render.h"

XglPacket *x3_xglPacketGetCurrent(void);
void sceVif1PkRef(XglPacket *packet, const void *data, unsigned int qwc, unsigned int a3, unsigned int a4,
                  unsigned int a5);
void x3_pauseRefBackdrop(void);
/* 8 quadwords of direct GIF/VIF data: the pause backdrop state added to the packet. */
extern u8 x3_pauseBackdropPacket[128];

/* Adds the 8-quadword pause backdrop packet (pauseBackdropPacket) to the current GS packet. */
void x3_pauseRefBackdrop(void) {
    sceVif1PkRef(x3_xglPacketGetCurrent(), x3_pauseBackdropPacket, 8, 0, 0, 0);
}

/* Returns the cursor of the caption line after the one at cursor: a leading ';' or a line break moves past the
 * line and the CR, LF and ';' separators that follow it. Any other character is returned unchanged. */
char *x3_caption_nextline(char *cursor) {
    char character;

    do {
        if (*cursor != '\r' && *cursor != '\n') {
            if (*cursor != ';') {
                break;
            }
            cursor++;
        }
        for (;;) {
            character = *cursor++;
            if (character == '\r' || character == '\n') {
                if (*cursor != '\r' && *cursor != '\n' && *cursor != ';') {
                    break;
                }
            }
        }
    } while (0);
    return cursor;
}

/*
 * Parses a caption time argument at cursor: an optional '+' (relative to
 * *frames), then digit groups separated by ':' (the first colon scales the
 * running total by 60, later ones by 30), ended by ',', a space, tab, CR or LF.
 * Trailing spaces and tabs are skipped. Stores the frame count in *frames and
 * returns the cursor after the argument.
 */
char *x3_captionParseTime(char *cursor, int *frames) {
    int relative;
    int frameTotal;
    int colons;
    int digitValue;

    relative = 0;
    colons = 0;
    frameTotal = 0;
    if (*cursor == '+') {
        relative = 1;
        cursor++;
    }
    while (1) {
        digitValue = 0;
        while ((unsigned char)(*cursor - '0') < 10) {
            digitValue = digitValue * 10 + *cursor - '0';
            cursor++;
        }
        frameTotal += digitValue;
        if (*cursor == ':') {
            colons++;
            frameTotal = frameTotal * 15 * (colons != 1 ? 2 : 4);
            cursor++;
        }
        if (*cursor == ',') {
            cursor++;
        } else if (*cursor != ' ' && *cursor != '\t' && *cursor != '\r' && *cursor != '\n') {
            continue;
        }
        break;
    }
    while (*cursor == ' ' || *cursor == '\t') {
        cursor++;
    }
    if (relative) {
        frameTotal += *frames;
    }
    *frames = frameTotal;
    return cursor;
}

typedef unsigned int XglQuadword __attribute__((mode(TI)));

typedef union ImageSyncPacket {
    u64 doublewords[4];
    XglQuadword quadwords[2];
} ImageSyncPacket;

typedef union ImageFlushPacket {
    u64 doublewords[6];
    XglQuadword quadwords[3];
} ImageFlushPacket;

typedef struct GameSynopsisPanel {
    void *image;
    int width;
    int height;
    int qwc;
} GameSynopsisPanel;

typedef union ImageBitbltPacket {
    u64 doublewords[12];
    XglQuadword quadwords[6];
} ImageBitbltPacket;

typedef struct GameSynopsisPanelHeader {
    u8 unmodeled_00[0x40];
    u64 extent; /* +0x40: width in the low word, height in the high word */
    u8 unmodeled_48[0x18];
    int qwc; /* +0x60: the image's quadword count */
    u8 unmodeled_64[0x0C];
} GameSynopsisPanelHeader;

typedef struct GameSynopsisPanelRect {
    u8 unmodeled_00[0x6C];
    int alpha; /* +0x6C */
    u8 unmodeled_70[0x10];
    int top_left_x; /* +0x80 */
    int top_left_y; /* +0x84 */
    u8 unmodeled_88[0x08];
    int width;  /* +0x90 */
    int height; /* +0x94 */
    u8 unmodeled_98[0x08];
    int bottom_right_x; /* +0xA0 */
    int bottom_right_y; /* +0xA4 */
    u8 unmodeled_A8[0x08];
} GameSynopsisPanelRect;

typedef union BackdropPacket {
    u64 doublewords[20];
    XglQuadword quadwords[10];
} BackdropPacket;

typedef struct GameSynopsisWaitState {
    /* Addresses held as ints: pointer-typed members move the store of imageAddress in synopsisLoad. */
    int imageAddress;   /* the background picture; 0 when the synopsis screen is not loaded */
    int outTextAddress; /* the two 0x100-byte text blocks */
    int inTextAddress;
    GameSynopsisPanel panel;
    u8 unmodeled_1C[0x04];
} GameSynopsisWaitState;

/* Reads one frame argument of a caption record: an empty ',' argument is skipped, anything else goes to
 * captionParseTime. Returns the cursor after the argument. */
char *x3_caption_parseFrameArg(char *cursor, s32 *frames) {
    if (*cursor != ',') {
        return x3_captionParseTime(cursor, frames);
    }
    return cursor + 1;
}

#include "main/xgl_pad.h"

extern PadRecord x3_PadData[2];
static GameSynopsisWaitState synopsisCrossfadeState;
extern short x3_gGameBootMode;
/* synopsis menu flag */
int x3_xglFontGetStringWidth(const char *text);

/* Parses one caption text line at cursor into outCursor: its time argument (captionParseTime) goes to
 * *captionFrames (-1 without one). The text is copied with each '[' ruby run expanded to the $rubyb;, $rubys;
 * and $rubye; tags, every segment preceded by a 2-byte header (1, negated half width). A '\' continues the text
 * on the next line. Returns the cursor of the next caption line. */
char *x3_caption_getparam(char *cursor, int *captionFrames, char *outCursor) {
    int frames;
    char character;
    char *textStart;
    char *afterFrameArg;
    int width;

    if ((*cursor >= '0' && *cursor <= '9') || *cursor == '+') {
        frames = *captionFrames;
        afterFrameArg = x3_captionParseTime(cursor, &frames);
        cursor = afterFrameArg;
        for (;;) {
            character = *cursor++;
            outCursor += 2;
            textStart = outCursor;
            while (character != '\\' && character != '\r' && character != '\n') {
                if (character == '[') {
                    /* kept: __builtin_memcpy: under -fno-builtin a memcpy call would be emitted, and the original
                     * copies the tags inline. */
                    __builtin_memcpy(outCursor, "$rubyb;", 8);
                    while (*outCursor != 0) {
                        outCursor++;
                    }
                    character = *cursor++;
                    while (character != '/') {
                        *outCursor++ = character;
                        character = *cursor++;
                    }
                    __builtin_memcpy(outCursor, "$rubys;", 8);
                    while (*outCursor != 0) {
                        outCursor++;
                    }
                    character = *cursor++;
                    while (character != ']') {
                        *outCursor++ = character;
                        character = *cursor++;
                    }
                    __builtin_memcpy(outCursor, "$rubye;", 8);
                    while (*outCursor != 0) {
                        outCursor++;
                    }
                } else {
                    *outCursor++ = character;
                }
                character = *cursor++;
            }
            *outCursor = 0;
            width = x3_xglFontGetStringWidth(textStart);
            textStart[-2] = 1;
            textStart[-1] = ~(width / 2);
            if (character != '\\') {
                break;
            }
            *outCursor++ = '\n';
            cursor++;
        }
    } else {
        frames = -1;
    }
    *captionFrames = frames;
    *outCursor = 0;
    return x3_caption_nextline(cursor);
}

/* Caption playback state (0x20 bytes). Fields after +0x03 are used by the caption file loader. */
typedef struct CaptionPlayState {
    unsigned char scriptFormat; /* +0x00: CAPTION_MODE_MONO for a "mono" script, 0 for a text one */
    unsigned char unmodeled_01[2];
    unsigned char imageCount; /* +0x03 */
    s32 frameArgs[3];         /* +0x04: the three frame arguments of the record being parsed */
    char *name;               /* +0x10 */
    char *nameTable;          /* +0x14 */
    char *textWritePos;       /* +0x18 */
    void *imageBuffer;        /* +0x1C */
} CaptionPlayState;

static CaptionPlayState captionPlayMode;

/* Converts a text caption script in place into timed records (frame, then text) for the caption readers.
 * Returns the number of bytes written. */
int x3_caption_convert(char *text) {
    char *writeCursor;
    char *readCursor;
    char *nextLine;
    int captionFrames;

    writeCursor = text;
    captionPlayMode.scriptFormat = 0;
    x3_xglFontGetStringWidth("$bg3;$prop1;$han1;$xx0,24;$xx1,8;$xx2,0;$xx6,1;$alpha0,2,0,2,0,0x80;$shadow+1,+1,01000000;");
    readCursor = x3_caption_nextline(text);
    captionFrames = 0;
    nextLine = x3_caption_getparam(readCursor, &captionFrames, text);
    if (captionFrames == 0) {
        while (*writeCursor++ != 0) {
        }
        readCursor = nextLine;
    } else {
        *text = 0;
        writeCursor = text + 1;
    }
    captionFrames = 0;
    do {
        readCursor = x3_caption_getparam(readCursor, &captionFrames, writeCursor + 2);
        writeCursor[0] = captionFrames;
        writeCursor[1] = captionFrames >> 8;
        writeCursor += 4;
        while (*writeCursor++ != 0) {
        }
    } while (captionFrames >= 0);
    return writeCursor - text;
}

/* The decoder context of pngContextInit / pngContextReadInfo (source data, then the decoded pixels). */
typedef struct PngContext {
    u8 *source;
    void *pixels;
    u8 unk_08[0x58];
} PngContext;

void pngContextInit(PngContext *context, void *workBuffer);
void pngContextReadInfo(PngContext *context);
void pngContextReadImage(PngContext *context, void *pixels);

/*
 * Parses one caption record line at `cursor`: three time arguments (frames,
 * *frames is the base of a '+' relative one), three frame arguments kept in
 * captionPlayMode, then either an image name (registered once in the table at
 * captionPlayMode.nameTable and decoded from "<name><image>.png") or caption text.
 * With `recordOut` set, the record is written there as little-endian values (a
 * counting pass passes NULL). Returns the cursor of the next line, or 0 for a
 * line that is not a record.
 */
char *x3_captionParseRecord(char *cursor, int *frames, char *captionWriteAt) {
    char path[0x100];
    PngContext pngDecode;
    int times[3];
    char *nameStart;
    char *nameTable;
    char *nameEntry;
    char *nameCursor;
    char *textSrc;
    char *appendedName;
    char *text;
    int nameIndex;

    if ((u8)(*cursor - '0') < 10 || *cursor == '+') {
        times[0] = *frames;
        cursor = x3_captionParseTime(cursor, &times[0]);
        if (captionWriteAt != 0) {
            captionWriteAt[0] = times[0];
            captionWriteAt[1] = times[0] >> 8;
            captionWriteAt += 2;
        }
        *frames = times[0];
        /* times[1] and times[2] are not initialised: a '+' field adds to the stale value, as in the original. */
        cursor = x3_captionParseTime(cursor, &times[1]);
        if (captionWriteAt != 0) {
            captionWriteAt[0] = times[1];
            captionWriteAt[1] = times[1] >> 8;
            captionWriteAt += 2;
        }
        cursor = x3_captionParseTime(cursor, &times[2]);
        if (captionWriteAt != 0) {
            captionWriteAt[0] = times[2];
            captionWriteAt[1] = times[2] >> 8;
            captionWriteAt += 2;
        }
        cursor = x3_caption_parseFrameArg(cursor, &captionPlayMode.frameArgs[0]);
        times[0] = captionPlayMode.frameArgs[0];
        if (captionWriteAt != 0) {
            captionWriteAt[1] = times[0] >> 8;
            captionWriteAt[0] = times[0];
            captionWriteAt += 2;
        }
        cursor = x3_caption_parseFrameArg(cursor, &captionPlayMode.frameArgs[1]);
        times[0] = captionPlayMode.frameArgs[1];
        if (captionWriteAt != 0) {
            captionWriteAt[1] = times[0] >> 8;
            captionWriteAt[0] = times[0];
            captionWriteAt += 2;
        }
        cursor = x3_caption_parseFrameArg(cursor, &captionPlayMode.frameArgs[2]);
        times[0] = captionPlayMode.frameArgs[2];
        if (captionWriteAt != 0) {
            captionWriteAt[1] = times[0] >> 8;
            captionWriteAt[0] = times[0];
            captionWriteAt += 2;
        }
        if (times[1] == 0 && times[2] == 0) {
            /* Image record: find the end of the name table (entries are a name and 4 value bytes),
             * append the name and look it up. */
            nameTable = captionPlayMode.nameTable;
            nameStart = nameTable;
            while (*nameStart != 0) {
                while (*nameStart++ != 0) {
                }
                nameStart += 4;
            }
            appendedName = nameStart;
            while (*cursor >= 0x20) {
                *appendedName++ = *cursor++;
            }
            *appendedName = 0;
            cursor++;
            nameIndex = 1;
            nameEntry = captionPlayMode.nameTable;
            while (*nameEntry != 0) {
                nameCursor = nameStart;
                while (*nameCursor == *nameEntry && *nameCursor != 0) {
                    nameCursor++;
                    nameEntry++;
                }
                if (*nameCursor == 0 && *nameEntry == 0) {
                    break;
                }
                while (*nameEntry++ != 0) {
                }
                nameEntry += 4;
                nameIndex++;
            }
            if (nameEntry != appendedName) {
                /* Known name: take the value stored after it and drop the appended copy. */
                *nameStart = 0;
                times[0] =
                    ((u8)nameEntry[4] << 24) + ((u8)nameEntry[3] << 16) + ((u8)nameEntry[2] << 8) + (u8)nameEntry[1];
            } else {
                appendedName = path;
                for (nameCursor = captionPlayMode.name; *nameCursor != 0; nameCursor++) {
                    *appendedName++ = *nameCursor;
                }
                for (nameCursor = nameStart; *nameCursor != 0; nameCursor++) {
                    *appendedName++ = *nameCursor;
                }
                appendedName[0] = '.';
                appendedName[1] = 'p';
                appendedName[2] = 'n';
                appendedName[3] = 'g';
                appendedName[4] = 0;
                times[0] = 0;
                if (captionWriteAt != 0) {
                    pngDecode.source = (u8 *)CAPTION_PNG_WORK_ADDRESS;
                    pngDecode.pixels = (u8 *)captionPlayMode.imageBuffer + nameIndex * CAPTION_IMAGE_BYTES;
                    pngContextInit(&pngDecode, (u8 *)CAPTION_PNG_WORK_ADDRESS);
                    pngDecode.source += SYNOPSIS_BLEND_PIXELS;
                    x3_xglCdReadFile(path, pngDecode.source, 0, CD_NOTIFY_CURRENT);
                    pngContextReadInfo(&pngDecode);
                    pngContextReadImage(&pngDecode, pngDecode.pixels);
                    times[0] = (int)pngDecode.pixels;
                }
                nameEntry[1] = times[0];
                nameEntry[2] = times[0] >> 8;
                nameEntry[3] = times[0] >> 16;
                nameEntry[4] = times[0] >> 24;
                nameEntry[5] = 0;
                captionPlayMode.imageCount++;
            }
        } else {
            /* Text record: copy the text into the caption text area when writing. kept: src is a cursor of its own;
             * sharing nameStart changes the code of the lookup. */
            times[0] = 0;
            textSrc = cursor;
            if (captionWriteAt != 0) {
                text = captionPlayMode.textWritePos;
                times[0] = (int)text;
                while ((u8)*textSrc >= 0x20) {
                    *text++ = *textSrc++;
                }
                *text++ = 0;
                captionPlayMode.textWritePos = text;
            } else {
                while ((u8)*textSrc >= 0x20) {
                    textSrc++;
                }
            }
            cursor = textSrc;
        }
        if (captionWriteAt != 0) {
            captionWriteAt[0] = times[0];
            captionWriteAt[1] = times[0] >> 8;
            captionWriteAt[2] = times[0] >> 16;
            captionWriteAt[3] = times[0] >> 24;
        }
    } else {
        times[0] = -1;
        if (captionWriteAt != 0) {
            captionWriteAt[0] = times[0];
            /* Same 0xFF byte as `times[0] >> 8`; the conditional keeps cse from folding the -1
             * marker into its own register (the original keeps it in the times[0] register). */
            captionWriteAt[1] = times[0] == -1 ? 0xFF : times[0] >> 8;
        }
        return 0;
    }
    return x3_caption_nextline(cursor);
}

/* Converts a "mono" caption script in place: a first pass over the lines sizes the caption images (counted in
 * captionPlayMode.imageCount), a second one writes a 16-byte record per line over the text. Returns the bytes written.
 */
int x3_captionConvertMono(char *name, char *scriptBuf) {
    char *nameTableEnd;
    char *firstLine;
    char *captionWriteAt;
    int frames;

    captionPlayMode.scriptFormat = CAPTION_MODE_MONO;
    captionPlayMode.name = name;
    nameTableEnd = scriptBuf;
    while (*nameTableEnd++ != 0) {
    }
    *nameTableEnd = 0;
    captionPlayMode.nameTable = nameTableEnd;
    captionPlayMode.imageCount = 1;
    firstLine = scriptBuf + 4;
    nameTableEnd = x3_caption_nextline(firstLine);
    frames = 0;
    do {
        nameTableEnd = x3_captionParseRecord(nameTableEnd, &frames, 0);
    } while (nameTableEnd != 0);
    captionPlayMode.imageBuffer = x3_poolBlockAlloc(captionPlayMode.imageCount * CAPTION_IMAGE_BYTES);
    nameTableEnd = scriptBuf;
    while (*nameTableEnd++ != 0) {
    }
    *nameTableEnd = 0;
    captionPlayMode.nameTable = nameTableEnd;
    captionPlayMode.imageCount = 1;
    captionPlayMode.textWritePos = captionPlayMode.imageBuffer;
    nameTableEnd = x3_caption_nextline(firstLine);
    frames = 0;
    captionWriteAt = scriptBuf;
    do {
        nameTableEnd = x3_captionParseRecord(nameTableEnd, &frames, captionWriteAt);
        captionWriteAt += 0x10;
    } while (nameTableEnd != 0);
    return captionWriteAt - scriptBuf;
}

/* Each caption text pointer is a one-member struct object: its stores carry the member's alias
   set instead of the alias set 0 of a scalar global, so they do not pin the caption header load
   of captionLoadFile (original schedule: lui of the magic before the header lw). */
typedef struct CaptionTextPointer {
    char *text;
} CaptionTextPointer;

static CaptionTextPointer captionTextBegin;
static CaptionTextPointer captionTextCursor;

/* Loads the caption file "<prefix><language>/<name without extension>.txt" to loadBuffer and converts it. Returns the
 * first address after the converted data, rounded up to 0x40; loadBuffer when an argument is 0. */
char *x3_captionLoadFile(char *captionFileBuffer, const char *prefix, const char *name) {
    char path[0x40];
    char *pathWrite;
    char *afterDir;
    const char *src;
    int fileSize;
    unsigned int magic;

    pathWrite = path;

    captionTextBegin.text = 0;
    captionTextCursor.text = 0;
    if (captionFileBuffer == 0 || prefix == 0 || name == 0) {
        return captionFileBuffer;
    }
    src = prefix;
    while (*src != 0) {
        *pathWrite++ = *src++;
    }
    /* xglGetLanguageCode fills in the language directory characters; with the '/' they take 3 bytes. */
    afterDir = pathWrite + 3;
    x3_xglGetLanguageCode(pathWrite);
    pathWrite[2] = '/';
    pathWrite = afterDir;
    src = name;
    while (*src != 0 && *src != '.') {
        *pathWrite++ = *src++;
    }
    pathWrite[0] = '.';
    pathWrite[1] = 't';
    pathWrite[2] = 'x';
    pathWrite[3] = 't';
    pathWrite[4] = 0;
    fileSize = x3_xglCdReadFile(path, captionFileBuffer, 0, CD_NOTIFY_CURRENT);
    if (fileSize < 0) {
        captionTextBegin.text = 0;
        captionTextCursor.text = 0;
        fileSize = 0;
    } else {
        magic = *(unsigned int *)captionFileBuffer;
        captionTextBegin.text = captionFileBuffer;
        captionTextCursor.text = captionFileBuffer;
        if (magic == CAPTION_MAGIC_MONO) {
            afterDir[0] = 0;
            fileSize = x3_captionConvertMono(path, captionFileBuffer);
        } else {
            fileSize = x3_caption_convert(captionFileBuffer);
        }
    }
    return captionFileBuffer + ((fileSize + 0x3F) & ~0x3F);
}

/* Starts a caption script: the begin and the cursor pointers both go to text, which caption_convert converts
 * in place. A null text does nothing. */
void x3_caption_begin(char *text) {
    if (text != 0) {
        captionTextBegin.text = text;
        captionTextCursor.text = text;
        x3_caption_convert(text);
    }
}

/* Moves the caption text cursor back to the start of the script (captionTextBegin). */
void x3_caption_rewind(void) {
    captionTextCursor.text = captionTextBegin.text;
}

/* Steps the caption text cursor to the record that frame reaches. With drawText set it then prints the script
 * start and the cursor text with the caption font. A null cursor does nothing. */
void x3_captionStepText(int frame, unsigned char drawText) {
    char *cursor;
    char *scriptStart;
    unsigned char *cueFields;
    int startFrame;

    scriptStart = captionTextBegin.text;
    cursor = captionTextCursor.text;
    if (cursor == 0) {
        return;
    }
    cueFields = (unsigned char *)cursor;
    while (*cueFields++ != 0) {
    }
    startFrame = cueFields[0] + (cueFields[1] << 8);
    if (startFrame >= 0 && frame >= startFrame) {
        cursor = (char *)(cueFields + 2);
    }
    captionTextCursor.text = cursor;
    if (drawText == 0) {
        return;
    }
    if (cursor[2] == '.' || cursor[2] == ' ') {
        cursor[2] = ' ';
    } else if (x3_gSaveImage.subtitlesOn == 0) {
        return;
    }
    x3_xglFontPrint(0, 0x13D, 0xFFFFFF,
                 "$bg3;$prop1;$han1;$xx0,24;$xx1,8;$xx2,0;$xx6,1;$alpha0,2,0,2,0,0x80;$shadow+1,+1,01000000;");
    x3_xglFontPrintDirect(scriptStart);
    /* Dead store: keeps the last call out of tail position, as in the original epilogue. */
    x3_xglFontPrintDirect(cursor);
    cursor = 0;
}

void sceVif1PkCnt(XglPacket *packet, unsigned int count);
void sceVif1PkAddDataN(XglPacket *packet, const void *data, unsigned int qwc);

/*
 * Uploads a full-screen caption image in four CAPTION_SLICE_BYTES slices: each slice is
 * referenced into the VIF1 packet behind the gCaptionImageVifHeader header, then the GIF
 * template at gCaptionImageGifTemplate (alpha in word 27, slice rows in words 33/41) is sent.
 */
void x3_captionDrawImage(int image, int alpha) {
    extern u8 x3_gCaptionImageVifHeader[];
    extern u32 x3_gCaptionImageGifTemplate[];
    XglPacket *packet;
    int row;
    int sliceOffset;

    sliceOffset = 0;
    packet = x3_xglPacketGetCurrent();
    x3_gCaptionImageGifTemplate[27] = alpha;
    row = 0;
    do {
        sceVif1PkRef(packet, x3_gCaptionImageVifHeader, 7, 0, 0, 0);
        sceVif1PkRef(packet, (void *)(image + sliceOffset), CAPTION_SLICE_QWC, 0, VIF_CODE_DIRECTHL | CAPTION_SLICE_QWC,
                     0);
        x3_gCaptionImageGifTemplate[33] = (row << 4) + 0x7567;
        x3_gCaptionImageGifTemplate[41] = (row << 4) + 0x7A67;
        sliceOffset += CAPTION_SLICE_BYTES;
        row += 0x50;
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddDataN(packet, x3_gCaptionImageGifTemplate, 0x2C);
    } while (row < 0x140);
}

/*
 * Caption cue records are 16 bytes of little-endian fields read byte by byte:
 * +0 start frame, +2 x, +4 y, +6 fade-in, +8 hold, +10 fade-out, +12 text pointer.
 */
#define CUE_U16(p, o) ((p)[o] + ((p)[(o) + 1] << 8))

const char x3_gCaptionAlphaTagTemplate[48] = "$bg3;$prop1;$han1;\000\000\000\000\000\000$alpha0,1,0,1,0,0xXX;\000\000\000";
const char x3_gHexDigitChars[24] = "0123456789abcdef\000\000\000\000\000\000\000\000";

/*
 * Draws the caption cues active at the given frame: each cue fades in, holds
 * and fades out; cues at (0, 0) are full-screen images (captionDrawImage), the
 * others are text drawn with an alpha prefix when the caption option is on.
 * xglFontPrintDirect is declared void here, with its prototype (the later
 * file-scope declaration is K&R).
 */
void x3_captionDrawCues(s32 frame) {
    extern const char x3_gCaptionAlphaTagTemplate[];
    extern const char x3_gHexDigitChars[];
    extern char *x3_gCaptionAlphaTagPtr;
    u8 *cue;
    s16 cueStart;
    u16 fadeIn;
    u16 hold;
    u16 fadeOut;
    int x;
    int y;
    char *text;
    s32 alpha;

    cue = (u8 *)captionTextBegin.text;
    x3_xglFontPrintDirect(x3_gCaptionAlphaTagTemplate);
    while (1) {
        cueStart = CUE_U16(cue, 0);
        fadeIn = CUE_U16(cue, 6);
        hold = CUE_U16(cue, 8);
        fadeOut = CUE_U16(cue, 10);
        if (cueStart < 0 || frame < cueStart) {
            return;
        }
        if (frame < cueStart + (fadeOut + (hold + fadeIn))) {
            alpha = frame - cueStart;
            if (alpha < fadeIn) {
                alpha = (alpha << 7) / fadeIn;
            } else {
                alpha -= fadeIn;
                if (alpha < hold) {
                    alpha = 0x80;
                } else {
                    alpha -= hold;
                    if (alpha < fadeOut) {
                        alpha = 0x80 - (alpha << 7) / fadeOut;
                    }
                }
            }
            x = (cue[3] << 8) + cue[2];
            y = (cue[5] << 8) + cue[4];
            text = (char *)((cue[15] << 24) + (cue[14] << 16) + (cue[13] << 8) + cue[12]);
            if (x == 0 && y == 0) {
                x3_captionDrawImage((int)text, alpha);
            } else if (x3_gSaveImage.subtitlesOn != 0) {
                x3_gCaptionAlphaTagPtr[0x12] = x3_gHexDigitChars[alpha >> 4];
                x3_gCaptionAlphaTagPtr[0x13] = x3_gHexDigitChars[alpha & 0xF];
                x3_xglFontPrintDirect(x3_gCaptionAlphaTagPtr);
                x3_xglFontPrint(x, y + 0x37, 0xFFFFFFFF, text);
            }
        }
        cue += 0x10;
    }
}

/* Caption step for one frame: a mono script draws its image cues (captionDrawCues), any other one steps its
 * text (captionStepText) with drawing on. */
void x3_captionPlayIndex(s32 frame) {
    if (captionPlayMode.scriptFormat == CAPTION_MODE_MONO) {
        x3_captionDrawCues(frame);
        return;
    }
    x3_captionStepText(frame, 1);
}

const u8 x3_gMovieErrorMessage[96] = {0x0B, 0x15, 0x02, 0x01, 0x10, 0x0D, 0x03, 0x41, 0x20, 0x73, 0x65, 0x65, 0x6B, 0x20,
                                   0x65, 0x72, 0x72, 0x6F, 0x72, 0x20, 0x68, 0x61, 0x73, 0x20, 0x6F, 0x63, 0x63, 0x75,
                                   0x72, 0x65, 0x64, 0x2E, 0x0A, 0x0A, 0x0A, 0x0C, 0x80, 0x20, 0x20, 0xA1, 0xFB, 0x0C,
                                   0x80, 0x80, 0x80, 0x42, 0x75, 0x74, 0x74, 0x6F, 0x6E, 0x3A, 0x20, 0x52, 0x65, 0x70,
                                   0x6C, 0x61, 0x79, 0x0A, 0x0A, 0x0C, 0x20, 0x80, 0x20, 0xA2, 0xA4, 0x0C, 0x80, 0x80,
                                   0x80, 0x42, 0x75, 0x74, 0x74, 0x6F, 0x6E, 0x3A, 0x20, 0x53, 0x6B, 0x69, 0x70, 0x00,
                                   0x00, 0x00, 0x00, 0x00, 0x2E, 0x73, 0x66, 0x64, 0x00, 0x00, 0x00, 0x00};

/*
 * Per-frame movie update: advances the player, refreshes the caption overlay,
 * and returns whether playback is still running. When the player reports an
 * error it shows the error message for two frames and waits for the pad:
 * CIRCLE stores 1 in *outChoice, TRIANGLE just continues.
 */
int x3_moviePlayerFrameStep(MoviePlayerRecord *player, int *outChoice) {
    extern u8 x3_gMovieShortFrameFillPacket[];
    extern const u8 x3_gMovieErrorMessage[];
    int i;
    int status;

    status = x3_moviePlayerUpdate(player);
    if (player->frame_held != 0) {
        if (player->frame_height < 0x141) {
            sceVif1PkCall((int)x3_xglPacketGetCurrent(), (int)x3_gMovieShortFrameFillPacket, 0);
        }
        x3_captionPlayIndex(player->frame_stamp);
    }
    if (status >= 0) {
        return status > 0;
    }
    for (i = 0; i < 2; i++) {
        x3_xglFontPrint(0x60, 0xC8, 0xFFFFFF, (char *)x3_gMovieErrorMessage);
        x3_pauseRefBackdrop();
        x3_xglSleep();
    }
    x3_xglClockSampleDayTime();
    while (!(x3_PadData[0].pressed & PAD_TRIANGLE)) {
        if (x3_PadData[0].pressed & PAD_CIRCLE) {
            *outChoice = 1;
            break;
        }
        x3_xglSleep();
    }
    x3_xglClockShiftStartTime();
    x3_seVoiceStartDriver(0x1A);
    return 1;
}

#define MOVIE_CLEAR_QWC (MOVIE_CLEAR_BYTES / 16)
#define MOVIE_CLEAR_COPIES 15
/* The scratchpad packet: a VIF code quadword, a GIF tag, then 15 copies of 5 A+D pairs. */
#define MOVIE_CLEAR_GIF_QWC (2 + MOVIE_CLEAR_COPIES * 5)
#define MOVIE_CLEAR_GIFTAG 0x100000000000804BULL /* NLOOP 75, EOP, one register: A+D */

/*
 * Clears all of GS memory: zeroes the 256 KB buffer, writes it back with cacheWritebackRange (not
 * identified), uploads it as an image to GS memory (the gMovieClearSetupPacket/gMovieClearTransferPacket VIF packets
 * set up the transfer), then copies that first block inside GS memory over the other 15 blocks. The copy commands are
 * built in the scratchpad and added to the packet as a DIRECTHL transfer.
 */
void x3_movieClearGsMemory(XglQuadword *clearedBuffer) {
    extern u8 x3_gMovieClearSetupPacket[];
    extern u8 x3_gMovieClearTransferPacket[];
    void sceVif1PkOpenDirectHLCode(XglPacket * packet, unsigned int count);
    void sceVif1PkAddDirectDataN(XglPacket * packet, const void *data, unsigned int qwc);
    void sceVif1PkCloseDirectHLCode(XglPacket * packet);
    void cacheWritebackRange(void *start, void *end);
    XglPacket *packet;
    XglQuadword *clearCursor;
    u64 *spr;
    int i;
    int count;

    x3_xglSleep();
    packet = x3_xglPacketGetCurrent();
    clearCursor = clearedBuffer;
    /* Clear the buffer. kept: the switch enters the do/while at its test, which keeps the loop shape of the original
     * (the plain for and while forms compile differently). */
    i = 0;
    switch (0) {
        do {
            *clearCursor++ = 0;
            i++;
        case 0:;
        } while (i < MOVIE_CLEAR_QWC);
    }
    cacheWritebackRange(clearedBuffer, (u8 *)clearedBuffer + MOVIE_CLEAR_BYTES);
    sceVif1PkRef(packet, x3_gMovieClearSetupPacket, 3, 0, 0, 0);
    sceVif1PkRef(packet, x3_gMovieClearTransferPacket, 7, 0, 0, 0);
    sceVif1PkRef(packet, clearedBuffer, MOVIE_CLEAR_QWC, 0, VIF_CODE_DIRECTHL | MOVIE_CLEAR_QWC, 0);
    sceVif1PkRef(packet, x3_gMovieClearSetupPacket, 3, 0, 0, 0);
    spr = (u64 *)SCRATCHPAD_BASE;
    spr[0] = 0;
    spr[3] = GIF_AD;
    spr += 4;
    /* One local-to-local copy per block: source block 0, destination page i << 10 (BITBLTBUF
     * DBP, bits 32 and up), buffer width 8, 512x128 pixels. The block
     * number and the loop count are separate counters, as in the original (one shared counter
     * swaps their registers). */
    i = 1;
    for (count = 0; count < MOVIE_CLEAR_COPIES; count++) {
        spr[0] = ((u64)i << 42) | GS_SET_BITBLTBUF(0, 8, 0, 0, 8, 0);
        spr[1] = GS_BITBLTBUF;
        spr[2] = 0;
        spr[3] = GS_TRXPOS;
        spr[4] = GS_SET_TRXREG(512, 128);
        spr[5] = GS_TRXREG;
        spr[6] = GS_TRXDIR_LOCAL_TO_LOCAL;
        spr[7] = GS_TRXDIR;
        spr[8] = 0;
        spr[9] = GS_TEXFLUSH;
        spr += 10;
        i++;
    }
    *(u64 *)(SCRATCHPAD_BASE + 8) = VIF_CODE_DIRECTHL | (MOVIE_CLEAR_GIF_QWC - 1);
    *(u64 *)(SCRATCHPAD_BASE + 0x10) = MOVIE_CLEAR_GIFTAG;
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    sceVif1PkAddDirectDataN(packet, (void *)SCRATCHPAD_BASE, MOVIE_CLEAR_GIF_QWC);
    sceVif1PkCloseDirectHLCode(packet);
    x3_xglSleep();
}

/* One-member struct views for gStudioEntrySkip and gVsyncsPerFrame: their stores carry the
 * struct's alias set instead of alias set 0, matching the original restore schedule after
 * moviePlayerReleaseHandle. */
typedef struct StudioEntrySkip {
    s32 value;
} StudioEntrySkip;

typedef struct VsyncsPerFrame {
    s8 value;
} VsyncsPerFrame;

s32 x3_movieRenderBufferBaseSize(s32 index);
extern u8 *x3_gameMovieSuffix;
extern unsigned char x3_gMovieStartDmaPacket[];
extern StudioEntrySkip x3_gStudioEntrySkip;
extern s8 x3_gVsyncsPerFrame;
extern XglRenderStateBlock x3_gRenderStateBlock;
void x3_moviePlayerSetDimensions(int width, int height);
s32 x3_moviePlayerSetupObject(MoviePlayerRecord *player, void *buffer, int flags);
int x3_moviePlayerStartFile(MoviePlayerRecord *player, const char *name);
int x3_moviePlayerPause(MoviePlayerRecord *player, int paused);
s32 x3_moviePlayerReleaseHandle(MoviePlayerRecord *player);
void x3_xglRenderLockSet(void);
void x3_xglRenderLockClear(void);
void x3_xglRenderSwapBase(void);
void x3_xglFontSelectFinalCallback(int mode);
void x3_gameClearRuntimeFlag(void);
void x3_monitorSetupRun(void *info);

/*
 * Plays a movie file (the name plus the suffix at gameMovieSuffix) with its caption script: drives
 * moviePlayerFrameStep until the movie ends, or until START pauses it and the pad skips it or soft-resets.
 * The display environment is switched for the movie and restored on exit.
 */
void x3_moviePlayWithCaptions(char *movieName) {
    char fullName[64];
    MoviePlayerRecord player;
    GsDispEnv savedEnv;
    int choice;
    char *workCursor;
    u8 *movieWorkBuffer;
    char *srcCursor;
    char *dstCursor;
    unsigned short padPressed;
    VsyncsPerFrame vsyncs;

    captionPlayMode.imageBuffer = 0;
    if ((GAME_LOOP_BLOCK->loopFlags & LOOP_FLAG_ABORT) != 0) {
        return;
    }
    do {
    } while (x3_xglCdServiceIfPending() != 0);
    x3_xglFontLoad(0, 0);
    x3_moviePlayerSetDimensions(512, 320);
    movieWorkBuffer = x3_poolBlockAlloc(x3_movieRenderBufferBaseSize(x3_gSaveImage.unmodeled_0029[0]) + 0x4000);
    workCursor = movieWorkBuffer;
    x3_xglRenderClearDepth();
    x3_xglRenderLockSet();
    x3_movieClearGsMemory((XglQuadword *)movieWorkBuffer);
    x3_gRenderStateBlock.stretchFullColor = 1;
    x3_soundSlotSetPause(0, 1);

    srcCursor = movieName;
    dstCursor = fullName;
    while ((*dstCursor = *srcCursor) != 0) {
        srcCursor++;
        dstCursor++;
    }
    srcCursor = (char *)x3_gameMovieSuffix;
    while ((*dstCursor = *srcCursor) != 0) {
        srcCursor++;
        dstCursor++;
    }

    do {
        choice = 0;
        workCursor = x3_captionLoadFile(workCursor, "mov/", fullName);
        x3_moviePlayerSetupObject(&player, workCursor, x3_gSaveImage.unmodeled_0029[0]);
        player.origin_x = 0;
        player.origin_y = 55;
        if (x3_moviePlayerStartFile(&player, fullName) >= 0) {
            savedEnv = x3_xglRenderDispEnvBlock;
            x3_gRenderStateBlock.dispfb_base = 0x150; /* movie frame buffer and texture base words */
            x3_gRenderStateBlock.texture_base = 0xC0;
            sceGsSetDefDispEnv(&x3_xglRenderDispEnvBlock, 0, 0x280, 0x1C0, 0, 0);
            x3_monitorSetupRun(0);
            x3_xglRenderDispEnvBlock.secondDispfb.packed = x3_xglRenderDispEnvBlock.firstDispfb.packed;
            x3_xglRenderDispEnvBlock.secondDisplay.packed = x3_xglRenderDispEnvBlock.firstDisplay.packed;
            player.waitFrames = 32;
            x3_gVsyncsPerFrame = x3_gStudioEntrySkip.value = 1;
            sceVif1PkCall((int)x3_xglPacketGetCurrent(), (int)x3_gMovieStartDmaPacket, 0);

            while (x3_moviePlayerFrameStep(&player, &choice) == 0) {
                if (player.frame_stamp >= 0) {
                    if (player.waitFrames > 0) {
                        player.waitFrames--;
                    } else if ((x3_PadData[0].pressed & PAD_START) != 0) {
                        x3_moviePlayerPause(&player, 1);
                        player.waitFrames = 32;
                        if ((x3_PadData[0].heldAndPressed & PAD_SOFT_RESET) == PAD_SOFT_RESET) {
                            x3_gameAbortRequest();
                            break;
                        }
                        x3_xglClockSampleDayTime();
                        x3_seVoiceStartDriver(0x1A);
                        x3_xglFontSelectFinalCallback(1);
                        x3_xglSleep();
                        x3_gameClearRuntimeFlag();
                        for (;;) {
                            if (player.waitFrames > 0) {
                                player.waitFrames--;
                            } else {
                                padPressed = x3_PadData[0].pressed;
                                if ((padPressed & PAD_TRIANGLE) != 0) {
                                    break;
                                }
                                if ((padPressed & PAD_START) != 0) {
                                    break;
                                }
                            }
                            x3_xglSleep();
                        }
                        /* kept: the empty do/while (0) is the loop boundary that decides the branch order (NOTSTRICT
                         * without it). */
                        do {
                        } while (0);
                        if ((x3_PadData[0].heldAndPressed & PAD_SOFT_RESET) == PAD_SOFT_RESET) {
                            x3_gameAbortRequest();
                            break;
                        }
                        x3_xglClockShiftStartTime();
                        if ((x3_PadData[0].pressed & PAD_TRIANGLE) != 0) {
                            x3_seVoiceStartDriver(2);
                            player.waitFrames = 64;
                            break;
                        }
                        x3_seVoiceStartDriver(0x1A);
                        player.waitFrames = 32;
                        x3_moviePlayerPause(&player, 0);
                        x3_captionPlayIndex(player.frame_stamp);
                    }
                }
                x3_xglSleep();
            }
            x3_xglSleep();
            x3_moviePlayerReleaseHandle(&player);
            vsyncs.value = 2;
            *(VsyncsPerFrame *)&x3_gVsyncsPerFrame = vsyncs;
            x3_gStudioEntrySkip.value = 0;
            x3_gRenderStateBlock.dispfb_base = 0x70;
            x3_gRenderStateBlock.texture_base = 0x1C0;
            x3_xglRenderDispEnvBlock = savedEnv;
        } else {
            x3_moviePlayerReleaseHandle(&player);
        }
    } while (choice != 0);

    x3_gRenderStateBlock.stretchFullColor = 0;
    x3_xglRenderSwapBase();
    x3_xglRenderLockClear();
    x3_xglSleep();
    x3_xglFontLoad(1, 0);
    x3_xglFontPrintDirect("$init;");
    if (captionPlayMode.imageBuffer != 0) {
        x3_poolBlockFree(captionPlayMode.imageBuffer);
    }
    x3_poolBlockFree(movieWorkBuffer);
    x3_soundSlotSetPause(0, 0);
}

void x3_DrawImage(u8 *framebuffer);
void x3_GameSynopsisDrawPanel(GameSynopsisPanel *panel, int x, int y, int alpha);

/* Included here, not at the top: moviePlayerFrameStep and movieClearGsMemory above call xglSleep before any declaration
 * (an implicit int function), and declaring it earlier changes moviePlayerFrameStep's code. */
#include "main/control_entry.h"

void x3_redraw_frame(void *framebuffer);
extern ImageBitbltPacket TestEnv_0_002BCD00;
extern ImageSyncPacket TransEnv_1_002BCD60;
extern ImageFlushPacket FlushEnv_2_002BCD80;
/* The 28-word VIF payload at 0x002BCDB0 that GameSynopsisDrawPanel sends first. */
extern GameSynopsisPanelHeader x3_gameSynopsisPanelHeaderPacket;
/* The 44-word VIF payload at 0x002BCE20 that GameSynopsisDrawPanel sends second. */
extern GameSynopsisPanelRect x3_gameSynopsisPanelRectPacket;

/*
 * Redraws the displayed page into the work pages with three GS packet templates. TEX0 of the first is built here
 * (0x24020000: buffer width 8 and texture width 2^9; 0xE400 << 20: texture height 2^9, TCC and DECAL; the base is
 * prev_dispfb_base << 5). The second sets FRAME to the page at work_buffer_base (0x80000: buffer width 8) with a sprite
 * ending at XYZ (0x8FF8, 0x8DF7), then to page 0xC0 with width 4 (0x400C0) and a sprite ending at (0x7FF8,
 * 0x7FF7). The third sets FRAME back to prev_dispfb_base. XYZ values are 12.4 fixed point around 2048.
 */
void x3_movieCopyDisplayPage(void) {
    extern GifQword x3_gMovieCopyPageSetupPacket[];
    extern GifQword x3_gMovieCopyPageSpritePacket[];
    extern GifQword x3_gMovieCopyPageRestorePacket[];
    XglPacket *packet;
    u32 gsWord;

    packet = x3_xglPacketGetCurrent();
    x3_gMovieCopyPageSetupPacket[3].reg[0] =
        (u64)(0x24020000 | (x3_gRenderStateBlock.prev_dispfb_base << 5)) | ((u64)0xE400 << 20);
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, x3_gMovieCopyPageSetupPacket, 0x14);
    gsWord = x3_gRenderStateBlock.work_buffer_base | 0x80000;
    x3_gMovieCopyPageSpritePacket[3].reg[0] = gsWord;
    x3_gMovieCopyPageSpritePacket[7].tagWords[0] = 0x8FF8;
    x3_gMovieCopyPageSpritePacket[7].tagWords[1] = 0x8DF7;
    sceVif1PkAddDataN(packet, x3_gMovieCopyPageSpritePacket, 0x20);
    x3_gMovieCopyPageSpritePacket[3].reg[0] = 0x400C0;
    x3_gMovieCopyPageSpritePacket[7].tagWords[0] = 0x7FF8;
    x3_gMovieCopyPageSpritePacket[7].tagWords[1] = 0x7FF7;
    sceVif1PkAddDataN(packet, x3_gMovieCopyPageSpritePacket, 0x20);
    gsWord = x3_gRenderStateBlock.prev_dispfb_base | 0x80000;
    x3_gMovieCopyPageRestorePacket[3].reg[0] = gsWord;
    sceVif1PkAddDataN(packet, x3_gMovieCopyPageRestorePacket, 0x10);
}

extern ImageBitbltPacket x3_movieImageBitbltPacket;
extern ImageSyncPacket x3_movieImageSyncPacket;
extern ImageFlushPacket x3_movieImageFlushPacket;

/* Sends the two halves of the 512x448 frame at framebuffer (FRAME_HALF_BYTES apart) to GS: the BITBLTBUF setup,
 * the sync packet, each half as a DIRECTHL transfer, then the flush packet. A null framebuffer draws nothing. */
void x3_DrawImage(u8 *framebuffer) {
    XglPacket *packet;
    u64 destWidthField;

    if (framebuffer == 0) {
        return;
    }

    packet = x3_xglPacketGetCurrent();
    /* BITBLTBUF: destination page buffer_select << 5, destination width 8
     * (512 pixels) in bits 48-53. */
    destWidthField = 0x8000;
    x3_movieImageBitbltPacket.doublewords[4] = ((u64)x3_gRenderStateBlock.display_buffer_base << 37) | (destWidthField << 36);

    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, x3_movieImageBitbltPacket.doublewords, 0x18);
    sceVif1PkRef(packet, x3_movieImageSyncPacket.doublewords, 2, 0, 0, 0);
    sceVif1PkRef(packet, framebuffer, FRAME_HALF_QWC, 0, VIF_CODE_DIRECTHL | FRAME_HALF_QWC, 0);
    sceVif1PkRef(packet, x3_movieImageSyncPacket.doublewords, 2, 0, 0, 0);
    sceVif1PkRef(packet, &framebuffer[FRAME_HALF_BYTES], FRAME_HALF_QWC, 0, VIF_CODE_DIRECTHL | FRAME_HALF_QWC, 0);
    sceVif1PkRef(packet, x3_movieImageFlushPacket.doublewords, 3, 0, 0, 0);
}

/* Uploads the panel image and draws it at (x, y). 0x6FF8 and 0x71F7 are the GS 12.4 coordinates of the screen
 * origin (1791.5, 1823.4375); alpha goes into the sprite packet. */
void x3_GameSynopsisDrawPanel(GameSynopsisPanel *panel, int x, int y, int alpha) {
    XglPacket *packet;
    u64 extent;
    int origin_x;
    int origin_y;

    if (panel->image == 0) {
        return;
    }
    if (alpha == 0) {
        return;
    }
    packet = x3_xglPacketGetCurrent();
    origin_x = 0x6FF8;
    origin_y = 0x71F7;
    extent = (u64)panel->width | ((u64)panel->height << 32);
    x3_gameSynopsisPanelHeaderPacket.qwc = panel->qwc;
    x3_gameSynopsisPanelRectPacket.alpha = alpha;
    x3_gameSynopsisPanelHeaderPacket.extent = extent;
    x3_gameSynopsisPanelRectPacket.width = panel->width * 16;
    x3_gameSynopsisPanelRectPacket.height = panel->height * 16;
    x3_gameSynopsisPanelRectPacket.top_left_x = x * 16 + origin_x;
    x3_gameSynopsisPanelRectPacket.top_left_y = y * 16 + origin_y;
    x3_gameSynopsisPanelRectPacket.bottom_right_x = (x + panel->width) * 16 + origin_x;
    x3_gameSynopsisPanelRectPacket.bottom_right_y = (y + panel->height) * 16 + origin_y;
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, &x3_gameSynopsisPanelHeaderPacket, 28);
    sceVif1PkRef(packet, panel->image, panel->qwc, 0, VIF_CODE_DIRECTHL | panel->qwc, 0);
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, &x3_gameSynopsisPanelRectPacket, 44);
}

extern BackdropPacket x3_movieBackdropPacket;

/* Blends the page at work_buffer_base over the frame with the given strength: TEX0 (0x24120000: buffer width 8,
 * PSMCT24, texture width 2^9; 0xc800 << 0x13: height 2^9 and TCC) and ALPHA (100 = 0x64: (Cs - Cd) * FIX + Cd, FIX in
 * bits 32..39). */
void x3_DrawBack(int alpha) {
    u64 nonnegative_alpha;
    u64 gs_frame_address_bits;

    nonnegative_alpha = alpha < 0 ? 0 : alpha;
    gs_frame_address_bits = 0xc800;
    x3_movieBackdropPacket.doublewords[6] =
        (0x24120000 | (x3_gRenderStateBlock.work_buffer_base << 5)) | (gs_frame_address_bits << 0x13);
    x3_movieBackdropPacket.doublewords[8] = (nonnegative_alpha << 32) | 100;
    FlushCache(0);
    sceVif1PkRef(x3_xglPacketGetCurrent(), x3_movieBackdropPacket.doublewords, 10, 0, 0, 0);
}

/* Draws framebuffer with DrawImage on two frames, with xglSleep before, between and after the draws. */
void x3_redraw_frame(void *framebuffer) {
    x3_xglSleep();
    x3_DrawImage(framebuffer);
    x3_xglSleep();
    x3_DrawImage(framebuffer);
    x3_xglSleep();
}

/* GIF packet of the icon (PACKED, 9 registers): texture flush, TEX0, ALPHA, then the sprite and
 * the ALPHA reset. Typed members (not one union of words) give the stores their alias sets. */
typedef struct MovieIconPacket {
    u32 giftag[4];     /* 0x00 */
    u64 texflush[2];   /* 0x10: A+D, data unused */
    u64 tex0[2];       /* 0x20: packed TEX0_1 */
    u64 alpha[2];      /* 0x30: A+D ALPHA_1 */
    u32 rgbaq[4];      /* 0x40 */
    u32 uv0[4];        /* 0x50 */
    u32 xyz0[4];       /* 0x60 */
    u32 uv1[4];        /* 0x70 */
    u32 xyz1[4];       /* 0x80 */
    u64 alphaReset[2]; /* 0x90: A+D ALPHA_1 */
} MovieIconPacket;

#define MOVIE_ICON_PACKET ((MovieIconPacket *)(SCRATCHPAD_BASE + 0x100))
#define MOVIE_ICON_PACKET_QWC 10
#define MOVIE_ICON_GIFTAG_LO 0x8001       /* NLOOP 1, EOP */
#define MOVIE_ICON_GIFTAG_HI 0x90AB4000   /* PRE, PRIM sprite (textured, blended), 9 registers */
#define MOVIE_ICON_GIFTAG_REGS 0x53531E6E /* A+D, TEX0_1, A+D, RGBAQ, UV, XYZ2, UV, XYZ2 */
#define MOVIE_ICON_TEX0 0x2007668629343800ULL
#define MOVIE_ICON_ALPHA_BLEND 0x44 /* ALPHA_1: (Cs - Cd) * As + Cd */
#define MOVIE_ICON_WIDTH 18
#define MOVIE_ICON_HEIGHT 17
#define MOVIE_ICON_V 151        /* texel row of the icon strip */
#define MOVIE_ICON_STEP 20      /* x advance per icon */
#define MOVIE_ICON_SUBPIXEL_X 8 /* added to the 12.4 corner positions */
#define MOVIE_ICON_SUBPIXEL_Y 0x27

extern u8 x3_gMenuAtlasBuffer[];
void x3_xglPacketTextureTrans(void *buffer);
void sceVif1PkCloseDirectHLCode(XglPacket *packet);
void sceVif1PkOpenDirectHLCode(XglPacket *packet, unsigned int count);
void sceVif1PkAddDirectDataN(XglPacket *packet, const void *data, unsigned int qwc);

/*
 * Closes an open DIRECTHL code of rec->packet (dropping it when it is still empty), flushes the
 * font buffer, then adds a textured 18x17 sprite (the icon of `iconIndex`) at the record's position
 * and advances rec->x. It is the font's inline icon callback; the original reads the positions signed.
 */
void x3_movieFontIconDraw(FontDrawCursor *rec, s32 iconIndex) {
    MovieIconPacket *spr;
    s32 alphaMode;
    int iconU;
    int iconLeft;
    int iconTop;

    /* An open DIRECTHL code that is still only its code word is taken back: the write cursor steps over it. */
    if (rec->packet->directCode != 0) {
        u32 *directCodeState = rec->packet->directState;
        if (directCodeState != 0) {
            sceVif1PkCloseDirectHLCode(rec->packet);
            if (*directCodeState == VIF_CODE_DIRECTHL) {
                rec->packet->write_cursor -= 4;
            }
        }
    }
    /* An array address, so always true (gcc warns): the original tests it. */
    if (x3_gMenuAtlasBuffer) {
        x3_xglPacketTextureTrans(x3_gMenuAtlasBuffer);
    }
    /* Held in a local: the original keeps it in a saved register across the calls. */
    alphaMode = MOVIE_ICON_ALPHA_BLEND;
    sceVif1PkCnt(rec->packet, 0);
    sceVif1PkOpenDirectHLCode(rec->packet, 0);
    iconLeft = ((s16)rec->offset_x + (s16)rec->x) << 4;
    {
        /* First texel column of each mode's icon. A local initialised array, as in the original:
         * it is copied from its constant (in .sdata) after the calls above. */
        u8 iconColumn[4] = {0x01, 0x12, 0x24, 0x36};

        iconU = iconColumn[iconIndex] << 4;
        iconTop = ((s16)rec->offset_y + (s16)rec->y) << 4;
        spr = MOVIE_ICON_PACKET;
        spr->giftag[0] = MOVIE_ICON_GIFTAG_LO;
        spr->giftag[1] = MOVIE_ICON_GIFTAG_HI;
        spr->giftag[2] = MOVIE_ICON_GIFTAG_REGS;
        spr->giftag[3] = GIF_AD;
        spr->texflush[1] = GS_TEXFLUSH;
        spr->tex0[0] = MOVIE_ICON_TEX0;
        spr->alpha[0] = alphaMode;
        spr->alpha[1] = GS_ALPHA_1;
        spr->rgbaq[0] = MOVIE_ICON_RGB;
        spr->rgbaq[1] = MOVIE_ICON_RGB;
        spr->rgbaq[2] = MOVIE_ICON_RGB;
        spr->rgbaq[3] = rec->alpha;
        spr->uv0[0] = iconU;
        spr->uv0[1] = MOVIE_ICON_V << 4;
        spr->xyz0[0] = iconLeft + MOVIE_ICON_SUBPIXEL_X;
        spr->xyz0[1] = iconTop + MOVIE_ICON_SUBPIXEL_Y;
        spr->xyz0[2] = rec->depth;
        spr->xyz0[3] = 0;
        spr->uv1[0] = iconU + (MOVIE_ICON_WIDTH << 4);
        spr->uv1[1] = (MOVIE_ICON_V + MOVIE_ICON_HEIGHT) << 4;
        rec->x += MOVIE_ICON_STEP;
        spr->xyz1[0] = iconLeft + MOVIE_ICON_SUBPIXEL_X + (MOVIE_ICON_WIDTH << 4);
        spr->xyz1[1] = iconTop + MOVIE_ICON_SUBPIXEL_Y + (MOVIE_ICON_HEIGHT << 4);
        spr->xyz1[2] = rec->depth;
        spr->xyz1[3] = 0;
        spr->alphaReset[0] = 0;
        spr->alphaReset[1] = GS_ALPHA_1;
    }
    sceVif1PkAddDirectDataN(rec->packet, spr, MOVIE_ICON_PACKET_QWC);
}

/* Relocates a caption string table (offsets to pointers), then expands the escape codes of every string in place. */
void x3_captionTableRelocate(u8 *textTableBase, s32 tag) {
    u32 *tableWords;
    u32 *limit;
    u32 wordValue;
    u8 *stringDst;
    u8 *stringSrc;
    s16 escapeCode; /* 16-bit character code: the original does its arithmetic in HImode */

    /* Pass 1: add the base address to every word; the first word sets the end of the table. */
    limit = (u32 *)(textTableBase + 0x1000);
    tableWords = (u32 *)textTableBase;
    if (tableWords < limit) {
        do {
            wordValue = *tableWords + (u32)textTableBase;
            *tableWords = wordValue;
            if (tableWords == (u32 *)textTableBase) {
                limit = (u32 *)wordValue;
            }
            tableWords++;
        } while (tableWords < limit);
    }

    /* Pass 2: rewrite each text string in place, expanding escape codes. */
    tableWords = (u32 *)textTableBase;
    if (tableWords < limit) {
        do {
            stringSrc = (u8 *)*tableWords;
            stringDst = stringSrc;
            do {
                escapeCode = (s8)*stringSrc++;
                if (escapeCode == '\\') {
                    escapeCode = (s8)*stringSrc++;
                    if (escapeCode == 'n') {
                        escapeCode = 0xA;
                    } else if (escapeCode == 'b') {
                        stringDst[0] = 0x17;
                        stringDst[1] = (u32)x3_movieFontIconDraw >> 16;
                        stringDst[2] = (u32)x3_movieFontIconDraw >> 8;
                        stringDst[3] = (u32)x3_movieFontIconDraw;
                        stringDst[4] = 0;
                        stringDst[5] = 0;
                        stringDst[6] = 0;
                        stringDst += 7;
                        escapeCode = (s8)stringSrc[5] + 0xD0;
                        stringSrc += 6;
                    } else if ((u16)(escapeCode - '0') < 8) {
                        u32 octal = 0;
                        do {
                            octal = octal * 8 + (escapeCode & 7);
                            escapeCode = (s8)*stringSrc++;
                        } while ((u32)(escapeCode - '0') < 8);
                        stringSrc--;
                        escapeCode = (s16)(octal + 0x100);
                    }
                } else if (escapeCode == '$') {
                    do {
                        *stringDst++ = escapeCode;
                        escapeCode = (s8)*stringSrc++;
                    } while (escapeCode != ';');
                } else if ((s8)escapeCode < 0) {
                    *stringDst++ = escapeCode;
                    escapeCode = (s8)*stringSrc++;
                } else if (tag > 0) {
                    if ((escapeCode & 0xF8) == '0') {
                        escapeCode = tag + '0';
                    }
                }
                *stringDst++ = escapeCode;
            } while (escapeCode != 0);
            tableWords++;
        } while (tableWords < limit);
    }
}

extern unsigned char movieCdReadBuffer[];

/* Loads a text table of a screen (the intermission, the disc change screen) to location: the language code goes into
 * movieCdReadBuffer and the file is read there; captionTableRelocate then relocates the table with textTag as its
 * digit tag. Nothing is started. */
void x3_screenTextTableLoad(s32 location, s32 textTag) {
    x3_xglGetLanguageCode((char *)movieCdReadBuffer);
    x3_xglCdReadFile(movieCdReadBuffer - 4, (void *)location, 0, CD_NOTIFY_CURRENT);
    x3_captionTableRelocate((u8 *)location, textTag);
}

/* Game over screen: decodes its picture, fades it in from the previous frame, waits at least 121 frames for START or
 * CIRCLE, then fades it out (ALPHA 0x62: Cd - Cs * FIX, FIX rising to 0xFF). */
void x3_gameOverScreen(void) {
    extern u8 gGameOverPictureLangPath[];
    extern u64 x3_gGameOverFadePacket[];
    u8 *screenBuffer;
    JpegDecodeControl jpegRequest;
    int fade;
    int idleFrames;
    XglPacket *packet;

    x3_soundChannelsReset();
    x3_soundSlotsReset();
    x3_movieCopyDisplayPage();
    x3_xglSleep();
    x3_xglRenderClearDepth();
    screenBuffer = (u8 *)x3_poolBlockAlloc(SCREEN_BUFFER_SIZE);
    x3_xglGetLanguageCode(gGameOverPictureLangPath);
    x3_xglCdReadFile(&gGameOverPictureLangPath[-4], screenBuffer + SCREEN_JPEG_OFFSET, 0, CD_NOTIFY_DUMMY);
    memset(&jpegRequest, 0, sizeof(jpegRequest));
    jpegRequest.jpegBytes = screenBuffer + SCREEN_JPEG_OFFSET;
    jpegRequest.decodedBuffer = screenBuffer;
    x3_xglJpegDecode(&jpegRequest);
    fade = 0x80;
    idleFrames = 0;
    for (;;) {
        if (fade > 0) {
            fade -= 2;
        } else {
            idleFrames++;
            if (idleFrames >= 0x79 && (x3_PadData[0].pressed & (PAD_START | PAD_CIRCLE)) != 0) {
                break;
            }
        }
        x3_DrawImage(screenBuffer);
        x3_DrawBack(fade);
        x3_xglSleep();
    }
    x3_xglSleep();
    fade = 4;
    do {
        x3_DrawImage(screenBuffer);
        x3_gGameOverFadePacket[4] = ((u64)fade << 32) | 0x62;
        FlushCache(0);
        packet = x3_xglPacketGetCurrent();
        sceVif1PkRef(packet, x3_gGameOverFadePacket, 6, 0, 0, 0);
        x3_xglSleep();
        if (fade >= 0xFF) {
            break;
        }
        fade += 4;
        if (fade >= 0x100) {
            fade = 0xFF;
        }
    } while (1);
    x3_soundSlotsReset();
    x3_xglSleep();
    x3_xglSleep();
    x3_poolBlockFree(screenBuffer);
}

/* K&R on purpose: the real function returns nothing, but the full prototype, void (const char *), changes this
 * TU's code. captionStepText above calls it as an implicit int function and captionDrawCues declares it void in
 * block scope. An int return here would make discChangeScreenRun below keep a result the original never had. */
void x3_screenTextPrintEntry(u8 **textTable, s32 textIndex) {
    x3_xglFontPrintDirect("$alpha0,1,0,1,0,0x80;");
    x3_xglFontPrintDirect(textTable[10]);
    x3_xglFontPrintDirect(textTable[textIndex]);
}

int x3_discChangeScreenRun(int mode);

const char x3_gIntermissionSoundName[16] = "sys\\system08\000\000\000\000";
const char x3_gIntermissionPlaylistStartName[16] = "sys\\system09\000\000\000\000";
const char x3_gIntermissionPlaylistNextName[16] = "sys\\system10\000\000\000\000";

/* Intermission screen queued in gGameLoopRuntimeStorage.pendingMovie: shows the numbered picture with its text
 * entries, offers the save screen (saveScreenRun) on CIRCLE and a confirmation on CROSS, and asks for disc 2 through
 * the disc change screen (discChangeScreenRun) when the save state index is 0xF0. */
void x3_intermissionScreenRun(void) {
    extern u8 x3_gIntermissionPicturePath[];
    extern const char x3_gIntermissionSoundName[];
    extern const char x3_gIntermissionPlaylistStartName[];
    extern const char x3_gIntermissionPlaylistNextName[];
    s32 pendingCount;
    u8 *screenBuffer;
    u8 *movieDst;
    JpegDecodeControl jpegRequest;
    int fade;
    int holdFrames;
    int quit;

    quit = 0;
    if ((GAME_LOOP_BLOCK->loopFlags & LOOP_FLAG_ABORT) != 0) {
        return;
    }
    pendingCount = GAME_LOOP_BLOCK->pendingMovie;
    if (pendingCount == 0 || x3_gGameBootMode == 2) {
        return;
    }
    GAME_LOOP_BLOCK->pendingMovie = 0;
    x3_soundChannelsReset();
    x3_soundSlotSetVolume(0, 0, 8);
    x3_soundSlotSetVolume(1, 0, 8);
    while (x3_xglCdServiceIfPending() != 0) {
    }
    screenBuffer = (u8 *)x3_poolBlockAlloc(SCREEN_BUFFER_SIZE);
    movieDst = screenBuffer + INTERMISSION_FILE_OFFSET;
    x3_gIntermissionPicturePath[9] = pendingCount / 10 + '0';
    x3_gIntermissionPicturePath[10] = pendingCount % 10 + '0';
    if (x3_xglCdReadFile(x3_gIntermissionPicturePath, movieDst, 0, CD_NOTIFY_DUMMY) < 0) {
        return;
    }
    memset(&jpegRequest, 0, sizeof(jpegRequest));
    jpegRequest.jpegBytes = movieDst;
    jpegRequest.decodedBuffer = screenBuffer;
    x3_xglJpegDecode(&jpegRequest);
    x3_screenTextTableLoad((s32)movieDst, 0);
    x3_movieCopyDisplayPage();
    x3_xglSleep();
    fade = 0x80;
    holdFrames = 0;
    for (;;) {
        if (fade > 0) {
            fade -= 2;
        } else {
            holdFrames++;
            if (holdFrames >= 6) {
                break;
            }
        }
        x3_DrawImage(screenBuffer);
        x3_DrawBack(fade);
        x3_xglSleep();
    }
    x3_soundSlotStop(1);
    x3_soundSlotSetVolume(1, -1, 0);
    x3_soundSlotStartNumbered(1, (s32)x3_gIntermissionSoundName);
    for (;;) {
        x3_DrawImage(screenBuffer);
        if ((x3_PadData[0].pressed & PAD_CIRCLE) != 0) {
            x3_seVoiceStartDefault(2);
            x3_soundSlotSetVolume(1, 0, 8);
            x3_xglSleep();
            x3_DrawImage(screenBuffer);
            if (x3_saveScreenRun(4) != 0) {
                x3_poolBlockFree(screenBuffer);
                screenBuffer = 0;
                break;
            }
            x3_soundSlotStop(1);
            x3_soundSlotSetVolume(1, -1, 0);
            x3_soundSlotStartNumbered(1, (s32)x3_gIntermissionSoundName);
        }
        x3_screenTextPrintEntry((u8 **)movieDst, 0xB);
        if ((x3_PadData[0].pressed & PAD_CROSS) != 0) {
            x3_seVoiceStartDefault(8);
            x3_soundSlotPlayPlaylist(1, x3_gIntermissionPlaylistStartName, x3_gIntermissionPlaylistNextName, 0);
            do {
                x3_xglSleep();
                x3_DrawImage(screenBuffer);
                x3_screenTextPrintEntry((u8 **)movieDst, 0xC);
            } while ((x3_PadData[0].pressed & (PAD_CIRCLE | PAD_CROSS)) == 0);
            if ((x3_PadData[0].pressed & PAD_CIRCLE) != 0) {
                x3_seVoiceStartDefault(2);
                x3_soundSlotSetVolume(1, 0, 8);
                x3_redraw_frame(screenBuffer);
                break;
            }
            x3_seVoiceStartDefault(8);
            x3_soundSlotStartNumbered(1, (s32)x3_gIntermissionSoundName);
        }
        if ((x3_PadData[0].heldAndPressed & PAD_SOFT_RESET) == PAD_SOFT_RESET) {
            x3_gameAbortRequest();
            quit = 1;
            break;
        }
        x3_xglSleep();
    }
    x3_xglSleep();
    if (screenBuffer != 0) {
        x3_poolBlockFree(screenBuffer);
    }
    if (quit == 0 && x3_storyProgressGet() == 0xF0) {
        x3_discChangeScreenRun(2);
    }
}

const char x3_gDiscChangeTablePath[16] = "mnu\\diskchg.bin\000";

/*
 * Disc change screen: discMode & 0xF is the disc wanted (1 or 2; anything else returns -1). Loads the
 * diskchg.bin text and sound tables and the JPEG background, then waits until that disc is in the drive,
 * showing a status text (and its sound) for the drive state. With discMode > 0x10 the work area is the fixed
 * 0xE00000 buffer, otherwise it is allocated. Returns 1 when the player quits with the pad, else 0.
 */
s32 x3_discChangeScreenRun(s32 discMode) {
    extern const char x3_gDiscChangeTablePath[];
    extern u8 x3_gDiscChangeSoundIndexTable[];
    JpegDecodeControl jpegRequest;
    s32 soundCheck;
    u8 *discWork;
    s32 soundWorkBytes;
    s32 disc;
    s32 diskMask;
    s32 fade;
    s32 quitResult;
    s32 diskStatus;
    s32 selected;
    int *soundTable;
    s32 shownSound;
    u8 *workCursor;
    s32 pending;
    char **discTexts;
    s32 hadError;
    int *relocCursor;
    int *soundTableEnd;
    s32 readyText;
    s32 wrongDiscText;

    disc = discMode & 0xF;
    diskMask = 1 << (disc - 1);
    quitResult = 0;
    if ((unsigned)(disc - 1) >= 2) {
        return -1;
    }
    fade = x3_xglRenderGlobalFadeValueGet();
    x3_xglRenderGlobalFadeValueSet(0);
    x3_soundWorkSource(1, &soundCheck, 0);
    soundWorkBytes = soundCheck != 0 ? 0 : MOVIE_CLEAR_BYTES;
    /* discMode == 0x10 allocates and is never freed below; not reachable, disc 0 has returned. */
    if (discMode > 0x10) {
        discWork = (u8 *)DISC_CHANGE_FIXED_WORK_ADDRESS;
    } else {
        discWork = x3_poolBlockAlloc(SCREEN_BUFFER_SIZE + soundWorkBytes);
    }
    workCursor = discWork;
    if (soundWorkBytes > 0) {
        x3_soundWorkSource(1, workCursor, soundWorkBytes);
        workCursor += soundWorkBytes;
    }
    /* do ... while (0) is only a break target: the screen is skipped when the wanted disc is already in. */
    do {
        pending = 0;
        diskStatus = x3_xglCdDiskCheck();
        if (diskStatus == DISC_CHECK_RETRY) {
            pending = 1;
            diskStatus = x3_xglCdDiskCheck();
        }
        if (diskStatus > 0 && (diskStatus & diskMask) != 0) {
            if (pending != 0) {
                x3_xglCdArcReset();
            }
            break;
        }
        discTexts = (char **)workCursor;
        x3_screenTextTableLoad((s32)discTexts, disc);
        workCursor += DISC_CHANGE_NAMES_BYTES;
        /* The table's words are offsets turned into addresses in place, kept as ints. */
        soundTable = (int *)workCursor;
        workCursor += DISC_CHANGE_TABLE_BYTES;
        x3_xglCdReadFile(x3_gDiscChangeTablePath, soundTable, 4, CD_NOTIFY_DUMMY);
        relocCursor = soundTable;
        soundTableEnd = (int *)((u8 *)soundTable + ((soundTable[0] + 0x3F) & ~0x3F));
        soundTable[0] = 0;
        for (; relocCursor < soundTableEnd; relocCursor++) {
            *relocCursor += (int)soundTableEnd;
        }
        memset(&jpegRequest, 0, sizeof(jpegRequest));
        hadError = 0;
        jpegRequest.jpegBytes = (u8 *)soundTable[0];
        jpegRequest.decodedBuffer = workCursor;
        x3_xglJpegDecode(&jpegRequest);
        x3_soundSlotStop(1);
        pending = 0;
        x3_soundSlotSetVolume(1, -1, 0);
        shownSound = 0;
        /* Text indices held in locals, as the original does: readyText lives in a saved register and
         * wrongDiscText is rematerialized at its use (li a0,2), like the -3 status constant. */
        readyText = 4;
        wrongDiscText = 2;
        for (;;) {
            x3_DrawImage(workCursor);
            diskStatus = x3_xglCdDiskCheck();
            if (diskStatus == DISC_CHECK_RETRY) {
                hadError = 1;
            }
            if (diskStatus > 0 && (diskStatus & diskMask) != 0) {
                if (pending == 1) {
                    break;
                }
                x3_xglCdArcReset();
                pending = 1;
            } else {
                if (pending != 0) {
                    diskStatus = DISC_CHECK_REMOVED;
                }
                pending = 0;
            }
            selected = 1;
            x3_xglFontPrintDirect(discTexts[0]);
            x3_xglFontPrintDirect("$alpha0,1,0,1,0,0x80;");
            if (hadError != 0) {
                if (diskStatus <= 0) {
                    selected = diskStatus != DISC_CHECK_REMOVED ? diskStatus + 3 : readyText;
                } else {
                    selected = (diskStatus & diskMask) != 0 ? readyText : wrongDiscText;
                }
            }
            x3_xglFontPrintDirect(discTexts[selected]);
            /* gDiscChangeSoundIndexTable holds one byte per status text row (from 1) and disc (1 or 2): two sound table
             * indices, one per nibble. The low nibble is started when the byte changes; `shown` keeps that byte, and
             * gets 0x100 added once the high nibble's sound has been started after the first one ends. */
            {
                u8 want = x3_gDiscChangeSoundIndexTable[selected * 2 + disc - 3];
                if (want != (shownSound & 0xFF)) {
                    x3_soundSlotStartMemory(1, soundTable[want & 0xF]);
                    shownSound = want;
                } else if (shownSound < 0x100 && (shownSound & 0xF0) != 0) {
                    if (x3_soundSlotStatus(1) == 5) {
                        x3_soundSlotStartMemory(1, soundTable[(shownSound >> 4) & 0xF]);
                        shownSound += 0x100;
                    }
                }
            }
            if (selected != readyText && (x3_PadData[0].heldAndPressed & PAD_SOFT_RESET) == PAD_SOFT_RESET) {
                x3_gameAbortRequest();
                quitResult = 1;
                break;
            }
            x3_xglSleep();
        }
    } while (0);
    x3_xglRenderGlobalFadeValueSet(fade);
    x3_xglSleep();
    x3_xglSleep();
    if (soundWorkBytes > 0) {
        x3_soundWorkSource(1, 0, 0);
    }
    if (discMode < 0x10) {
        x3_poolBlockFree(discWork);
    }
    return quitResult;
}

/* Prints prefix, text and suffix with xglFontPrintDirect, in that order; a null argument is skipped. */
void x3_fontPrintOptionalTriple(char *prefix, char *text, char *suffix) {
    if (prefix != 0) {
        x3_xglFontPrintDirect(prefix);
    }
    if (text != 0) {
        x3_xglFontPrintDirect(text);
    }
    if (suffix != 0) {
        x3_xglFontPrintDirect(suffix);
    }
}

/* Prints the fixed tags $init, $az1, $prop1 and $han1, then labelText and labelValue (a null argument is skipped). */
void x3_fontPrintLabelValue(char *labelText, char *labelValue) {
    x3_fontPrintOptionalTriple("$init;$az1;$prop1;$han1;", labelText, labelValue);
}

/* Prints statusRowValue with prefix: four copies offset one pixel left, right, up and down ($rx and $ry tags)
 * and a grey copy on top, which draws the outline. */
void x3_fontPrintOutlined(char *prefix, char *statusRowValue) {
    x3_fontPrintLabelValue("$alpha0,1,0,1,0,128;$bg0;", 0);
    x3_fontPrintOptionalTriple(prefix, "$rx-1;", statusRowValue);
    x3_fontPrintOptionalTriple(prefix, "$ry-1;", statusRowValue);
    x3_fontPrintOptionalTriple(prefix, "$ry+1;", statusRowValue);
    x3_fontPrintOptionalTriple(prefix, "$rx+1;", statusRowValue);
    x3_fontPrintOptionalTriple(prefix, "$colc0c0c0;", statusRowValue);
}

/* progress < threshold selects the synopsis image number of the step. */
typedef struct SynopsisStep {
    s16 threshold;
    s16 image;
} SynopsisStep;

typedef struct Rgba8 {
    u8 r;
    u8 g;
    u8 b;
    u8 a;
} Rgba8;

typedef struct SynopsisText {
    char text[0x100];
} SynopsisText;

/* The synopsis step table, copied into the frame by synopsisLoad. */
typedef struct SynopsisStepTable {
    SynopsisStep rows[79];
} SynopsisStepTable;

SynopsisStepTable x3_gSynopsisStepTable = {
    {{1, 5},     {8, 10},    {13, 20},   {22, 30},   {27, 40},   {28, 50},   {33, 50},   {34, 60},   {35, 70},
     {38, 70},   {39, 80},   {41, 90},   {53, 100},  {57, 100},  {60, 110},  {71, 120},  {74, 120},  {82, 130},
     {84, 140},  {88, 150},  {90, 160},  {97, 160},  {102, 170}, {105, 180}, {108, 190}, {109, 200}, {115, 210},
     {119, 220}, {120, 230}, {121, 240}, {122, 250}, {125, 260}, {126, 270}, {130, 280}, {131, 290}, {132, 300},
     {135, 310}, {137, 310}, {141, 320}, {144, 330}, {145, 340}, {147, 350}, {148, 360}, {149, 370}, {151, 380},
     {152, 390}, {153, 391}, {156, 400}, {162, 410}, {165, 420}, {177, 430}, {178, 440}, {187, 450}, {193, 460},
     {199, 470}, {205, 480}, {209, 490}, {211, 500}, {220, 510}, {222, 520}, {223, 530}, {240, 540}, {257, 550},
     {262, 560}, {269, 570}, {271, 580}, {284, 590}, {286, 600}, {289, 610}, {309, 620}, {314, 630}, {325, 640},
     {332, 641}, {336, 642}, {344, 643}, {353, 643}, {366, 650}, {390, 660}, {393, 670}}};
const char x3_gSynopsisOverlayPath[16] = "mnu\\xx\\syno.png\000";

/*
 * Loads the synopsis screen for the current story progress to loadAddress:
 * picks the image number from a threshold table, reads and decodes the
 * "mnu\\syno\\NNN.jpg" background, blends the overlay png into it, loads
 * the text table and copies the two text blocks next to it. Returns the
 * table step index, or -1 when the image file is missing.
 */
int x3_synopsisLoad(int synopsisLoadAddress) {
    extern u8 x3_gSynopsisPicturePath[];
    extern u8 gSynopsisTextLangPath[];
    extern char *x3_gSynopsisOverlayPathPtr;
    s32 progress = x3_gSaveImage.savedState.storyProgress;
    SynopsisStepTable table = x3_gSynopsisStepTable;
    /* The words of a JpegDecodeControl (word 0 jpegBytes, word 1 decodedBuffer). Written as an int array here:
     * the struct form moves the store of synopsisCrossfadeState.imageAddress ahead of these two stores. */
    s32 jpegRequest[8];
    PngContext pngDecode;
    u8 *synopsisBytes;
    u8 *pngWorkBuffer;
    s32 rowIndex;
    s32 number;
    Rgba8 *blendSrc;
    Rgba8 *blendDst;
    u8 weight;
    u8 inverse;
    s32 blendCount;
    Rgba8 *pixel;
    s32 i;

    synopsisBytes = (u8 *)synopsisLoadAddress;
    /* A negative progress selects table row -progress - 1 directly; otherwise the row is searched by threshold. */
    rowIndex = -progress;
    if (progress >= 0) {
        if (progress >= SYNOPSIS_PROGRESS_LIMIT &&
            x3_gSaveImage.savedState.inventoryTable[SYNOPSIS_SKIP_ITEM_CATEGORY * INVENTORY_CATEGORY_CAPACITY +
                                                 SYNOPSIS_SKIP_ITEM_ID] != 0) {
            progress = SYNOPSIS_PROGRESS_FALLBACK;
        }
        for (rowIndex = 0; progress >= table.rows[rowIndex].threshold; rowIndex++) {
        }
        rowIndex++;
    }
    number = table.rows[rowIndex - 1].image;
    x3_gSynopsisPicturePath[9] = number / 100 + '0';
    x3_gSynopsisPicturePath[10] = number / 10 % 10 + '0';
    x3_gSynopsisPicturePath[11] = number % 10 + '0';
    if (x3_xglCdReadFile(x3_gSynopsisPicturePath, synopsisBytes, 0, CD_NOTIFY_DUMMY) < 0) {
        return -1;
    }
    memset(jpegRequest, 0, sizeof(JpegDecodeControl));
    jpegRequest[0] = (s32)synopsisBytes;
    synopsisCrossfadeState.imageAddress = (int)(synopsisBytes + SYNOPSIS_IMAGE_OFFSET);
    jpegRequest[1] = (s32)(synopsisBytes + SYNOPSIS_IMAGE_OFFSET);
    x3_xglJpegDecode((JpegDecodeControl *)jpegRequest);
    synopsisCrossfadeState.panel.width = SYNOPSIS_PANEL_WIDTH;
    synopsisCrossfadeState.panel.height = SYNOPSIS_PANEL_HEIGHT;
    synopsisCrossfadeState.panel.image = (void *)(synopsisCrossfadeState.imageAddress + SYNOPSIS_PANEL_OFFSET);
    synopsisCrossfadeState.panel.qwc = SYNOPSIS_PANEL_PIXELS * 4 / 16;
    /* Opaque alpha for the overlay panel. */
    pixel = (Rgba8 *)synopsisCrossfadeState.panel.image;
    for (i = 0; i < SYNOPSIS_PANEL_PIXELS; i++) {
        pixel->a = MOVIE_ICON_RGB;
        pixel++;
    }
    pngWorkBuffer = synopsisBytes + SYNOPSIS_BLEND_PIXELS;
    x3_xglGetLanguageCode(x3_gSynopsisOverlayPathPtr + 4);
    pngDecode.pixels = (Rgba8 *)SYNOPSIS_PNG_PIXELS_ADDRESS;
    pngDecode.source = synopsisBytes;
    x3_xglCdReadFile(x3_gSynopsisOverlayPathPtr, synopsisBytes, 0, CD_NOTIFY_DUMMY);
    pngContextInit(&pngDecode, pngWorkBuffer);
    pngContextReadInfo(&pngDecode);
    /* Blend the decoded overlay into the background (weights out of 0x80). */
    blendSrc = pngDecode.pixels;
    blendDst = (Rgba8 *)(synopsisCrossfadeState.imageAddress + SYNOPSIS_BLEND_OFFSET);
    for (blendCount = 0; blendCount < SYNOPSIS_BLEND_PIXELS; blendCount++) {
        if (blendSrc->a != 0) {
            weight = (blendSrc->a + 1) >> 1;
            inverse = 0x80 - weight;
            blendDst->r = (blendDst->r * inverse + blendSrc->r * weight) >> 7;
            blendDst->g = (blendDst->g * inverse + blendSrc->g * weight) >> 7;
            blendDst->b = (blendDst->b * inverse + blendSrc->b * weight) >> 7;
        }
        blendSrc++;
        blendDst++;
    }
    /* gSynopsisTextLangPath points 4 bytes into the path string (past its directory prefix); the read takes the whole
     * path. */
    x3_xglGetLanguageCode(gSynopsisTextLangPath);
    x3_xglCdReadFile(&gSynopsisTextLangPath[-4], synopsisBytes, 0, CD_NOTIFY_DUMMY);
    x3_captionTableRelocate(synopsisBytes, 0);
    synopsisCrossfadeState.outTextAddress = (int)(synopsisBytes + SYNOPSIS_TEXT_OFFSET);
    *(SynopsisText *)synopsisCrossfadeState.outTextAddress = *((SynopsisText **)synopsisBytes)[0];
    synopsisCrossfadeState.inTextAddress = synopsisCrossfadeState.outTextAddress - 0x100;
    *(SynopsisText *)synopsisCrossfadeState.inTextAddress = *((SynopsisText **)synopsisBytes)[1];
    return rowIndex;
}

/* A text/label pair of the synopsis table. */
typedef struct SynopsisLine {
    char *text;
    char *label;
} SynopsisLine;

/* The table starts with string pointers (indexed by SYNOPSIS_STRING_*); from +0x18 it is read as one text/label
 * pair per row. Rows start at 1, so the pairs read as rows follow the header strings. */
typedef union SynopsisTable {
    char *strings[8];
    struct {
        char *unmodeled_00[6];
        SynopsisLine lines[2]; /* indexed by the row synopsisLoad returns; more follow */
    };
} SynopsisTable;

#define SYNOPSIS_STRING_TITLE 2
#define SYNOPSIS_STRING_TEXT_PREFIX 3
#define SYNOPSIS_STRING_LABEL_PREFIX 4
#define SYNOPSIS_STRING_TEXT_HEADING 5
#define SYNOPSIS_STRING_LABEL_HEADING 6
#define SYNOPSIS_STRING_LINE_PREFIX 7

/*
 * Shows the synopsis text/label pair of the selected table row for two frames. It first runs the disc change
 * screen when a save state exists, then, when the synopsis menu flag gGameBootMode is set, loads the table at
 * SYNOPSIS_TABLE_ADDRESS with synopsisLoad.
 */
void x3_synopsisShow(void) {
    unsigned short menuFlag;
    SynopsisTable *synopsisTable;
    char *text;
    char *label;
    int bootMode;
    int loadResult;
    int row;
    int frame;

    synopsisTable = (SynopsisTable *)SYNOPSIS_TABLE_ADDRESS;
    /* Read twice, as in the original: mode is range-checked, menuFlag is refreshed after discChangeScreenRun below. */
    bootMode = x3_gGameBootMode;
    menuFlag = x3_gGameBootMode;
    synopsisCrossfadeState.imageAddress = 0;
    if (bootMode >= 2) {
        return;
    }
    if (bootMode < 0) {
        return;
    }
    if (x3_gSaveImage.savedState.storyProgress >= 0) {
        if (x3_gSaveImage.savedState.storyProgress < 0xF0) {
            loadResult = x3_discChangeScreenRun(0x11);
        } else {
            loadResult = x3_discChangeScreenRun(0x12);
        }
        menuFlag = x3_gGameBootMode;
        if (loadResult == 1) {
            return;
        }
    }
    if (menuFlag == 0) {
        return;
    }
    x3_xglRenderClearDepth();
    row = x3_synopsisLoad(SYNOPSIS_TABLE_ADDRESS);
    if (row < 0) {
        return;
    }
    x3_xglSleep();
    text = ((SynopsisTable *)SYNOPSIS_TABLE_ADDRESS)->lines[row].text;
    label = ((SynopsisTable *)SYNOPSIS_TABLE_ADDRESS)->lines[row].label;
    for (frame = 0; frame < 2; frame++) {
        x3_DrawImage((u8 *)synopsisCrossfadeState.imageAddress);
        x3_fontPrintLabelValue((char *)synopsisCrossfadeState.outTextAddress, 0);
        if (*text != '-') {
            x3_fontPrintOutlined(synopsisTable->strings[SYNOPSIS_STRING_TEXT_PREFIX],
                              synopsisTable->strings[SYNOPSIS_STRING_TEXT_HEADING]);
            x3_fontPrintLabelValue(synopsisTable->strings[SYNOPSIS_STRING_LINE_PREFIX], text);
            if (*label != '-') {
                x3_fontPrintOutlined(synopsisTable->strings[SYNOPSIS_STRING_LABEL_PREFIX],
                                  synopsisTable->strings[SYNOPSIS_STRING_LABEL_HEADING]);
                x3_fontPrintLabelValue(synopsisTable->strings[SYNOPSIS_STRING_LINE_PREFIX], label);
            }
        } else {
            x3_fontPrintOutlined(synopsisTable->strings[SYNOPSIS_STRING_TEXT_PREFIX], label);
            x3_fontPrintLabelValue(synopsisTable->strings[SYNOPSIS_STRING_LINE_PREFIX], text + 1);
        }
        x3_xglSleep();
    }
}

/* Crossfades the out and in synopsis text blocks over the panel, four alpha steps per frame, until CIRCLE or
 * CROSS is pressed (returns 0). SOFT_RESET sets the bit-26 flag and returns 1. Returns 0 at once while no
 * synopsis image is loaded. */
int x3_GameSynopsisCrossfadeWait(void) {
    char labelBuffer[256];
    int alpha;

    alpha = 0;
    if (synopsisCrossfadeState.imageAddress == 0) {
        return 0;
    }
    synopsisCrossfadeState.imageAddress = 0;
    x3_seVoiceStartDefault(4);
    for (;;) {
        x3_GameSynopsisDrawPanel(&synopsisCrossfadeState.panel, 512 - synopsisCrossfadeState.panel.width,
                              448 - synopsisCrossfadeState.panel.height, 128);
        alpha += 4;
        if (alpha > 128) {
            alpha = 128;
        }
        sprintf(labelBuffer, "$alpha0,1,0,1,0,%d;", 128 - alpha);
        x3_fontPrintLabelValue(labelBuffer, (char *)synopsisCrossfadeState.outTextAddress);
        sprintf(labelBuffer, "$alpha0,1,0,1,0,%d;", alpha);
        x3_fontPrintLabelValue(labelBuffer, (char *)synopsisCrossfadeState.inTextAddress);
        if ((x3_PadData[0].heldAndPressed & PAD_SOFT_RESET) == PAD_SOFT_RESET) {
            x3_gameAbortRequest();
            return 1;
        }
        if ((x3_PadData[0].pressed & (PAD_CIRCLE | PAD_CROSS)) == 0) {
            x3_xglSleep();
        } else {
            break;
        }
    }
    x3_seVoiceStartDefault(2);
    x3_GameSynopsisDrawPanel(&synopsisCrossfadeState.panel, 512 - synopsisCrossfadeState.panel.width,
                          448 - synopsisCrossfadeState.panel.height, 128);
    x3_xglSleep();
    x3_GameSynopsisDrawPanel(&synopsisCrossfadeState.panel, 512 - synopsisCrossfadeState.panel.width,
                          448 - synopsisCrossfadeState.panel.height, 128);
    x3_xglSleep();
    return 0;
}

/*
 * Synopsis text viewer: draws the synopsis panel and the selected text/label pair of the table at
 * suppliedTable (or of a freshly allocated table when it is NULL) until PAD_SOFT_RESET, CIRCLE or CROSS
 * is pressed. kept: fontPrintOutlined and fontPrintLabelValue are called through their file-scope
 * declarations; a block-scope redeclaration changes the code.
 */
void x3_synopsisViewer(void *suppliedTable) {
    SynopsisTable *synopsisTable;
    char **strings;
    char *text;
    char *label;
    int row;

    x3_xglRenderClearDepth();
    if (suppliedTable != 0) {
        synopsisTable = (SynopsisTable *)suppliedTable;
    } else {
        synopsisTable = (SynopsisTable *)x3_poolBlockAlloc(INTERMISSION_FILE_OFFSET);
        x3_seVoiceStartDefault(4);
    }
    row = x3_synopsisLoad((int)synopsisTable);
    strings = synopsisTable->strings;
    /* The row's pair is read through the string array (words 6 + row * 2 and the next one); the lines[row] spelling
     * that synopsisShow uses changes this function's code. */
    while (1) {
        text = strings[6 + row * 2];
        label = strings[7 + row * 2];
        x3_DrawImage((u8 *)synopsisCrossfadeState.imageAddress);
        if (suppliedTable != 0) {
            x3_fontPrintLabelValue(strings[CAPTION_MODE_MONO], 0);
        } else {
            x3_fontPrintLabelValue(strings[SYNOPSIS_STRING_TITLE], 0);
        }
        if (*text != '-') {
            x3_fontPrintOutlined(strings[SYNOPSIS_STRING_TEXT_PREFIX], strings[SYNOPSIS_STRING_TEXT_HEADING]);
            x3_fontPrintLabelValue(strings[SYNOPSIS_STRING_LINE_PREFIX], text);
            if (*label != '-') {
                x3_fontPrintOutlined(strings[SYNOPSIS_STRING_LABEL_PREFIX], strings[SYNOPSIS_STRING_LABEL_HEADING]);
                x3_fontPrintLabelValue(strings[SYNOPSIS_STRING_LINE_PREFIX], label);
            }
        } else {
            x3_fontPrintOutlined(strings[SYNOPSIS_STRING_TEXT_PREFIX], label);
            x3_fontPrintLabelValue(strings[SYNOPSIS_STRING_LINE_PREFIX], text + 1);
        }
        if ((x3_PadData[0].heldAndPressed & PAD_SOFT_RESET) == PAD_SOFT_RESET) {
            x3_gameAbortRequest();
            break;
        }
        if ((x3_PadData[0].pressed & (PAD_CIRCLE | PAD_CROSS)) != 0) {
            x3_seVoiceStartDefault(2);
            break;
        }
        x3_xglSleep();
    }
    x3_xglSleep();
    synopsisCrossfadeState.imageAddress = 0;
    if (suppliedTable == 0) {
        x3_poolBlockFree(synopsisTable);
    }
}

u8 x3_pauseBackdropPacket[128] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00, 0x51, 0x01, 0x80, 0x00,
    0x00, 0x00, 0x40, 0x23, 0x60, 0xEE, 0x1E, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x01, 0x00, 0x00,
    0xFF, 0x01, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x10, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x47,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x44, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x42, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00,
    0x00, 0xF8, 0x6F, 0x00, 0x00, 0xF7, 0x71, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x8F,
    0x00, 0x00, 0xF7, 0x8D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00};

u32 x3_gCaptionImageGifTemplate[44] = {
    0x00000000, 0x00000000, 0x00000000, 0x5100000A, 0x00008001, 0x90AB4000, 0x3531E6EE, 0x00000005, 0x00000000,
    0x00000000, 0x0000003F, 0x00000000, 0x0003000D, 0x00000000, 0x00000047, 0x00000000, 0x64021800, 0x00000006,
    0x00000006, 0x00000000, 0x00000044, 0x00000080, 0x00000042, 0x00000000, 0x00000080, 0x00000080, 0x00000080,
    0x00000080, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00006FF8, 0x000071F7, 0x00100000, 0x00000000,
    0x00002000, 0x00000500, 0x00000000, 0x00000000, 0x00008FF8, 0x00008DF7, 0x00100000, 0x00000000};

u8 x3_gCaptionImageVifHeader[112] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x51, 0x04, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x10, 0x0E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x18,
    0x08, 0x00, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x51,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x50, 0x00, 0x00, 0x00, 0x52, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x28, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

u8 x3_gMovieShortFrameFillPacket[192] = {
    0x0B, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0B, 0x00, 0x00, 0x51, 0x01, 0x80,
    0x00, 0x00, 0x00, 0x40, 0x03, 0xA0, 0x1E, 0x55, 0x1E, 0x55, 0x55, 0x00, 0x00, 0x00, 0x01, 0x20, 0x03, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x47, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x6F, 0x00, 0x00, 0x67, 0x75, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x8F, 0x00, 0x00, 0x67, 0x89, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x47, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0xF8, 0x6F, 0x00, 0x00, 0xF7, 0x71, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xF8, 0x8F, 0x00, 0x00, 0x67, 0x75, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x6F,
    0x00, 0x00, 0x67, 0x89, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x8F, 0x00, 0x00,
    0xF7, 0x8D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

u8 x3_gMovieClearTransferPacket[112] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x51, 0x04, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x10, 0x0E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x08, 0x00, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x51,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x52, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

u8 x3_gMovieClearSetupPacket[48] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                 0x02, 0x00, 0x00, 0x51, 0x01, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
                                 0x0E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                 0x00, 0x00, 0x00, 0x00, 0x3F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

u8 x3_gMovieStartDmaPacket[96] = {0x05, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00,
                               0x00, 0x51, 0x01, 0x80, 0x00, 0x00, 0x00, 0x40, 0x03, 0x40, 0x1E, 0x55, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x47, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x6F, 0x00, 0x00, 0xF7, 0x71,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x8F, 0x00, 0x00,
                               0xF7, 0x8D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

GifQword x3_gMovieCopyPageSetupPacket[5] = {{0x00000000, 0x00000000, 0x00000000, 0x50000004},
                                         {0x00008003, 0x10000000, 0x0000000E, 0x00000000},
                                         {0x00031001, 0x00000000, 0x00000047, 0x00000000},
                                         {0x00000000, 0x00000000, 0x00000006, 0x00000000},
                                         {0x00000060, 0x00000000, 0x00000014, 0x00000000}};

GifQword x3_gMovieCopyPageSpritePacket[8] = {
    {0x00000000, 0x00000000, 0x00000000, 0x50000007}, {0x00008001, 0x608B4000, 0x005353EE, 0x00000000},
    {0x00000000, 0x00000000, 0x0000003F, 0x00000000}, {0x00000000, 0x00000000, 0x0000004C, 0x00000000},
    {0x00000000, 0x00000000, 0x00000000, 0x00000000}, {0x00006FF8, 0x000071F7, 0x00000000, 0x00000000},
    {0x00002000, 0x00001C00, 0x00000000, 0x00000000}, {0x00008FF8, 0x00008DF7, 0x00000000, 0x00000000}};

GifQword x3_gMovieCopyPageRestorePacket[4] = {{0x00000000, 0x00000000, 0x00000000, 0x50000003},
                                           {0x00008002, 0x10000000, 0x0000000E, 0x00000000},
                                           {0x00000000, 0x00000000, 0x0000003F, 0x00000000},
                                           {0x00000000, 0x00000000, 0x0000004C, 0x00000000}};

ImageBitbltPacket x3_movieImageBitbltPacket = {{0x0, 0x5100000500000000ULL, 0x1000000000000004ULL, 0xEULL, 0x0, 0x50ULL,
                                             0x0, 0x51ULL, 0x000001C000000200ULL, 0x52ULL, 0x0, 0x53ULL}};

ImageSyncPacket x3_movieImageSyncPacket = {{0x0, 0x5100000100000000ULL, 0x0800000000007000ULL, 0x0}};

ImageFlushPacket x3_movieImageFlushPacket = {{0x0, 0x5100000200000000ULL, 0x1000000000008001ULL, 0xEULL, 0x0, 0x3FULL}};

GameSynopsisPanelHeader x3_gameSynopsisPanelHeaderPacket = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x51,
     0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
     0x00, 0x00, 0x00, 0x00, 0x00, 0x38, 0x08, 0x00, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
     0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x51, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    0x0,
    {0x52, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
     0x00, 0x00, 0x00, 0x00, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    28672,
    {0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}};

GameSynopsisPanelRect x3_gameSynopsisPanelRectPacket = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0A, 0x00, 0x00, 0x51, 0x01, 0x80,
     0x00, 0x00, 0x00, 0x40, 0xAB, 0x90, 0xEE, 0xEE, 0x31, 0x35, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
     0x00, 0x00, 0x00, 0x00, 0x3F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00,
     0x00, 0x00, 0x47, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x38, 0x02, 0x64, 0x06, 0x00, 0x00, 0x00,
     0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x44, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x42, 0x00,
     0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00},
    128,
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    28664,
    29175,
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    8192,
    3584,
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    36856,
    36343,
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}};

BackdropPacket x3_movieBackdropPacket = {{0x0,
                                       0x5000000900000000ULL,
                                       0x80AB400000008001ULL,
                                       0x53531E6EULL,
                                       0x30000ULL,
                                       0x47ULL,
                                       0x0,
                                       0x6ULL,
                                       0x0,
                                       0x42ULL,
                                       0x0000008000000080ULL,
                                       0x0000008000000080ULL,
                                       0x0,
                                       0x0,
                                       0x000071F800006FF8ULL,
                                       0x0,
                                       0x00001C0000002000ULL,
                                       0x0,
                                       0x00008DF800008FF8ULL,
                                       0x0}};

/* The disc change texture path; movieCdReadBuffer is its "xx\\..." part (+4), where the language code goes. */
u8 x3_gDiscChangeTxdPath[] = "mnu\\xx\\discchg.txd";

/* The game over picture path; gGameOverPictureLangPath is its "xx\\..." part (+4). */
u8 x3_gGameOverPicturePath[] = "mnu\\xx\\gameov1.jpg";

u64 x3_gGameOverFadePacket[12] = {0x0,
                               0x5000000500000000ULL,
                               0x4023400000008001ULL,
                               0x551EULL,
                               0x0,
                               0x42ULL,
                               0x0000008000000080ULL,
                               0x0000008000000080ULL,
                               0x000071F800006FF8ULL,
                               0x0,
                               0x00008DF800008FF8ULL,
                               0x0};

u8 x3_gIntermissionPicturePath[16] = "mnu\\intm\\00.jpg\000";

u8 x3_gDiscChangeSoundIndexTable[8] = {0x01, 0x02, 0x43, 0x53, 0x46, 0x56, 0x07, 0x07};

u8 x3_gSynopsisPicturePath[] = "mnu\\syno\\000.jpg";

/* The synopsis text path; gSynopsisTextLangPath is its "xx\\..." part (+4). */
u8 x3_gSynopsisTextPath[32] = "mnu\\xx\\synopsis.txd";

char *x3_gCaptionAlphaTagPtr = (char *)(x3_gCaptionAlphaTagTemplate + 0x18);
u8 *x3_gameMovieSuffix = (u8 *)(x3_gMovieErrorMessage + 0x58);
/* An empty pointer slot after the suffix; nothing reads it. */
char *x3_gameMovieSpareSuffixPtr = 0;
char *x3_gSynopsisOverlayPathPtr = (char *)x3_gSynopsisOverlayPath;

/* .bss/.sbss, autobss: the uninitialized data of this file, in address order. */
static CaptionTextPointer captionTextBegin;
static CaptionTextPointer captionTextCursor;
static CaptionPlayState captionPlayMode;
static GameSynopsisWaitState synopsisCrossfadeState;
