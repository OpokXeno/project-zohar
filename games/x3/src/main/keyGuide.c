#include "common.h"
#include "main/fontWidth.h"
#include "main/keyGuide.h"
#include "main/systemMessageTable.h"
#include "main/xglFontEscape.h"
#include "main/fontQueue.h"
#include "main/xglFontDraw.h"
#include "main/step_loop.h"
#include "main/xgl_thread.h"
#include "x3_frame.h"
#include "zohar/zstep.h"

#include "zohar/zr.h"

/* One button-guide entry: the button glyph mask and the text drawn beside it. */
typedef struct KeyGuideEntry {
    /* +0x00 */ s32 buttonMask;
    /* +0x04 */ const char *text;
} KeyGuideEntry;

/* Button masks whose glyph is the narrow one; the other buttons take the wide glyph. */
#define KEY_GUIDE_NARROW_GLYPH_BUTTONS 0xF0
/* Glyph widths in pixels, added after the text of an entry. */
#define KEY_GUIDE_NARROW_GLYPH_WIDTH 0x11
#define KEY_GUIDE_WIDE_GLYPH_WIDTH 0x16
/* The guide scrolls when its total width is this many pixels or more. */
#define KEY_GUIDE_SCROLL_WIDTH 0x1ED

static KeyGuideEntry gKeyGuidePrevEntries[KEY_GUIDE_MAX_ENTRIES];
static KeyGuideEntry gKeyGuideEntries[KEY_GUIDE_MAX_ENTRIES];
extern s8 x3_gVsyncsPerFrame;
static s16 gKeyGuidePrevCount;
static s16 gKeyGuideEntryCount;
static s16 gKeyGuideFade;
static s32 gKeyGuideScrollPos;
static s32 gKeyGuideTotalWidth;
static s32 gKeyGuideScrolls;
/* PORT: previous logic frame's key-guide fade and scroll position for smooth interpolation. */
static s16 gKeyGuideFadePrev;
static s32 gKeyGuideScrollPosPrev;
static uint64_t gKeyGuideLogic = ~(uint64_t)0;
static KeyGuideEntry gKeyGuideFadeOldEntries[KEY_GUIDE_MAX_ENTRIES];
static s16 gKeyGuideFadeOldCount;
static int gKeyGuideFadeFinished;

/* Clears the whole key guide: both entry lists, the fade, the scroll and the total width. */
void x3_keyGuideReset(void) {
    gKeyGuidePrevCount = 0;
    gKeyGuideEntryCount = 0;
    gKeyGuideFade = 0;
    gKeyGuideScrollPos = 0;
    gKeyGuideTotalWidth = 0;
    gKeyGuideScrolls = 0;
    gKeyGuideFadePrev = 0;
    gKeyGuideScrollPosPrev = 0;
    gKeyGuideLogic = ~(uint64_t)0;
    gKeyGuideFadeOldCount = 0;
    gKeyGuideFadeFinished = 0;
}

/* Sets the text of the entry with this button mask, or appends a new entry while fewer than KEY_GUIDE_MAX_ENTRIES
   exist. */
void x3_keyGuideAddEntry(s32 buttonMask, const char *text) {
    s32 i;

    if (gKeyGuideEntryCount < KEY_GUIDE_MAX_ENTRIES) {
        for (i = 0; i < gKeyGuideEntryCount; i++) {
            if (gKeyGuideEntries[i].buttonMask == buttonMask) {
                gKeyGuideEntries[i].text = text;
                return;
            }
        }
        gKeyGuideEntries[gKeyGuideEntryCount].buttonMask = buttonMask;
        gKeyGuideEntries[gKeyGuideEntryCount].text = text;
        gKeyGuideEntryCount++;
    }
}

/* Removes the entry with this button mask and text and moves the later entries down. */
void x3_keyGuideRemoveEntry(s32 buttonMask, const char *text) {
    s32 found;
    s32 i;

    found = -1;
    for (i = 0; i < gKeyGuideEntryCount; i++) {
        if (gKeyGuideEntries[i].buttonMask == buttonMask && gKeyGuideEntries[i].text == text) {
            found = i;
            break;
        }
    }
    if (found != -1) {
        for (i = found + 1; i < gKeyGuideEntryCount; i++) {
            gKeyGuideEntries[i - 1] = gKeyGuideEntries[i];
        }
        gKeyGuideEntryCount--;
    }
}

/* Drops the current key-guide entries; the previous list and the fade stay as they are. */
void x3_keyGuideClearEntries(void) {
    gKeyGuideEntryCount = 0;
}

/* Restarts the fade and sums the width of every entry; the guide scrolls when it is 0x1ED or wider. */
void x3_keyGuideCommit(void) {
    KeyGuideEntry *guideEntry;
    s32 i;

    gKeyGuideFade = 0x80;
    gKeyGuideFadePrev = 0x80;
    gKeyGuideFadeFinished = 0;
    gKeyGuideTotalWidth = 0;
    for (i = 0; i < gKeyGuideEntryCount; i++) {
        guideEntry = &gKeyGuideEntries[i];
        /* Always true for an array element; without the test the compiler keeps gKeyGuideTotalWidth in a register
           past the loop instead of reloading it as the original does, and the function misses. */
        if (guideEntry) {
            if (guideEntry->text) {
                gKeyGuideTotalWidth += ((x3_xglFontGetFormattedWidth(guideEntry->text) * 12) >> 4) + 8;
            }
            if (guideEntry->buttonMask & KEY_GUIDE_NARROW_GLYPH_BUTTONS) {
                gKeyGuideTotalWidth += KEY_GUIDE_NARROW_GLYPH_WIDTH;
            } else {
                gKeyGuideTotalWidth += KEY_GUIDE_WIDE_GLYPH_WIDTH;
            }
        }
    }
    if (gKeyGuideTotalWidth >= KEY_GUIDE_SCROLL_WIDTH) {
        gKeyGuideScrolls = 1;
    } else {
        gKeyGuideScrolls = 0;
    }
}

/*
 * Per-frame tick. When the fade runs out the current entries become the previous list. The scroll
 * position advances and wraps at the total width while the guide scrolls, else it decays to 0.
 */
void x3_keyGuideUpdate(void) {
    const int stepping = zstep_active();
    s32 i;

    gKeyGuideFadeFinished = 0;
    if (stepping) {
        gKeyGuideFadePrev = gKeyGuideFade;
        gKeyGuideScrollPosPrev = gKeyGuideScrollPos;
    }
    if (gKeyGuideFade > 0) {
        gKeyGuideFade -= x3_gVsyncsPerFrame << 4;
        if (gKeyGuideFade <= 0) {
            gKeyGuideFade = 0;
            if (stepping) {
                for (i = 0; i < gKeyGuidePrevCount; i++) {
                    gKeyGuideFadeOldEntries[i] = gKeyGuidePrevEntries[i];
                }
                gKeyGuideFadeOldCount = gKeyGuidePrevCount;
                gKeyGuideFadeFinished = 1;
            }
            for (i = 0; i < gKeyGuideEntryCount; i++) {
                gKeyGuidePrevEntries[i] = gKeyGuideEntries[i];
            }
            gKeyGuidePrevCount = gKeyGuideEntryCount;
        }
    }
    if (gKeyGuideScrolls) {
        gKeyGuideScrollPos += x3_gVsyncsPerFrame;
        if (gKeyGuideScrollPos > gKeyGuideTotalWidth) {
            gKeyGuideScrollPos -= gKeyGuideTotalWidth;
            if (stepping) {
                gKeyGuideScrollPosPrev = gKeyGuideScrollPos;
            }
        }
    } else if (gKeyGuideScrollPos > 0) {
        gKeyGuideScrollPos >>= x3_gVsyncsPerFrame;
    }
    if (stepping) {
        gKeyGuideLogic = x3_xglStepLogicFrame();
    }
}

/* One key-guide entry, right-aligned at rightX: the text (if any), then the button glyph. Returns the
   total width used so the caller can keep subtracting it from rightX. */
s32 x3_keyGuideEntryDraw(s32 rightX, s32 y, KeyGuideEntry *guideEntry, s32 alpha) {
    s32 width;
    s32 glyphX;

    x3_fontQueueColorState(((long long)alpha << 24) | 0x00808080);
    width = 0;
    if (guideEntry->text != 0) {
        width = ((x3_xglFontGetFormattedWidth(guideEntry->text) * 12) >> 4) + 8;
        x3_xglFontPrintIndexed(rightX - width, y, guideEntry->text);
    }
    if (guideEntry->buttonMask & KEY_GUIDE_NARROW_GLYPH_BUTTONS) {
        width += KEY_GUIDE_NARROW_GLYPH_WIDTH;
    } else {
        width += KEY_GUIDE_WIDE_GLYPH_WIDTH;
    }
    glyphX = rightX - width;
    x3_xglFontQueueFlaggedRow(CELL_GS_X_SNAPPED(glyphX), CELL_GS_Y_SNAPPED(y), guideEntry->buttonMask);
    return width;
}

/* The key guide at scrollX: while the fade runs the entries both lists share are drawn once, the rest of the new
   list fades in over the rest of the previous one; afterwards only the previous list is drawn. */
void x3_keyGuideDraw(s32 scrollX, s32 y) {
    s32 sharedRightX;
    s32 rightX;
    s32 commonPrefixLength;
    s32 i;

    /* PORT: the guide is laid out from the right, so in a wider picture it keeps to the right edge. */
    x3_frame_anchor_set(ZR_ANCHOR_RIGHT);
    x3_xglFontBindAtlas();
    x3_xglFontPrintTitle();
    x3_xglFontPrintScaleEscape(0xC);
    x3_xglFontPrintOutlineEffect(0, 0, 0, 2);
    x3_xglFontSetColor(0x5A, 0x5C, 0x78);
    {
        s32 fadeShown = gKeyGuideFade;
        KeyGuideEntry *oldEntries = gKeyGuidePrevEntries;
        s32 oldCount = gKeyGuidePrevCount;

        if (zstep_active() && x3_StepShown < 1.0f && gKeyGuideLogic == x3_xglStepPictureLogicFrame()) {
            fadeShown = x3_StepShownBetween(gKeyGuideFadePrev, gKeyGuideFade, x3_StepShown);
            if (gKeyGuideFade == 0 && gKeyGuideFadeFinished) {
                oldEntries = gKeyGuideFadeOldEntries;
                oldCount = gKeyGuideFadeOldCount;
            }
        }
        if (fadeShown > 0) {
            sharedRightX = scrollX + 0x1F6;
            commonPrefixLength = 0;
            /* do-while: for (i = 0; i < KEY_GUIDE_MAX_ENTRIES; i++) copies the count tests ahead of the loop. */
            i = 0;
            do {
                if (i >= gKeyGuideEntryCount || i >= oldCount) {
                    break;
                }
                if (oldEntries[i].buttonMask != gKeyGuideEntries[i].buttonMask ||
                    oldEntries[i].text != gKeyGuideEntries[i].text) {
                    break;
                }
                commonPrefixLength++;
                sharedRightX -= x3_keyGuideEntryDraw(sharedRightX, y, &oldEntries[i], 0x80);
                i++;
            } while (i < KEY_GUIDE_MAX_ENTRIES);
            /* The alpha is a byte: without the (u8) casts the original's andi and lbu of the fade go. */
            x3_xglFontPrintAlphaCommand(0x44, 0, (u8)(0x80 - fadeShown));
            rightX = sharedRightX;
            for (i = commonPrefixLength; i < gKeyGuideEntryCount; i++) {
                rightX -= x3_keyGuideEntryDraw(rightX, y, &gKeyGuideEntries[i], 0x80 - fadeShown);
            }
            x3_xglFontPrintAlphaCommand(0x44, 0, (u8)fadeShown);
            rightX = sharedRightX;
            for (i = commonPrefixLength; i < oldCount; i++) {
                rightX -= x3_keyGuideEntryDraw(rightX, y, &oldEntries[i], fadeShown);
            }
        } else {
            x3_xglFontPrintAlphaCommand(0x44, 0, 0x80);
            rightX = scrollX + 0x1F6;
            for (i = 0; i < gKeyGuidePrevCount; i++) {
                rightX -= x3_keyGuideEntryDraw(rightX, y, &gKeyGuidePrevEntries[i], 0x80);
            }
        }
    }
    x3_frame_anchor_set(ZR_ANCHOR_CENTRE);
}

/* Draws the key guide on row y at the scroll offset; while it scrolls, a second copy is drawn one total width
   further right. */
void x3_keyGuideDrawAt(s32 y) {
    s32 scrollPos = gKeyGuideScrollPos;

    if (zstep_active() && x3_StepShown < 1.0f && gKeyGuideLogic == x3_xglStepPictureLogicFrame()) {
        scrollPos = x3_StepShownBetween(gKeyGuideScrollPosPrev, gKeyGuideScrollPos, x3_StepShown);
    }
    x3_keyGuideDraw(-scrollPos, y);
    if (scrollPos != 0) {
        x3_keyGuideDraw(gKeyGuideTotalWidth - scrollPos, y);
    }
}

/* Presets the key guide: rebuilds it from the setupFlags bits (see the header, one standard button and message each)
   and the optional text of the 0x80 button, then measures it with keyGuideCommit. No memory card is involved. */
void x3_keyGuideSetStandard(s32 setupFlags, const char *buttonText) {
    const char *resolvedText;
    x3_keyGuideClearEntries();
    if (setupFlags & 1) {
        resolvedText = x3_messageTextGet(0x20);
        x3_keyGuideAddEntry(0x10, resolvedText);
    }
    if (buttonText != 0) {
        x3_keyGuideAddEntry(0x80, buttonText);
    }
    if (setupFlags & 2) {
        resolvedText = x3_messageTextGet(0x1F);
        x3_keyGuideAddEntry(0x40, resolvedText);
    }
    if (setupFlags & 4) {
        resolvedText = x3_messageTextGet(0x1E);
        x3_keyGuideAddEntry(0x20, resolvedText);
    }
    if (setupFlags & 8) {
        resolvedText = x3_messageTextGet(0x22);
        x3_keyGuideAddEntry(8, resolvedText);
        x3_keyGuideAddEntry(4, 0);
    }
    if (setupFlags & 0x10) {
        resolvedText = x3_messageTextGet(0x23);
        x3_keyGuideAddEntry(2, resolvedText);
        x3_keyGuideAddEntry(1, 0);
    }
    if (setupFlags & 0x20) {
        resolvedText = x3_messageTextGet(0x2C);
        x3_keyGuideAddEntry(2, resolvedText);
        x3_keyGuideAddEntry(1, 0);
    }
    x3_keyGuideCommit();
}
