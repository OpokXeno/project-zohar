#ifndef INCLUDE_OV10_CARD_SHOW_H
#define INCLUDE_OV10_CARD_SHOW_H

#include "shared.h"

/*
 * What a pass of the card game draws, kept for the frames between passes.
 *
 * The card game's logic and drawing are interleaved through its whole state machine, so a pass
 * cannot be run between logic frames just to draw. While frames shorter than a logic frame are
 * in use, the model draws of a pass and its 2D prints are recorded as they are made. A pass
 * draws its record at its end, and a frame without a pass draws the record of the last pass
 * again. What moved between the pass before and the last one is placed the part of the way that
 * the picture has reached (x1_StepDrawReached).
 *
 * This header redirects the calls of the card game that put something on the screen to the
 * recorder: include it after every other header in a file that makes such calls. At the
 * original rate (zstep_active() false) every redirected call goes straight to the function it
 * replaces.
 */

/* The pass about to run starts recording. Does nothing at the original rate. */
void x1_cardShowPassBegin(void);
/* The pass is done: its record is drawn, placed by x1_StepDrawReached. */
void x1_cardShowPassEnd(void);
/* 1 when the record of a pass is held and a frame without a pass can draw it. */
int x1_cardShowReady(void);
/* A frame without a pass: draws the record of the last pass again. */
void x1_cardShowReplay(void);
/* Forgets the records: the models they name are not valid any more. */
void x1_cardShowDiscard(void);

void x1_cardShowPlace(Matrix4 *place);
void x1_cardShowTexture(const char *texture);
void x1_cardShowLight(Matrix4 *colorMatrix, Matrix4 *normalMatrix);
int x1_cardShowRenderLevel(int level);
void x1_cardShowToumei(int enabled);
void x1_cardShowAlpha(u64 alpha);
void x1_cardShowTransparency(float transparency);
/* Enter a model: a null model enters nothing. */
void x1_cardShowEntry(void *model);
void x1_cardShowEntryCard(void *model);
void x1_cardShowFontPrint(int x, int y, int color, const char *text);
void x1_cardShowFade(float red, float green, float blue, float alpha);
/* The studio's ambient light, which the game sets on every pass: it fades by steps. */
void x1_cardShowAmbient(void *light, const void *intensity);

#ifndef X1_CARD_SHOW_NATIVE
#define x1_nmlModelSetPlace x1_cardShowPlace
#define x1_nmlModelSetTexture x1_cardShowTexture
#define x1_nmlModelSetLight x1_cardShowLight
#define x1_nmlModelSetRenderLevel x1_cardShowRenderLevel
#define x1_nmlModelSetToumei x1_cardShowToumei
#define x1_nmlModelSetAlpha x1_cardShowAlpha
#define x1_nmlModelSetTransparency x1_cardShowTransparency
#define x1_nmlModelEntry x1_cardShowEntry
#define x1_nmlModelEntryCard x1_cardShowEntryCard
#define x1_card_model_entry x1_cardShowEntry
#define x1_xglFontPrint x1_cardShowFontPrint
#define x1_xglRenderGlobalFadeSet x1_cardShowFade
#define x1_xglLightIntensityAmbient(light, intensity) x1_cardShowAmbient((light), (intensity))
#endif

#endif /* INCLUDE_OV10_CARD_SHOW_H */
