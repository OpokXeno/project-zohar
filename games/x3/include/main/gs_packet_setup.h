#ifndef INCLUDE_MAIN_GS_PACKET_SETUP_H
#define INCLUDE_MAIN_GS_PACKET_SETUP_H

#include "shared.h"

void x3_gsLetterboxFadeClear(void);

void x3_gsLetterboxFadeSet(s32 enabled);

/*
 * Steps the letterbox fade (up by 0.1 per call while fadeIn is set, down otherwise, held in 0..1) and, while the
 * fade is not zero, draws the two black bands at the top and bottom of the screen.
 */
void x3_gsLetterboxFadeDraw(void);

void x3_gsMenuDimFadeClear(void);

void x3_gsMenuDimFadeSet(s32 enabled);

/* Steps the menu dim fade the same way, and while it is not zero draws the fade layer. */
void x3_gsMenuDimFadeDraw(void);

/* The FRAME and TEX0 words of a frame page (0 the page drawn into, 1 the previous picture, 2 the work page). */
u64 x3_gsMakeFrame(int framePage, int unusedFlag);
u64 x3_gsFramePageTexture(int framePage, int tex_cc);

/* A flat blended sprite of colour 0x40202020 over the rectangle, in pixels. */
void x3_gsSpriteDrawRect(int spriteLeft, int spriteTop, int spriteRight, int spriteBottom);

/* printf-style debug text at pixel (x, y). */
void x3_xglFontDebugPrintAt(s32 x, s32 y, const char *format, ...);

int x3_xglStringCompareUntilEnd(signed char *leftName, signed char *rightName);
s32 x3_countWordsUntilZero(s32 *zeroTermWords);

/* The slots of the final packet callbacks (x3_gRenderStateBlock.finalPacketCallbacks, xgl_render.h) that the original
 * reached through names of their own at the slot's address. Slot n lay at +0x1C + 4n of the render state block
 * (0x004C8390). Each is an XglRenderFadeCallback called with the frame packet. */
#define X3_RENDER_HOOK_FADE 2        /* +0x24, gRenderFadeCallbacks: the echo blur glow (gifState.c) */
#define X3_RENDER_HOOK_ROBO_SCENE 9  /* +0x40, gRoboSceneHookTable: the battle scene's face cut-ins (ov02) */
#define X3_RENDER_HOOK_GAME_LOOP 10  /* +0x44, gGameLoopCallbacks: the screen drawer of the current mode */
#define X3_RENDER_HOOK_GIF_STATE 11  /* +0x48, gifStateModeHook: the selected gifState effect */
#define X3_RENDER_HOOK_FRAME_UPDATE 15 /* +0x58, gFrameUpdateHooks: the message windows (messageFrameDraw) */
#define X3_RENDER_HOOK_STATE_FRAME 17  /* +0x60, gStateFrameCallbacks: shatter transition, gifFade, event viewer */
#define X3_RENDER_HOOK_RUNTIME_FLAG 19 /* +0x68, gGameLoopRuntimeFlag: the database message draw */

#endif /* INCLUDE_MAIN_GS_PACKET_SETUP_H */
