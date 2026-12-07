#ifndef INCLUDE_MAIN_WINDOWFRAME_H
#define INCLUDE_MAIN_WINDOWFRAME_H

#include "shared.h"

/* The part of a text step (TextStep) or a selection box (struct SelectBox) that the window box drawers read: flags
 * (status bits or box flags), the rect, the scale (visibility), the progress (open timer or fade level) and the font
 * and box colours. Both records have these members at these places (windowFrame.c checks it). */
typedef struct WindowBoxView {
    u32 flags;         /* +0x00 */
    u8 unk_04[0x1C];
    f32 coords[4];     /* +0x20: left, top, right, bottom */
    f32 sortKey;       /* +0x30 */
    f32 scale;         /* +0x34 */
    f32 progress;      /* +0x38 */
    u32 fontMask;      /* +0x3C */
    u32 boxColour;     /* +0x40 */
} WindowBoxView;

struct FontDrawCursor;

/* Prepares the font texture for upload. Returns 0 when there is no font buffer, or, while the message minigame
 * flag is set, when the second texture set is missing. Returns 1 otherwise. */
s32 x3_fontTexturePrepare(void);

void x3_nameplateResetInactive(void);
void x3_nameplateSetInactive(void *unused);
void x3_nameplateSetActive(void *unused);
void x3_nameplateDraw(const s32 *labelBox);
void x3_dialogueBandDraw(const WindowBoxView *sprite);
void x3_windowBoxDraw(const WindowBoxView *sprite);
void x3_windowBoxAnimatedDraw(const WindowBoxView *sprite);
void x3_fadeLayerAppend(f32 fadeAmount);
void x3_fadeLayerPacketWrite(void *fadeAmount);
void x3_balloonFrameDraw(const f32 *rect, const f32 *tailPoint, u32 colourBits);
void x3_balloonTailPasteDraw(void);
void x3_balloonTailPasteAlphaSet(s32 alpha);
void x3_pageCursorDraw(const f32 *pos, s32 lowerBottomEdge);
void x3_buttonPictureDraw(const f32 *pos, s32 tagKind);
void x3_windowBoxCommandSend(struct FontDrawCursor *cursor, void *rect);
void x3_keywordGlowSend(struct FontDrawCursor *cursor, void *rect);

#endif /* INCLUDE_MAIN_WINDOWFRAME_H */
