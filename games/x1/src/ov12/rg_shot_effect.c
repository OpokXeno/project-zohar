#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_bxx.h"
#include "ov12/rg_effect_env.h"
#include "ov12/rg_shot_effect.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/rg_dispmodel.h"
#include "ov12/xrg_paint2d.h"

const char x1_shotEffectAssertEffNotNil[] = "pEff != NIL";

const char x1_shotEffectSourcePath[] = "../rg_shot_effect.euc.c";

const char x1_shotEffectAssertShotEffNotNil[] = "pShotEff != NIL";

/* RgDispModelSetMode mode that RgShotEffectSetAddAlpha selects. */
#define RG_DISP_MODEL_MODE_ADD_ALPHA 4

/* Sets a shot effect to its defaults: identity matrix, zero points, no models or effects, mid-grey line. */
static void _InitEffect(RgShotEffect *pEff) {
    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 47);
    }
    pEff->scale = 0.1f;
    pEff->transparent = 1.0f;
    pEff->dispModel = 0;
    pEff->particleEffect = 0;
    pEff->texLinePic = 0;
    pEff->yRotation = 0.0f;
    x1_XrgUnitMatrix(pEff->matrix);
    x1_XrgClearVector(pEff->startPos);
    x1_XrgClearVector(pEff->endPos);
    pEff->texLineModelWidth = 1.0f;
    pEff->particleShootReverse = 1;
    pEff->texLineModelHeight = 0.2f;
    pEff->texLineModelColor.a = 0x7F;
    pEff->texLineModelColor.b = 0x7F;
    pEff->texLineModelColor.g = 0x7F;
    pEff->texLineModelColor.r = 0x7F;
}

static void _DestructEffect(RgShotEffect *pEff) {
    if (pEff->dispModel != 0) {
        x1_DisposeRgDispModel(pEff->dispModel);
    }
    if (pEff->particleEffect != 0) {
        x1_DisposeRgParticleEffect(pEff->particleEffect);
    }
}

RgShotEffect *x1_CreateRgShotEffect(void) {
    RgShotEffect *pEff;

    pEff = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgShotEffect), x1_shotEffectSourcePath, 75);
    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 76);
    }
    _InitEffect(pEff);
    return pEff;
}

void x1_DisposeRgShotEffect(RgShotEffect *pShotEff) {
    if (pShotEff == 0) {
        x1_assert_prog(x1_shotEffectAssertShotEffNotNil, x1_shotEffectSourcePath, 83);
    }
    _DestructEffect(pShotEff);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pShotEff, x1_shotEffectSourcePath, 85);
}

void x1_RgShotEffectStopAlive(RgShotEffect *pEff, float time) {
    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 96);
    }
    if (pEff->particleEffect != 0) {
        x1_RgParticleEffectStopAlive(pEff->particleEffect, time);
    }
}

/* Replaces the effect's display model with one built from the shot model data and variant. */
void x1_RgShotEffectSetModel(RgShotEffect *pEff, const char *variant) {
    RgFileSysData *shotMdl;

    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 108);
    }
    if (pEff->dispModel != 0) {
        x1_DisposeRgDispModel(pEff->dispModel);
        pEff->dispModel = 0;
    }
    shotMdl = x1_RgEffectEnvGetShotMdl(x1_InstanceOfRgEffectEnv());
    if (shotMdl != 0) {
        pEff->dispModel = x1_CreateXrgDispModelImpl(shotMdl->data, variant);
    }
}

/* Creates the particle effect for the named particle data, when the environment has any. */
void x1_RgShotEffectSetParticle(RgShotEffect *pEff, char *name) {
    RgParticleEffectEssence essences[RG_PARTICLE_SHOT_MAX];
    int shotCount;

    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 127);
    }
    shotCount = x1_RgEffectEnvGetParticleData(x1_InstanceOfRgEffectEnv(), name, essences);
    if (shotCount != 0) {
        pEff->particleEffect = x1_CreateRgParticleEffect(essences, shotCount);
    }
}

void x1_RgShotEffectSetParticleShootReverse(RgShotEffect *pEff) {
    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 139);
    }
    pEff->particleShootReverse = 0;
}

RgParticleEffect *x1_RgShotEffectGetPtclEffect(RgShotEffect *pEff) {
    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 147);
    }
    return pEff->particleEffect;
}

/* Sets the line texture from the environment's picture set, unless name is empty. */
void x1_RgShotEffectSetTexLine(RgShotEffect *pEff, const char *name) {
    RgBxx *bxx;

    bxx = x1_RgEffectEnvGetBxx(x1_InstanceOfRgEffectEnv());
    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 157);
    }
    if (name != 0 && *name != 0) {
        pEff->texLinePic = x1_RgBxxGetPic(bxx, name);
    }
}

void x1_RgShotEffectSetTexLineModelSize(RgShotEffect *pEff, float width, float height) {
    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 168);
    }
    pEff->texLineModelWidth = width;
    pEff->texLineModelHeight = height;
}

void x1_RgShotEffectSetTexLineModelColor(RgShotEffect *pEff, const XrgPaint2DRGBA *color) {
    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 177);
    }
    __asm__ __volatile__("lqc2 vf31, 0(%0)\n\tsqc2 vf31, 0(%1)"
                         :
                         : "r"(color), "r"(&pEff->texLineModelColor)
                         : "memory");
}

/*
 * Sets the shot's start and end points and orients its matrix along the shot
 * direction (+X when the points coincide). The particle emitter sits at the end
 * point with its Y and Z axes flipped when shoot-reverse is set, else at the start point.
 */
void x1_RgShotEffectSetPos(RgShotEffect *pEff, RgVector startPos, RgVector endPos) {
    RgVector direction;
    RgMatrix localMatrix;

    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 189);
    }
    __asm__ __volatile__("lqc2 vf31, 0(%0)\n\t"
                         "sqc2 vf31, 0(%1)"
                         :
                         : "r"(startPos), "r"(pEff->startPos)
                         : "memory");
    __asm__ __volatile__("lqc2 vf31, 0(%0)\n\t"
                         "sqc2 vf31, 0(%1)"
                         :
                         : "r"(endPos), "r"(pEff->endPos)
                         : "memory");
    __asm__ __volatile__("lqc2 vf30, 0(%1)\n\t"
                         "lqc2 vf31, 0(%2)\n\t"
                         "vsub.xyzw vf30, vf30, vf31\n\t"
                         "sqc2 vf30, 0(%0)"
                         :
                         : "r"(direction), "r"(endPos), "r"(startPos)
                         : "memory");
    if (direction[0] * direction[0] + direction[1] * direction[1] + direction[2] * direction[2] < 0.005f) {
        x1_XrgSetVectorXYZ(direction, 1.0f, 0.0f, 0.0f);
    }
    x1_XrgCalcMatrixZtoY(localMatrix, direction, x1_XrgVectorY());
    x1_XrgCopyVectorXYZ(&localMatrix[12], endPos);
    x1_XrgCopyMatrix(pEff->matrix, localMatrix);
    if (pEff->particleEffect != 0) {
        if (pEff->particleShootReverse != 0) {
            x1_XrgNegateVector(&localMatrix[4], &localMatrix[4]);
            x1_XrgNegateVector(&localMatrix[8], &localMatrix[8]);
            localMatrix[7] = 0.0f;
            localMatrix[11] = 0.0f;
        } else {
            x1_XrgCopyVectorXYZ(&localMatrix[12], startPos);
        }
        x1_RgParticleEffectSetShootLocal(pEff->particleEffect, localMatrix);
    }
}

void x1_RgShotEffectSetScale(RgShotEffect *pEff, float scale) {
    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 229);
    }
    pEff->scale = scale;
}

void x1_RgShotEffectSetYRot(RgShotEffect *pEff, float yRotation) {
    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 237);
    }
    pEff->yRotation = yRotation;
}

void x1_RgShotEffectSetTransparent(RgShotEffect *pEff, float transparent) {
    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 245);
    }
    pEff->transparent = transparent;
}

void x1_RgShotEffectSetAddAlpha(RgShotEffect *pEff) {
    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 253);
    }
    if (pEff->dispModel != 0) {
        x1_RgDispModelSetMode(pEff->dispModel, RG_DISP_MODEL_MODE_ADD_ALPHA);
    }
}

/* Advances the particle effect and releases it once it is no longer alive. */
void x1_RgShotEffectPassTime(RgShotEffect *pEff, float time) {
    RgParticleEffect *ptclEffect;

    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 267);
    }
    ptclEffect = pEff->particleEffect;
    if (ptclEffect != 0) {
        x1_RgParticleEffectPassTime(ptclEffect, time);
        if (x1_RgParticleEffectIsAlive(ptclEffect) == 0) {
            x1_DisposeRgParticleEffect(ptclEffect);
            pEff->particleEffect = 0;
        }
    }
}

/* Draws the shot: its display model, its particle effect and the line texture from start to end. */
void x1_RgShotEffectDisp(RgShotEffect *pEff) {
    RgMatrix matrix;
    XrgPaint2DLine3D line;
    RgVector diff;
    XrgPaint2D *paint2D;

    if (pEff == 0) {
        x1_assert_prog(x1_shotEffectAssertEffNotNil, x1_shotEffectSourcePath, 284);
    }
    if (pEff->dispModel != 0) {
        x1_XrgUnitMatrix(matrix);
        matrix[10] = matrix[5] = matrix[0] = pEff->scale;
        x1_XrgRotMatrixY(matrix, matrix, pEff->yRotation);
        x1_XrgMulMatrix(matrix, pEff->matrix, matrix);
        x1_RgDispModelSetLocal(pEff->dispModel, matrix);
        if (pEff->transparent < 1.0f) {
            x1_RgDispModelSetTransparent(pEff->dispModel, pEff->transparent);
        }
        x1_RgDispModelDisplay(pEff->dispModel);
    }
    if (pEff->particleEffect != 0) {
        x1_RgParticleEffectDisp(pEff->particleEffect);
    }
    if (pEff->texLinePic != 0) {
        paint2D = x1_InstanceOfXrgPaint2D();
        x1_XrgPaint2DAlpha(paint2D, 1);
        x1_XrgPaint2DUseTexture(paint2D, pEff->texLinePic);
        x1_InitXrgPaint2DLine3D(&line, 1, pEff->texLineModelHeight);
        __asm__ __volatile__("lqc2 vf31, 0(%0)\n\t"
                             "sqc2 vf31, 0(%1)"
                             :
                             : "r"(pEff->endPos), "r"(line.x1_start)
                             : "memory");
        x1_XrgSubVector(diff, pEff->startPos, pEff->endPos);
        x1_XrgScaleVectorXYZ(diff, diff, pEff->texLineModelWidth);
        x1_XrgAddVector(line.end, line.x1_start, diff);
        x1_XrgPaint2DColor(paint2D, &pEff->texLineModelColor);
        x1_XrgPaint2DDrawLine(paint2D, &line);
    }
}
