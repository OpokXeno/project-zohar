#include "common.h"

#include "main/xgl_pad.h"
#include "main/xgl_cd.h"
#include "x3_memory.h"
#include "main/poolBlock.h"
#include "x3_text.h"

/* The movie viewer of the developer menu: the list of mov/sfd.lst and the player of the chosen movie.
 *
 * Port: the original kept the line table in the fixed window at 0x980000 and formatted its texts in the scratchpad.
 * Here they are the places of x3_memory.h that stand for them. */

/* The work area of the formatted texts (the start of the scratchpad). */
#define MOVIE_LIST_SCRATCH ((char *)x3_memScratchpadAt(0))
/* The line table: 256 pointers, then rows of 128 bytes. */
#define MOVIE_LIST_TABLE_BYTES 0x100000
#define MOVIE_LIST_LINES 256
extern struct TextLine {
    char *text;
} *x3_movieListLines;

extern int x3_xglCdGetFileSize(const char *name);

const char x3_movieListPageFormat[16] = "%2d / %2d";
const char x3_movieListTextColourGrey[56] = "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col707070;";
const char x3_movieListTextColourGreen[56] = "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;$col60c000;";
/* JP: □：ＤｏｌｂｙＤｉｇｉｔａｌ .%s
 * EN: □: Dolby Digital .%s
 * The □ names the SQUARE button that toggles the setting; the .%s is ASCII ON or OFF. */
const char x3_gMovieDolbyStatusFormat[40] = "\xa2"
                                         "\xa2"
                                         "\xa1"
                                         "\xa7"
                                         "\xa3"
                                         "\xc4"
                                         "\xa3"
                                         "\xef"
                                         "\xa3"
                                         "\xec"
                                         "\xa3"
                                         "\xe2"
                                         "\xa3"
                                         "\xf9"
                                         "\xa3"
                                         "\xc4"
                                         "\xa3"
                                         "\xe9"
                                         "\xa3"
                                         "\xe7"
                                         "\xa3"
                                         "\xe9"
                                         "\xa3"
                                         "\xf4"
                                         "\xa3"
                                         "\xe1"
                                         "\xa3"
                                         "\xec"
                                         " .%s";
/* JP: ＬＲ：ＶＯＬ .%d
 * EN: LR: VOL .%d */
const char x3_gMovieVolumeFormat[24] = "\xa3"
                                    "\xcc"
                                    "\xa3"
                                    "\xd2"
                                    "\xa1"
                                    "\xa7"
                                    "\xa3"
                                    "\xd6"
                                    "\xa3"
                                    "\xcf"
                                    "\xa3"
                                    "\xcc"
                                    " .%d";

/* Loads the movie list file `name` into `fileBuffer` and splits it into text lines. The table at 0x00980000
 * holds one TextLine pointer per slot (256 slots); the text of slot n lives in 128-byte rows after the pointers
 * (from 0x00980400 in the original, whose pointers took 4 bytes).
 * CR LF ends a line, a bare LF is dropped, a '.' ends the visible text of its line. Returns the line count,
 * or -1 when the read fails. */
int x3_movieListLoadLines(char *fileBuffer, const char *name) {
    int fileSize;
    int lineCount;
    int column;
    int lineIndex;
    char *lineText;
    int i;

    fileSize = x3_xglCdGetFileSize(name);
    memset(fileBuffer, 0, fileSize);
    if (x3_xglCdReadFile(name, fileBuffer, 0, 0) <= 0) {
        return -1;
    }
    memset(x3_memWindowAt(X3_WIN_MOVIE_LIST), 0, MOVIE_LIST_TABLE_BYTES);
    x3_movieListLines = (struct TextLine *)x3_memWindowAt(X3_WIN_MOVIE_LIST);
    lineText = (char *)&x3_movieListLines[MOVIE_LIST_LINES];
    for (i = 0; i < MOVIE_LIST_LINES; i++) {
        x3_movieListLines[i].text = lineText;
        lineText += 128;
    }
    lineCount = 0;
    column = 0;
    lineIndex = 0;
    for (i = 0; i < fileSize; i++) {
        if (fileBuffer[i] == '\r' && fileBuffer[i + 1] == '\n') {
            x3_movieListLines[lineIndex].text[column] = 0;
            lineIndex++;
            lineCount++;
            column = 0;
        } else if (fileBuffer[i] != '\n') {
            x3_movieListLines[lineIndex].text[column] = fileBuffer[i];
            if (x3_movieListLines[lineIndex].text[column] == '.') {
                x3_movieListLines[lineIndex].text[column] = 0;
            }
            column++;
        }
    }
    x3_movieListLines[lineIndex].text[column] = 0;
    return lineCount;
}

#include "main/mcSaveImage.h"
#include "main/game_movie.h"
extern int x3_movieListCount;
extern int x3_movieListCursor;
extern int x3_movieVolume;
extern PadRecord x3_PadData;
extern char x3_movieDolbyOnText[];
extern char x3_movieDolbyOffText[];
void x3_xglFontPrint(int x, int y, int color, const char *text);
void x3_xglFontPrintDirect(const char *text);

/* Movie list menu, one frame: the pad moves the cursor line (movieListCursor) and pages through the list,
 * the pressed bit 0x80 (SQUARE) toggles gSaveImage[41] (the Dolby Digital ON/OFF flag), the repeated bits 0x4 and 0x8
 * move the volume (movieVolume, clamped to 0..127), then the page, the cursor line and the two value rows are drawn. */
void x3_movieListMenuFrame(void) {
    int pageIndex;
    int pageFirst;
    int pageEnd;
    int i;
    int volumeCopy;
    int nextLineIndex;
    int previousPageFirst;
    int nextPageFirst;
    int volume;
    int repeatedButtons;

    pageIndex = x3_movieListCursor / 15;
    pageFirst = pageIndex * 15;
    pageEnd = pageFirst + 15;

    if (x3_PadData.directionRepeated & 0x1000) {
        if (x3_movieListCursor - 1 < pageFirst) {
            x3_movieListCursor = pageFirst + 14;
        } else {
            x3_movieListCursor = x3_movieListCursor - 1;
        }
        if (x3_movieListCursor >= x3_movieListCount) {
            x3_movieListCursor = x3_movieListCount - 1;
        }
    }
    if (x3_PadData.directionRepeated & 0x4000) {
        nextLineIndex = x3_movieListCursor + 1;
        if (nextLineIndex >= pageEnd) {
            nextLineIndex = pageFirst;
        }
        if (nextLineIndex >= x3_movieListCount) {
            nextLineIndex = pageFirst;
        }
        x3_movieListCursor = nextLineIndex;
    }
    if (x3_PadData.directionRepeated & 0x8000) {
        previousPageFirst = x3_movieListCursor - x3_movieListCursor % 15 - 15;
        if (previousPageFirst < 0) {
            x3_movieListCursor = x3_movieListCount - 1;
        } else {
            x3_movieListCursor = previousPageFirst;
        }
    }
    if (x3_PadData.directionRepeated & 0x2000) {
        nextPageFirst = x3_movieListCursor - x3_movieListCursor % 15 + 15;
        if (nextPageFirst >= x3_movieListCount) {
            nextPageFirst = 0;
        }
        x3_movieListCursor = nextPageFirst;
    }

    sprintf(MOVIE_LIST_SCRATCH, x3_movieListPageFormat, pageIndex + 1, (x3_movieListCount - 1) / 15 + 1);
    x3_xglFontPrint(10, 5, 0xFFFFFF, x3_movieListTextColourGrey);
    x3_xglFontPrintDirect(MOVIE_LIST_SCRATCH);

    for (i = pageFirst; i < pageEnd && i < x3_movieListCount; i++) {
        if (i == x3_movieListCursor) {
            x3_xglFontPrint(10, (i - pageIndex * 15) * 20 + 30, 0xFFFFFF, x3_movieListTextColourGreen);
        } else {
            x3_xglFontPrint(10, (i - pageIndex * 15) * 20 + 30, 0xFFFFFF, x3_movieListTextColourGrey);
        }
        x3_xglFontPrintDirect(x3_movieListLines[i].text);
    }

    if (x3_PadData.pressed & 0x80) {
        x3_gSaveDolbyByte ^= 1;
    }
    repeatedButtons = x3_PadData.repeated;
    if (repeatedButtons & 0xC) {
        if (repeatedButtons & 0x4) {
            volume = x3_movieVolume;
            volume--;
        } else {
            volume = x3_movieVolume;
        }
        if (repeatedButtons & 0x8) {
            volumeCopy = volume + 1;
            volume = volumeCopy;
        }
        if (volume < 0) {
            volume = 0;
        }
        volumeCopy = volume;
        if (volumeCopy >= 128) {
            volume = 127;
            x3_movieVolume = volume;
        } else {
            x3_movieVolume = volumeCopy;
        }
    }

    sprintf(MOVIE_LIST_SCRATCH, x3_gMovieDolbyStatusFormat, x3_gSaveDolbyByte ? x3_movieDolbyOnText : x3_movieDolbyOffText);
    x3_xglFontPrint(10, 360, 0xFFFFFF, x3_movieListTextColourGreen);
    x3_xglFontPrintDirect(MOVIE_LIST_SCRATCH);
    sprintf(MOVIE_LIST_SCRATCH, x3_gMovieVolumeFormat, x3_movieVolume);
    x3_xglFontPrint(300, 360, 0xFFFFFF, x3_movieListTextColourGreen);
    x3_xglFontPrintDirect(MOVIE_LIST_SCRATCH);
}

typedef int s32;

extern s32 x3_movieListCount;
extern s32 x3_movieListCursor;
#include "main/mcSaveImage.h" /* the option bytes are bytes of the save image */
extern PadRecord x3_PadData;
unsigned int x3_soundWorkBufferSize(unsigned int entryCount);
void x3_movieListMenuFrame(void);
void *x3_soundWorkSource(s32 soundSlotNumber, void *workBuffer, s32 workBufferSize);
void x3_xglSleep(void);
void x3_xglRenderClearFrame(void);
void x3_xglRenderLockClear(void);

/* Movie list screen: loads mov/sfd.lst into a buffer from poolBlockAlloc and shows it through movieListMenuFrame until
 * the held-and-pressed combination 0x08000100 is seen. The pressed bit 0x20 (CIRCLE) passes the selected line's text to
 * moviePlayWithCaptions. */
void x3_movieListScreen(void) {
    char *listText;
    s32 lineCount;
    s32 soundSlot;
    PadRecord pad;

    x3_xglSleep();
    /* The size is the original's, which runs past the end of memory: poolInit keeps the pool in upper memory. */
    x3_poolInit(x3_memUpperAt(X3_UPPER_POOL), 0xFEE50000);
    x3_poolBlockLargestFree();
    listText = x3_poolBlockAlloc(x3_poolBlockLargestFree());
    lineCount = x3_movieListLoadLines(listText, "mov/sfd.lst");
    x3_movieListCount = lineCount;
    if (lineCount > 0) {
        x3_poolBlockFree(listText);
        soundSlot = x3_soundWorkBufferSize(8);
        x3_soundWorkSource(0, x3_poolBlockAlloc(soundSlot), soundSlot);
        x3_gSubtitlesOption[0] = 1;
        if ((x3_PadData.heldAndPressed & 0x08000100) != 0x08000100) {
            do {
                if (x3_PadData.pressed & 0x20) {
                    x3_moviePlayWithCaptions(x3_movieListLines[x3_movieListCursor].text);
                }
                x3_movieListMenuFrame();
                x3_xglSleep();
            } while ((x3_PadData.heldAndPressed & 0x08000100) != 0x08000100);
        }
        x3_xglRenderClearFrame();
        x3_xglRenderLockClear();
    }
}

struct TextLine *x3_movieListLines = 0;
s32 x3_movieListCount = 0;
s32 x3_movieListCursor = 0;
s32 x3_movieVolume = 127;
char x3_movieDolbyOnText[3] = X3_TEXT_ARRAY(X3_TEXT_MAIN_MOVIE_DOLBY_ON_TEXT);
char x3_movieDolbyOffText[4] = X3_TEXT_ARRAY(X3_TEXT_MAIN_MOVIE_DOLBY_OFF_TEXT);

/* TEXT: cells of the tables of this file that x3_text_mount fills. */
static const X3TextCell x3_text_cells[] = {
    X3_TEXT_ARRAY_CELL(x3_movieDolbyOnText, X3_TEXT_MAIN_MOVIE_DOLBY_ON_TEXT),
    X3_TEXT_ARRAY_CELL(x3_movieDolbyOffText, X3_TEXT_MAIN_MOVIE_DOLBY_OFF_TEXT),
};
X3_TEXT_CELLS(x3_text_cells)
