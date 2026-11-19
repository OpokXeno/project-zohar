#ifndef INCLUDE_OV12_RG_SHOT_EFFECT_H
#define INCLUDE_OV12_RG_SHOT_EFFECT_H

#include "shared.h"
#include "ov12/rg_dispmodel.h"
#include "ov12/rg_particle_effect.h"

/*
 * The visual of one shot: its model, its particle effect and a textured
 * line between the two end points. CreateRgShotEffect allocates sizeof() 0xA0.
 */
typedef struct RgShotEffect {
    RgDispModel *dispModel;           /* 0x00 */
    float scale;                      /* 0x04 */
    float yRotation;                  /* 0x08 */
    float transparent;                /* 0x0C */
    RgParticleEffect *particleEffect; /* 0x10 */
    int particleShootReverse;         /* 0x14 */
    struct RgBxxPic *texLinePic;      /* 0x18 */
    float texLineModelWidth;          /* 0x1C */
    float texLineModelHeight;         /* 0x20 */
    unsigned char unmodeled_24[0xC];  /* 0x24 */
    XrgPaint2DRGBA texLineModelColor; /* 0x30 */
    RgMatrix matrix;                  /* 0x40 */
    RgVector startPos;                /* 0x80 */
    RgVector endPos;                  /* 0x90 */
    /* The end points before the last logic frame moved them, for the pictures between two logic frames. */
    RgVector startBefore;
    RgVector endBefore;
    unsigned int shownSerial; /* the logic frame that last set the points */
    int shownKnown;           /* the points were set at least once */
} RgShotEffect;

/* Functions and data used by other translation units. */
RgShotEffect *x1_CreateRgShotEffect(void);
void x1_DisposeRgShotEffect(RgShotEffect *pShotEff);
void x1_RgShotEffectStopAlive(RgShotEffect *pEff, float time);
void x1_RgShotEffectSetModel(RgShotEffect *pEff, const char *variant);
void x1_RgShotEffectSetParticle(RgShotEffect *pEff, char *name);
void x1_RgShotEffectSetParticleShootReverse(RgShotEffect *pEff);
RgParticleEffect *x1_RgShotEffectGetPtclEffect(RgShotEffect *pEff);
void x1_RgShotEffectSetTexLine(RgShotEffect *pEff, const char *name);
void x1_RgShotEffectSetTexLineModelSize(RgShotEffect *pEff, float width, float height);
void x1_RgShotEffectSetTexLineModelColor(RgShotEffect *pEff, const XrgPaint2DRGBA *color);
void x1_RgShotEffectSetPos(RgShotEffect *pEff, RgVector startPos, RgVector endPos);
void x1_RgShotEffectSetScale(RgShotEffect *pEff, float scale);
void x1_RgShotEffectSetYRot(RgShotEffect *pEff, float yRotation);
void x1_RgShotEffectSetTransparent(RgShotEffect *pEff, float transparent);
void x1_RgShotEffectSetAddAlpha(RgShotEffect *pEff);
void x1_RgShotEffectPassTime(RgShotEffect *pEff, float time);
void x1_RgShotEffectDisp(RgShotEffect *pEff);

#endif /* INCLUDE_OV12_RG_SHOT_EFFECT_H */
