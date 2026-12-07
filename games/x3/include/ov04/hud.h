/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_HUD_H
#define INCLUDE_OV04_HUD_H

#include "shared.h"

typedef struct LineColor {
    int red;
    int green;
    int blue;
    int alpha;
} LineColor;

extern f32 x3_gBackgroundNetColor[4];       /* the colour of the background grid (red, green, blue, 128) */
extern f32 x3_gBackgroundNetColorTarget[4]; /* what it approaches (backgroundNetColorTargetSet) */

/* Functions of ov04/hud.c that other OV04 files call. */
void x3_backgroundNetImpulse(s16 row, s16 column, f32 strength);
void x3_recordTextShowEntry(s16 text, s16 record, s16 x, s16 y, s16 width, f32 scale, signed char flags, s16 frames);
void x3_placedRecordSetup(s16 record, s16 kind, s16 x, s16 y, f32 scale, u8 alpha, s16 lifetime);
void x3_placedRecordFadeOutRange(s16 first, s16 last);
void x3_placedRecordSetScale(s16 recordNumber, f32 targetScale, f32 speed);
void x3_placedRecordSetTarget(s16 recordNumber, s16 targetX, s16 targetY, f32 speedX, f32 speedY);
void x3_placedRecordSetAlpha(s16 recordNumber, f32 targetAlpha, f32 speed);
void x3_backgroundNetReset(void);
void x3_recordTextShow(char *text, s16 record, s16 x, s16 y, s16 width, f32 scale, signed char flags, s16 frames);
void x3_scoreAdd(s16 player, s16 points);
void x3_backgroundNetColorTargetSet(f32 x, f32 y, f32 z);

void x3_hudShowComboCount(s16 count, Vector4 *position, signed char showScore);
void x3_hudChangeCharacterStock(s16 change);
void x3_backgroundNetColorPresetSet(s16 index);
void x3_hudDrawCounters(void);
void x3_hudAddProgress(s16 change);
void x3_backgroundNetUpdate(void);
void x3_worldLineDraw(Vector4 *start, Vector4 *end, LineColor *lineColor);
void x3_initPlacedRecordTable(void);
void x3_backgroundNetDraw(void);
void x3_backgroundNetColorReset(void);
void x3_backgroundNetColorLatch(void);
void x3_hudUpdateTimer(void);
void x3_hudShowComboMessage(void);

#endif
