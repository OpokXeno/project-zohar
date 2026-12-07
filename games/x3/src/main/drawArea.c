#include "common.h"
#include "main/filter.h"

typedef int s32;

typedef unsigned char u8;
typedef unsigned long long u64;

/* The draw environment record that drawEnvGetRecord returns (DrawEnvRecord of filter.c), as the window and extended
   setters write it: source and target page (+0x00, +0x04), colour words (+0x08..+0x10), the blend FIX and blend mode
   (+0x14, +0x18), the corners of the source rectangle (+0x1C..+0x28), the corners of the target rectangle
   (+0x2C..+0x38) and the source and target width and format (+0x3C..+0x48). */
typedef struct DrawArea {
    s32 sourcePage;
    s32 targetPage;
    s32 colourWord0;
    s32 colourWord1;
    s32 colourWord2;
    s32 blendFix;
    s32 blendMode;
    s32 sourceLeft;
    s32 sourceTop;
    s32 sourceRight;
    s32 sourceBottom;
    s32 destinationLeft;
    s32 destinationTop;
    s32 destinationRight;
    s32 destinationBottom;
    s32 sourceWidth;
    s32 targetWidth;
    s32 sourceFormat;
    s32 targetFormat;
    u8 unmodeled_4C[0x1C];
    u64 drawFlags;
} DrawArea;


/* Sets the blend FIX and blend mode and the source and target rectangles of the draw environment record. */
void x3_drawAreaSetWindow(s32 blendFix, s32 blendMode, s32 sourceLeft, s32 sourceTop, s32 sourceRight, s32 sourceBottom,
                       s32 destinationLeft, s32 destinationTop, s32 destinationRight, s32 destinationBottom) {
    DrawArea *drawArea;

    drawArea = (DrawArea *)x3_drawEnvGetRecord();
    drawArea->blendFix = blendFix;
    drawArea->blendMode = blendMode;
    drawArea->sourceLeft = sourceLeft;
    drawArea->sourceTop = sourceTop;
    drawArea->sourceRight = sourceRight;
    drawArea->sourceBottom = sourceBottom;
    drawArea->destinationLeft = destinationLeft;
    drawArea->destinationTop = destinationTop;
    drawArea->destinationRight = destinationRight;
    drawArea->destinationBottom = destinationBottom;
}

/* drawAreaSetWindow plus the source and target page, width and format (+0x00, +0x04, +0x3C, +0x40, +0x44, +0x48). */
void x3_drawAreaSetExtended(s32 sourcePage, s32 sourceWidth, s32 sourceFormat, s32 targetPage, s32 targetWidth,
                         s32 targetFormat, s32 blendFix, s32 blendMode, s32 sourceLeft, s32 sourceTop, s32 sourceRight,
                         s32 sourceBottom, s32 destinationLeft, s32 destinationTop, s32 destinationRight,
                         s32 destinationBottom) {
    DrawArea *drawArea;

    drawArea = (DrawArea *)x3_drawEnvGetRecord();
    drawArea->sourcePage = sourcePage;
    drawArea->sourceWidth = sourceWidth;
    drawArea->sourceFormat = sourceFormat;
    drawArea->targetPage = targetPage;
    drawArea->targetWidth = targetWidth;
    drawArea->targetFormat = targetFormat;
    drawArea->blendFix = blendFix;
    drawArea->blendMode = blendMode;
    drawArea->sourceLeft = sourceLeft;
    drawArea->sourceTop = sourceTop;
    drawArea->sourceRight = sourceRight;
    drawArea->sourceBottom = sourceBottom;
    drawArea->destinationLeft = destinationLeft;
    drawArea->destinationTop = destinationTop;
    drawArea->destinationRight = destinationRight;
    drawArea->destinationBottom = destinationBottom;
}

/* drawAreaSetExtended's words plus the colour words +0x08, +0x0C and +0x10 and the flag bit 48 (DRAW_FLAG_COLOR) of the
   64-bit flags word (set here). */
void x3_drawAreaSetExtendedWide(s32 sourcePage, s32 sourceWidth, s32 sourceFormat, s32 targetPage, s32 targetWidth,
                             s32 targetFormat, s32 colourWord0, s32 colourWord1, s32 colourWord2, s32 blendFix,
                             s32 blendMode, s32 sourceLeft, s32 sourceTop, s32 sourceRight, s32 sourceBottom,
                             s32 destinationLeft, s32 destinationTop, s32 destinationRight, s32 destinationBottom) {
    DrawArea *drawArea;

    drawArea = (DrawArea *)x3_drawEnvGetRecord();
    drawArea->sourcePage = sourcePage;
    drawArea->sourceWidth = sourceWidth;
    drawArea->sourceFormat = sourceFormat;
    drawArea->targetPage = targetPage;
    drawArea->targetWidth = targetWidth;
    drawArea->targetFormat = targetFormat;
    drawArea->colourWord0 = colourWord0;
    drawArea->colourWord1 = colourWord1;
    drawArea->colourWord2 = colourWord2;
    drawArea->blendFix = blendFix;
    drawArea->blendMode = blendMode;
    drawArea->sourceLeft = sourceLeft;
    drawArea->sourceTop = sourceTop;
    drawArea->sourceRight = sourceRight;
    drawArea->sourceBottom = sourceBottom;
    drawArea->destinationLeft = destinationLeft;
    drawArea->destinationTop = destinationTop;
    drawArea->destinationRight = destinationRight;
    drawArea->destinationBottom = destinationBottom;
    drawArea->drawFlags |= 0x0001000000000000ULL;
}
