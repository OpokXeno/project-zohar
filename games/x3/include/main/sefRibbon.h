/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SEFRIBBON_H
#define INCLUDE_MAIN_SEFRIBBON_H

/* The group step and the line drawing of the effect groups (src/main/sefRibbon.c). The objects are those of
 * main/sefEffectTable.h: an emission of an emitter is stepped along four tracks of the emitter, and every emission
 * draws its particle records as a trail of camera-facing quads. */

#include "shared.h"
#include "main/sefEffectTable.h"
#include "main/seft.h"

/* A key of a float track of an emitter (the rotation track and the scale track): the value, the key time and the index
 * of the next key (negative when the track stops there). */
typedef struct SefRibbonKey {
    float value; /* +0x00 */
    short time;  /* +0x04 */
    short next;  /* +0x06 */
} SefRibbonKey;

/* A key of the colour track of an emitter (its fifth table): the colour, the key time and the index of the next key. */
typedef struct SefRibbonVectorKey {
    float value[4]; /* +0x00 */
    short time;     /* +0x10 */
    short next;     /* +0x12 */
    unsigned char unmodeled_14[0x0C];
} SefRibbonVectorKey;

/* One request sefWriteEffectRequests writes: the emitter index, its kind and the on flag. */
typedef struct SefEffectRequest {
    short slot;
    short kind;
    short on;
} SefEffectRequest;

SefTrackKey16 *x3_sefAdvanceCurveTrack16(SefEmission *emission);
void x3_sefAdvanceKeyframeTrack(SefEmission *emission);
void x3_sefAdvanceShiftedKeyframeTrack(SefEmission *emission);
void x3_sefAdvanceVectorKeyframeTrack(SefEmission *emission);
void x3_sefUpdateCurveObject(SefEmission *emission);
void x3_sefEvalKeyframeTrack(float *result, const SefEmission *emission);
void x3_sefEvalShiftedKeyframeTrack(float *result, const SefEmission *emission);
void x3_sefEvalVectorKeyframeInts(int out[4], const SefEmission *emission);
void x3_sefEffectGroupStep(SefEffectGroup *group);
void x3_sefUpdateAllEffectGroups(void);
int x3_sefWriteEffectRequests(int id, SefEffectRequest *requests, int count);
void x3_sefAppendVisibleEffectHits(void);
void x3_sefRibbonDraw(unsigned int emitterIndex, int *lastResourceType);
void x3_sefDrawEffectGroup(int groupIndex, int *lastResourceType, int drawMode);
void x3_sefDrawEffectsForKey(int key, int drawMode);

#endif
