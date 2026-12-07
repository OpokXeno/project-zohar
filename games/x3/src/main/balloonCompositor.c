#include "common.h"
#include "main/textStep.h"
#include "main/xgl_font.h"
#include "shared.h"
#include "x3_balloon.h"

/* Port: the balloons were composed from GIF quads into a work page of picture memory and pasted with alpha. The shape
 * functions below keep the original's order of operations on the balloon's text step. The drawing goes through the work
 * page of x3_balloon.h: balloonBatchAppendHeader opens it and draws the frame into it, the text of the balloon is drawn
 * into it by the font, and balloonBatchFlushIfPending closes it and pastes it. */

char x3_gCameraOffsetNativeName[4] = "Rat";

unsigned char x3_gInvNativeOwnerText[4] = "inv";

/* Nonzero while a balloon sits in the work page and has not been pasted. */
static s32 sBalloonBatchPending;

/* The balloon's frame, drawn into the work page by the window frame code (windowFrame.c): rect is (0, 0, width, height)
 * in the work page, tailPoint the tail's aim in the work page (null without a tail), colourBits the step's first colour
 * word. */
void x3_balloonFrameDraw(const f32 *rect, const f32 *tailPoint, u32 colourBits);
/* The part of the tail that lies outside the balloon, drawn on the picture after the paste (windowFrame.c). */
void x3_balloonTailPasteDraw(void);

/* The viewport of a window and the size of its source, set for the conversion between screen and work page points
 * (cameraWave.c). */
void x3_scratchWindowMapSet(const Vector4 *viewportRect, const f32 *sourceExtent);
void x3_scratchWindowScreenToLocal(f32 *localPoint, const f32 *screenPoint);

/* The values a balloon is drawn and pasted from, the original's header block of 0x50 bytes. The rects are in the
 * original's vertex units (sixteenths with the drawing origin added), the work rect is in work page units. */
typedef struct BalloonHeader {
    u8 hasTail;    /* +0x00 */
    u8 pasteAlpha; /* +0x01 */
    u8 unmodeled_02[0xE];
    f32 workRect[4];  /* +0x10: (0, 0, width, height) of the balloon in the work page, also the part that is pasted */
    f32 tailLocal[2]; /* +0x20: the tail's aim in the work page */
    u8 unmodeled_28[8];
    f32 rectOut[4];   /* +0x30: where the balloon is pasted, left, top, right, bottom */
    f32 tailPoint[2]; /* +0x40: the tail's aim on the picture */
    s8 marginX;       /* +0x48 */
    s8 marginY;       /* +0x49 */
    u8 unmodeled_4A[2];
    TextStep *loadedFrom;
} BalloonHeader;

static BalloonHeader sHeader;

/* Clears the pending flag of the balloon batch, and closes the work page if it is still open. */
void x3_balloonBatchPendingClear(void) {
    x3_balloonWorkEnd();
    sBalloonBatchPending = 0;
}

void x3_balloonDrawToWorkPage(TextStep *step);
void x3_balloonPaste(void);

/* Starts the draw of a balloon: pastes the balloon that is pending, then opens the work page and draws the frame of
 * this balloon into it (balloonDrawToWorkPage). The batch is marked pending. This is the call that the text step
 * queues. */
void x3_balloonBatchAppendHeader(void *textStep) {
    if (sBalloonBatchPending) {
        x3_balloonPaste();
    }
    x3_balloonDrawToWorkPage(textStep);
    sBalloonBatchPending = 1;
}

/* Prints the balloon text in white at the header position (marginX, marginY), into the work page. With a highlight, the
 * text line is raised 25 and the highlight is printed on the header line. */
void x3_balloonPrintText(const char *text, const char *highlight) {
    f32 lineY = sHeader.marginY;
    int anchor;

    if (highlight != 0) {
        lineY += 25.0f;
    }
    anchor = x3_balloonTextBegin();
    x3_xglFontPrint(sHeader.marginX, (s32)lineY, 0xFFFFFF, text);
    if (highlight != 0) {
        lineY -= 25.0f;
        x3_xglFontPrint(sHeader.marginX, (s32)lineY, 0xFFFFFF, highlight);
    }
    x3_balloonTextEnd(anchor);
}

/* Ends a pending balloon: closes the work page and pastes it. Clears the pending flag afterwards. */
void x3_balloonBatchFlushIfPending(void) {
    if (sBalloonBatchPending != 0) {
        x3_balloonPaste();
        sBalloonBatchPending = 0;
    }
}

void x3_balloonPasteFlash(const f32 *uv, const f32 *rect, f32 grow, u32 alpha, u32 red, u32 green, u32 blue);
f32 x3_cameraCurveSmoothStep(s32 value);

/* One fog channel: the byte already shifted left by 8, eased and mapped to 64..255. */
static inline u32 balloonFogChannel(s32 channelShifted) {
    return zgs_console_to_uint(x3_cameraCurveSmoothStep(channelShifted) * 192.0f) + 64;
}

/* Pastes the balloon of the header: closes the work page, draws the work page's part at rectOut with the paste alpha,
 * then the part of the tail that lies outside the balloon, and the flash when the step has status bit 0x200. The flash
 * colour is the three channels of the step's first colour word, its alpha and its growth come from the flash frames (1
 * - frameCount / 12). */
void x3_balloonPaste(void) {
    f32 fade;
    u32 alpha;
    u32 colour;
    u32 red;
    u32 green;
    u32 blue;
    TextStep *step;

    x3_balloonWorkEnd();
    x3_balloonPasteSprite(sHeader.workRect, sHeader.rectOut, sHeader.pasteAlpha);
    x3_balloonTailPasteDraw();
    step = sHeader.loadedFrom;
    if (step != 0 && (step->statusBits & 0x200)) {
        fade = 1.0f - step->frameCount / 12.0f;
        alpha = zgs_console_to_uint(fade * 96.0f * step->visibility);
        fade = 1.0f - fade * fade;
        fade = fade * 240.0f;
        colour = (u32)step->colourText;
        green = colour & 0xff00;
        blue = (colour >> 8) & 0xff00;
        red = balloonFogChannel((colour & 0xff) << 8);
        green = balloonFogChannel(green);
        blue = balloonFogChannel(blue);
        if (red >= 256) {
            red = 255;
        }
        if (green >= 256) {
            green = 255;
        }
        if (blue >= 256) {
            blue = 255;
        }
        x3_balloonPasteFlash(sHeader.workRect, sHeader.rectOut, fade, alpha, red, green, blue);
    }
}

s32 x3_xglProjectPointToGsScreen(f32 *outX, f32 *outY, const Vector4 *vertex);
void x3_xglStudioSetActiveCameraMatrices(void);
void x3_balloonLoadRecord(TextStep *step);

/* Converts an integer screen x to the original's vertex units: x * 16 + 0x7000. */
static inline s32 vertexUnitX(s32 x) {
    x <<= 4;
    x += 0x7000;
    return x;
}

/* Converts an integer screen y to the original's vertex units: y * 16 + 0x7200. */
static inline s32 vertexUnitY(s32 y) {
    y <<= 4;
    y += 0x7200;
    return y;
}

/* The phase byte of the step's colour word as a float, the factor of the paste alpha. */
static inline f32 phaseAmountOf(const TextStep *step) {
    return (f32)((u32)step->colourText >> 24);
}

/* Fills the header from a balloon step: textFlags bit 0x20 sets hasTail and the tail point (projected from the step's
 * position, or from its position x and y through vertexUnit when textFlags bit 0x400 is set). Status bits 2 and 4
 * select either the plain rect copy or the rect lerp about the centre by progress. The paste alpha is written in both
 * cases, then the step is loaded through balloonLoadRecord. */
void x3_balloonShapeGrow(TextStep *step, f32 progress) {
    f32 centre[2];
    f32 pasteScale;

    memset(&sHeader, 0, sizeof(sHeader));
    if (step->textFlags & 0x20) {
        sHeader.hasTail = 1;
        if (step->textFlags & 0x400) {
            sHeader.tailPoint[0] = (f32)vertexUnitX((s32)step->position.x);
            sHeader.tailPoint[1] = (f32)vertexUnitY((s32)step->position.y);
        } else {
            x3_xglStudioSetActiveCameraMatrices();
            if (x3_xglProjectPointToGsScreen(&sHeader.tailPoint[0], &sHeader.tailPoint[1], &step->position) == 0) {
                sHeader.hasTail = 0;
            }
        }
    }
    if (!(step->statusBits & 6)) {
        sHeader.rectOut[0] = step->rectLeft;
        sHeader.rectOut[1] = step->rectTop;
        sHeader.rectOut[2] = step->rectRight;
        sHeader.rectOut[3] = step->rectBottom;
        pasteScale = phaseAmountOf(step) * step->visibility;
        sHeader.pasteAlpha = zgs_console_to_uint(pasteScale);
    } else {
        if (step->textFlags & 0x20) {
            centre[0] = sHeader.tailPoint[0];
            centre[1] = sHeader.tailPoint[1];
        } else {
            centre[0] = (step->rectRight + step->rectLeft) * 0.5f;
            centre[1] = (step->rectBottom + step->rectTop) * 0.5f;
        }
        sHeader.rectOut[0] = (step->rectLeft - centre[0]) * step->openTimer + centre[0];
        sHeader.rectOut[1] = (step->rectTop - centre[1]) * step->openTimer + centre[1];
        sHeader.rectOut[2] = (step->rectRight - centre[0]) * step->openTimer + centre[0];
        sHeader.rectOut[3] = (step->rectBottom - centre[1]) * step->openTimer + centre[1];
        pasteScale = phaseAmountOf(step) * step->visibility * progress;
        sHeader.pasteAlpha = zgs_console_to_uint(pasteScale);
    }
    x3_balloonLoadRecord(step);
}

/* Sets the paste rect from the step's rect around its centre: the vertical half span is trimmed by spanTrim and scaled
 * by sin(progress * 3.14 - 1.57). The paste alpha is written only once progress reaches 0.5. Then the step is loaded.
 */
void x3_balloonShapeFold(TextStep *step, s32 spanTrim, f32 progress) {
    f32 halfSpanWidth;
    f32 sine;
    f32 center;
    f32 sineOffset;
    f32 pasteAmount;

    memset(&sHeader, 0, sizeof(sHeader));
    halfSpanWidth = ((step->rectBottom - step->rectTop) - (f32)spanTrim) * 0.5f;
    sine = sinf(progress * 3.14f - 1.57f);
    center = step->rectBottom - halfSpanWidth;
    sineOffset = halfSpanWidth * sine;
    sHeader.rectOut[0] = step->rectLeft;
    sHeader.rectOut[2] = step->rectRight;
    sHeader.rectOut[1] = center - sineOffset;
    sHeader.rectOut[3] = center + sineOffset;
    if (progress >= 0.5f) {
        pasteAmount = phaseAmountOf(step) * step->visibility * sine;
        sHeader.pasteAlpha = (u8)zgs_console_to_uint(pasteAmount);
    } else {
        sHeader.pasteAlpha = 0;
    }
    x3_balloonLoadRecord(step);
}

/* Loads a balloon step into the header: maps the paste rect to the step's size in the work page (scratchWindowMapSet),
 * sets the work rect to (0, 0, width, height), converts the tail point into work page coordinates when the header has a
 * tail, and stores the margins and the step. */
void x3_balloonLoadRecord(TextStep *step) {
    Vector4 viewport;

    viewport.x = sHeader.rectOut[0];
    viewport.y = sHeader.rectOut[1];
    viewport.z = sHeader.rectOut[2];
    viewport.w = sHeader.rectOut[3];
    x3_scratchWindowMapSet(&viewport, &step->offsetX);
    memset(sHeader.workRect, 0, sizeof(sHeader.workRect));
    sHeader.workRect[2] = step->offsetX;
    sHeader.workRect[3] = step->offsetY;
    if (sHeader.hasTail != 0) {
        x3_scratchWindowScreenToLocal(sHeader.tailLocal, sHeader.tailPoint);
    }
    sHeader.marginX = step->printOffsetX;
    sHeader.marginY = step->printOffsetY;
    sHeader.loadedFrom = step;
}

void x3_balloonShapeExpand(TextStep *step, f32 progress);
void x3_balloonShapeFoldNoTrim(TextStep *step, f32 progress);

/* Updates the header for the step's shape (fold while the page changes, expand, fold without trim or grow, by the
 * status bits and text flags), opens the work page, and draws the balloon's frame into it. The original also cleared
 * the page with a transparent sprite over it: the work page starts empty. */
void x3_balloonDrawToWorkPage(TextStep *step) {
    if (step->statusBits & 0x10) {
        if (step->changeProgress < 0.5f) {
            x3_balloonShapeFold(step, step->heightDelta, 1.0f - step->changeProgress);
        } else {
            x3_balloonShapeFold(step, 0, step->changeProgress);
        }
    } else if (step->statusBits & 6) {
        if (step->statusBits & 0x40) {
            x3_balloonShapeExpand(step, step->openTimer);
        } else if (step->statusBits & 0x20) {
            x3_balloonShapeFoldNoTrim(step, step->openTimer);
        } else {
            x3_balloonShapeGrow(step, step->openTimer);
        }
    } else {
        x3_balloonShapeGrow(step, 1.0f);
    }
    x3_balloonWorkBegin();
    x3_balloonFrameDraw(sHeader.workRect, sHeader.hasTail ? sHeader.tailLocal : 0, (u32)step->colourText);
}

/* Expands the paste rect outwards by an offset that shrinks as progress grows ((1 - progress)^2 * 640), writes the
 * paste alpha from the phase amplitude, then loads the step. */
void x3_balloonShapeExpand(TextStep *step, f32 progress) {
    f32 pasteAmount;
    f32 rectInflate;

    memset(&sHeader, 0, sizeof(sHeader));
    pasteAmount = phaseAmountOf(step) * step->openTimer * step->openTimer * step->visibility;
    sHeader.pasteAlpha = (s8)zgs_console_to_uint(pasteAmount);
    rectInflate = 1.0f - step->openTimer;
    rectInflate = rectInflate * rectInflate;
    rectInflate = rectInflate * 640.0f;
    sHeader.rectOut[0] = step->rectLeft - rectInflate;
    sHeader.rectOut[1] = step->rectTop - rectInflate;
    sHeader.rectOut[2] = step->rectRight + rectInflate;
    sHeader.rectOut[3] = step->rectBottom + rectInflate;
    x3_balloonLoadRecord(step);
}

/* Balloon vertical fold of the step at progress, with no span trim (balloonShapeFold with trim 0). */
void x3_balloonShapeFoldNoTrim(TextStep *step, f32 progress) {
    x3_balloonShapeFold(step, 0, progress);
}

/* Empty hook: intentionally has no body. */
void x3_balloonEmptyHook(void) {}
