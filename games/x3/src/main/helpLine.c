#include "common.h"
#include "main/fontWidth.h"
#include "main/xglFontEscape.h"
#include "main/fontQueue.h"
#include "main/helpLine.h"
#include "main/xglFontDraw.h"
#include "main/step_loop.h"
#include "main/xgl_thread.h"
#include "x3_frame.h"
#include "zohar/zstep.h"

#include "zohar/zr.h"

/* The pending button glyph, set by fontQueue.c (xglFontQueueButtonGlyph) and drawn, then cleared, by helpLineDraw:
   the request flag, the button kind, the shade (alpha) and the cell position. */
u8 x3_gPendingGlyphRequest;
u8 x3_gPendingGlyphButton;
u8 x3_gPendingGlyphShade;
u16 x3_gPendingGlyphX;
u16 x3_gPendingGlyphY;
static const char *gHelpLineText;
static s16 gHelpLineDrawLimit;
static s8 gHelpLineOffset;
static s8 gHelpLineTargetOffset;
static s32 gHelpLinePanOffset;
static s32 gHelpLineWidth;
static s32 gHelpLineNeedsScroll;
/* PORT: previous logic frame's animated help-line values for smooth interpolation at high frame rates. */
static s16 gHelpLineDrawLimitPrev;
static s8 gHelpLineOffsetPrev;
static s32 gHelpLinePanOffsetPrev;
static uint64_t gHelpLineLogic = ~(uint64_t)0;
extern s8 x3_gVsyncsPerFrame;
/* The font escape printed at the origin before the help text. */
const char x3_gHelpLineTextPrefix[] = "\x15\x02\x01\x14";

/* Draws the help line at cell (x, y): with withBackground a dark band across the screen and a strip faded at both
   ends, then text and the corner glyph. reveal (clamped to 0..0x300) animates it: up to 0x100 the glyph slides in
   from the right and fades in, above 0x100 the text is uncovered left to right. Last the pending glyph row, which
   it consumes. */
void x3_helpLineDraw(s32 x, s32 y, const char *text, s32 reveal, s32 withBackground) {
    u32 colours[2];
    FontRect rect;
    GlyphRect glyph;
    s32 fade;
    s32 glyphOffset;

    x3_xglFontResetState();
    if (reveal > 0x300) {
        reveal = 0x300;
    } else if (reveal < 0) {
        reveal = 0;
    }
    if (reveal < 0x200) {
        fade = 0x80 - (reveal >> 2);
    } else {
        fade = 0;
    }
    /* kept: reveal is reused as the clip width; a separate local changes the register allocation. */
    if (reveal > 0x100) {
        reveal -= 0x100;
    } else {
        reveal = 0;
    }
    /* PORT: in a wider picture the band and its strip run from edge to edge, and the text with its corner glyph, its
     * button picture and the scissor of its reveal keep to the left edge. */
    if (withBackground != 0) {
        x3_frame_anchor_set(ZR_ANCHOR_SPAN);
        x3_fontQueueColorState(0x80141414);
        x3_fontQueueSprite(CELL_GS_X(0), CELL_GS_Y_SNAPPED(y), CELL_GS_X(0x200), CELL_GS_Y(0x1C0));
        colours[0] = 0x80AC5B5A;
        colours[1] = 0xAC5B5A;
        rect.left = CELL_GS_X(0x3B);
        /* kept: the rows are written CELL_GS_Y(y + n); they share one y << 4 with the glyph and the sprite. */
        rect.top = CELL_GS_Y(y + 2);
        rect.right = CELL_GS_X(0x1C4);
        rect.bottom = CELL_GS_Y(y + 4);
        x3_fontQueueRectFourColors(&rect, colours, 0);
        rect.left = CELL_GS_X(0xC);
        rect.right = CELL_GS_X(0x3B);
        x3_fontQueueRectFourColors(&rect, colours, 0x1010);
        rect.left = CELL_GS_X(0x1C4);
        rect.right = CELL_GS_X(0x1F3);
        x3_fontQueueRectFourColors(&rect, colours, 0x101);
    }
    x3_frame_anchor_set(ZR_ANCHOR_LEFT);
    x3_xglFontPrintTitle();
    x3_xglFontPrintScaleEscape(0xF);
    x3_xglFontPrintIndexed(0, 0, x3_gHelpLineTextPrefix);
    x3_xglFontSetColor(0x70, 0x70, 0x70);
    if (text != 0) {
        x3_xglFontPrintIndexed(x, y + 6, x3_xglFontCopyWithSpaceBreaks(text));
    }
    glyphOffset = 0;
    if (fade >= 0x40) {
        if (fade < 0x80) {
            /* kept: << 1, not * 2, which the compiler folds into fade * 2 - 0x80 and does not match. */
            glyphOffset = (fade - 0x40) << 1;
        } else {
            glyphOffset = 0x80;
        }
    }
    x3_fontQueueColorState(((unsigned long long)(0x80 - glyphOffset) << 24) | 0x808080);
    glyph.screenX = CELL_GS_X(x + glyphOffset) - (0xF << 4);
    glyph.clutOffset = 0x33C;
    glyph.texU = 0xF20;
    glyph.texV = 0x570;
    glyph.screenY = CELL_GS_Y(y + 0xA);
    glyph.width = 0xE0;
    glyph.height = 0xD0;
    x3_xglFontQueueGlyphRect(&glyph);
    x3_fontQueueScissor(0, 0, reveal + 0x18 + (reveal * x3_frame_span_widening()) / 0x200, 0x1BF);
    x3_xglFontResetState();
    if (x3_gPendingGlyphRequest != 0) {
        x3_fontQueueColorState(((unsigned long long)x3_gPendingGlyphShade << 24) | 0x808080);
        x3_xglFontQueueFlaggedRow(CELL_GS_X_SNAPPED(x3_gPendingGlyphX), CELL_GS_Y_SNAPPED(x3_gPendingGlyphY),
                               1 << x3_gPendingGlyphButton);
        x3_gPendingGlyphRequest = 0;
    }
    x3_fontQueueFullScissor();
    x3_frame_anchor_set(ZR_ANCHOR_CENTRE);
}

/* Clears the help line state: no help line, draw limit and offsets zero, no pending glyph. */
void x3_helpLineReset(void) {
    gHelpLineText = 0;
    gHelpLineDrawLimit = 0;
    gHelpLineOffset = 0;
    gHelpLineTargetOffset = 0;
    gHelpLinePanOffset = 0;
    gHelpLineWidth = 0;
    gHelpLineNeedsScroll = 0;
    x3_gPendingGlyphX = 0;
    x3_gPendingGlyphY = 0;
    x3_gPendingGlyphButton = 0;
    x3_gPendingGlyphShade = 0;
    x3_gPendingGlyphRequest = 0;
    gHelpLineDrawLimitPrev = 0;
    gHelpLineOffsetPrev = 0;
    gHelpLinePanOffsetPrev = 0;
    gHelpLineLogic = ~(uint64_t)0;
}

/* Sets the help text (0 = none): expands its button escapes in place and measures its lines
   and width. */
void x3_helpLineSetText(const char *newHelpText) {
    if (gHelpLineText != newHelpText) {
        gHelpLineText = newHelpText;
        if (gHelpLineDrawLimit >= 0x320) {
            gHelpLineDrawLimit = 0x320;
        }
        if (newHelpText != 0) {
            /* The button escapes of the help text are expanded in place. */
            x3_xglFontExpandButtonEscapes((char *)newHelpText);
            gHelpLineTargetOffset = x3_xglFontCountLines(newHelpText) * 0x14;
            gHelpLineWidth = x3_xglFontGetMultilineWidth(newHelpText);
        } else {
            x3_gPendingGlyphRequest = 0;
            gHelpLineWidth = 0;
            gHelpLineTargetOffset = -0x18;
        }
        gHelpLinePanOffset = 0;
        gHelpLinePanOffsetPrev = 0;
        if (gHelpLineWidth >= 0x1E1 + x3_frame_span_widening()) {
            gHelpLineNeedsScroll = 1;
            return;
        }
        gHelpLineNeedsScroll = 0;
    }
}

/* Per-frame tick of the help line: grows gHelpLineDrawLimit by gVsyncsPerFrame (x16 up to 0x100, or up to 0x320 while
   a help line is set), pans a scrolling help line and wraps it at gHelpLineWidth + 0x20, and eases gHelpLineOffset
   toward gHelpLineTargetOffset by 4. */
void x3_helpLineUpdate(void) {
    const int stepping = zstep_active();

    if (stepping) {
        gHelpLineDrawLimitPrev = gHelpLineDrawLimit;
        gHelpLineOffsetPrev = gHelpLineOffset;
        gHelpLinePanOffsetPrev = gHelpLinePanOffset;
    }
    if (gHelpLineText != 0 && gHelpLineDrawLimit < 0x320) {
        gHelpLineDrawLimit += x3_gVsyncsPerFrame << 4;
    } else if (gHelpLineDrawLimit < 0x100) {
        gHelpLineDrawLimit += x3_gVsyncsPerFrame << 4;
        if (gHelpLineDrawLimit > 0x100) {
            gHelpLineDrawLimit = 0x100;
        }
    } else if (gHelpLineNeedsScroll != 0) {
        if (gHelpLineDrawLimit >= 0x349) {
            gHelpLinePanOffset += x3_gVsyncsPerFrame;
            if (gHelpLineWidth + 0x20 < gHelpLinePanOffset) {
                gHelpLinePanOffset = gHelpLinePanOffset - gHelpLineWidth - 0x20;
                if (stepping) {
                    gHelpLinePanOffsetPrev = gHelpLinePanOffset;
                }
            }
        } else {
            gHelpLineDrawLimit += x3_gVsyncsPerFrame;
        }
    }
    if (gHelpLineTargetOffset > gHelpLineOffset) {
        gHelpLineOffset += 4;
    }
    if (gHelpLineTargetOffset < gHelpLineOffset) {
        gHelpLineOffset -= 4;
    }
    if (stepping) {
        gHelpLineLogic = x3_xglStepLogicFrame();
    }
}

/* Draws the help line at screen row position: once, or twice side by side while it scrolls. */
void x3_helpLineDrawRow(s32 position) {
    s32 offset = gHelpLineOffset;
    s32 panOffset = gHelpLinePanOffset;
    s32 drawLimit = gHelpLineDrawLimit;

    if (zstep_active() && x3_StepShown < 1.0f && gHelpLineLogic == x3_xglStepPictureLogicFrame()) {
        offset = x3_StepShownBetween(gHelpLineOffsetPrev, gHelpLineOffset, x3_StepShown);
        panOffset = x3_StepShownBetween(gHelpLinePanOffsetPrev, gHelpLinePanOffset, x3_StepShown);
        drawLimit = x3_StepShownBetween(gHelpLineDrawLimitPrev, gHelpLineDrawLimit, x3_StepShown);
    }
    if (gHelpLineNeedsScroll != 0) {
        x3_helpLineDraw(0x18 - panOffset, position - offset, gHelpLineText, drawLimit, 1);
        x3_helpLineDraw((gHelpLineWidth - panOffset) + 0x38, position - offset, gHelpLineText, drawLimit, 0);
        return;
    }
    x3_helpLineDraw(0x18, position - offset, gHelpLineText, drawLimit, 1);
}

/* Returns the help text set by helpLineSetText. */
const char *x3_helpLineGetText(void) {
    return gHelpLineText;
}

/* Returns the help line offset. */
s32 x3_helpLineGetOffset(void) {
    if (zstep_active() && x3_StepShown < 1.0f && gHelpLineLogic == x3_xglStepPictureLogicFrame()) {
        return x3_StepShownBetween(gHelpLineOffsetPrev, gHelpLineOffset, x3_StepShown);
    }
    return gHelpLineOffset;
}

/* Snaps gHelpLineOffset to gHelpLineTargetOffset at once. */
void x3_helpLineSnapOffset(void) {
    gHelpLineOffset = gHelpLineTargetOffset;
    gHelpLineOffsetPrev = gHelpLineTargetOffset;
}
