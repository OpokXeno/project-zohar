/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_TRANSFORM_POOL_H
#define INCLUDE_OV04_TRANSFORM_POOL_H

#include "shared.h"

/* Functions of ov04/transform_pool.c that other OV04 files call. */
void x3_actorTableStartFaceEntry(s16 actorIndex, s16 actorSelector);
void x3_transformSlotSetup(s16 slot, s16 kind, const Vector4 *position, f32 scale);
void x3_transformParticleSpawn(s16 kind, Vector4 *position, f32 x, f32 y, f32 z, f32 scale);
void x3_actorTableStartBodyMotion(s16 actorIndex, s16 actorSelector, f32 channelValue);

void x3_stageTextTemplatesInit(void);

/* The texts stageTextTemplatesInit builds from entries 0x376..0x379 of the text table, and where their digits start. */
extern char x3_gBoardStatusText[];
extern char x3_gBoardCursorText[];
extern char x3_gBestTimesText[];  /* the best times of a stage */
extern char x3_gBestScoresText[]; /* the best scores of a stage */
extern s16 x3_gBestTimesDigitOffsets[5][3];
extern s16 x3_gBestScoresDigitOffsets[5];
extern s16 x3_gBoardStatusDigitOffsets[6];
extern s16 x3_gBoardCursorDigitOffsets[3];
void x3_placedRecordsDraw(void);
void x3_placedRecordSnapInvalidate(s32 index);
void x3_placedRecordSnapInvalidateRange(s32 first, s32 last);
void x3_placedRecordSnapResetAll(void);
void x3_transformPoolInit(void);

/* Constants of ov04/transform_pool.c. */
#define BEST_TIMES_DIGIT_COUNT (5 * 3)
#define BEST_SCORES_DIGIT_COUNT 5
#define BOARD_STATUS_DIGIT_COUNT 6
#define BOARD_CURSOR_DIGIT_COUNT 3

#endif
